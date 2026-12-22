#include "hardware/usb_transport.h"

#include "hardware/device_discovery.h"
#include "hardware/protocol.h"
#include "hardware/test_isolation.h"
#include "hardware/usb_access_stats.h"

#include <libusb-1.0/libusb.h>

#include <chrono>
#include <mutex>
#include <thread>

namespace r1::hardware {

namespace {

constexpr uint8_t kGetReportRequestType = 0xA1;
constexpr uint8_t kSetReportRequestType = 0x21;
constexpr uint8_t kGetReportRequest = 0x01;
constexpr uint8_t kSetReportRequest = 0x09;

std::mutex &testTransportMutex()
{
    static std::mutex mutex;
    return mutex;
}

std::shared_ptr<UsbTestTransport> &testTransportHook()
{
    static std::shared_ptr<UsbTestTransport> transport;
    return transport;
}

std::shared_ptr<UsbTestTransport> currentTestTransport()
{
    std::lock_guard<std::mutex> lock(testTransportMutex());
    return testTransportHook();
}

} // namespace

void setUsbTestTransportForTests(std::shared_ptr<UsbTestTransport> transport)
{
    std::lock_guard<std::mutex> lock(testTransportMutex());
    testTransportHook() = std::move(transport);
}

struct UsbSession::Impl {
    libusb_context *context = nullptr;
    libusb_device_handle *handle = nullptr;
    int interfaceNumber = -1;
    bool interfaceClaimed = false;
    bool kernelDriverDetached = false;
    std::shared_ptr<UsbTestTransport> testTransport;
    bool testOpen = false;

    void release()
    {
        if (testOpen) {
            if (testTransport && testTransport->close)
                testTransport->close();
            testOpen = false;
            testTransport.reset();
        }
        if (handle) {
            if (interfaceClaimed)
                libusb_release_interface(handle, interfaceNumber);
            if (kernelDriverDetached)
                libusb_attach_kernel_driver(handle, interfaceNumber);
            libusb_close(handle);
            handle = nullptr;
        }
        if (context) {
            libusb_exit(context);
            context = nullptr;
        }
        interfaceNumber = -1;
        interfaceClaimed = false;
        kernelDriverDetached = false;
    }
};

UsbSession::UsbSession()
    : impl_(std::make_unique<Impl>())
{
}

UsbSession::~UsbSession()
{
    close();
}

void UsbSession::close()
{
    if (impl_)
        impl_->release();
}

bool UsbSession::isOpen() const
{
    return impl_ && (impl_->handle != nullptr || impl_->testOpen);
}

OpenStatus UsbSession::open(const UsbLocation &location, uint8_t interfaceNumber)
{
    close();
    if (!impl_)
        impl_ = std::make_unique<Impl>();

    // Default tests run with R1_TEST_DISABLE_HARDWARE=1. Refuse before
    // libusb_init/open/detach/claim (and before any simulated backend) so no
    // test can disturb a physical device.
    if (hardwareDisabledForTests())
        return OpenStatus::DeviceUnavailable;

    // Defence in depth before any backend: even a caller that resolved or
    // forged a location itself cannot open a non-Attack-Shark device.
    if (!isAuthorizedDevice(location))
        return OpenStatus::DeviceUnavailable;

    productId_ = location.productId;
    if (std::shared_ptr<UsbTestTransport> testTransport = currentTestTransport()) {
        if (!testTransport->open)
            return OpenStatus::DeviceUnavailable;
        const OpenStatus status = testTransport->open(location, interfaceNumber);
        if (status == OpenStatus::Ok) {
            impl_->testTransport = std::move(testTransport);
            impl_->testOpen = true;
            impl_->interfaceNumber = interfaceNumber;
        }
        return status;
    }

    if (libusb_init(&impl_->context) != 0) {
        impl_->context = nullptr;
        return OpenStatus::BackendUnavailable;
    }

    libusb_device **devices = nullptr;
    const ssize_t count = libusb_get_device_list(impl_->context, &devices);
    if (count < 0) {
        impl_->release();
        return OpenStatus::DeviceUnavailable;
    }

    libusb_device_handle *opened = nullptr;
    for (ssize_t i = 0; i < count; ++i) {
        libusb_device *device = devices[i];
        if (libusb_get_bus_number(device) != location.bus
            || libusb_get_device_address(device) != location.address) {
            continue;
        }

        libusb_device_descriptor descriptor {};
        if (libusb_get_device_descriptor(device, &descriptor) != 0)
            continue;
        if (descriptor.idVendor != location.vendorId
            || descriptor.idProduct != location.productId) {
            continue;
        }
        // Defence in depth: even if a caller passes a location that was not
        // checked upstream, refuse to open a handle for anything that is not an
        // Attack Shark product. Claiming interface 2 detaches the kernel driver,
        // so opening a foreign mouse would disturb it for no reason.
        if (!isAuthorizedDevice(UsbLocation{descriptor.idVendor, descriptor.idProduct,
                                            location.bus, location.address})) {
            continue;
        }

        usb_stats::noteOpenAttempt();
        if (libusb_open(device, &opened) == 0)
            break;
        opened = nullptr;
    }
    libusb_free_device_list(devices, 1);

    if (!opened) {
        impl_->release();
        return OpenStatus::DeviceUnavailable;
    }
    impl_->handle = opened;
    impl_->interfaceNumber = interfaceNumber;

    if (libusb_kernel_driver_active(impl_->handle, interfaceNumber) == 1) {
        if (libusb_detach_kernel_driver(impl_->handle, interfaceNumber) != 0) {
            impl_->release();
            return OpenStatus::InterfaceUnavailable;
        }
        impl_->kernelDriverDetached = true;
    }

    if (libusb_claim_interface(impl_->handle, interfaceNumber) != 0) {
        impl_->release();
        return OpenStatus::InterfaceUnavailable;
    }
    impl_->interfaceClaimed = true;
    usb_stats::noteInterfaceClaimed();
    return OpenStatus::Ok;
}

bool UsbSession::sendFeatureReport(uint16_t reportId, const uint8_t *data, std::size_t length)
{
    if (!isOpen() || !data || length == 0 || length > 0xffff)
        return false;

    if (impl_->testOpen) {
        return impl_->testTransport && impl_->testTransport->sendFeatureReport
                   ? impl_->testTransport->sendFeatureReport(reportId, data, length)
                   : false;
    }

    const int transferred = libusb_control_transfer(
        impl_->handle,
        kSetReportRequestType,
        kSetReportRequest,
        reportId,
        static_cast<uint16_t>(impl_->interfaceNumber),
        const_cast<uint8_t *>(data),
        static_cast<uint16_t>(length),
        protocol::kReportTimeoutMs);
    return transferred == static_cast<int>(length);
}

bool UsbSession::getFeatureReport(uint16_t reportId, uint8_t *buffer, std::size_t length,
                                  int timeoutMs)
{
    if (!isOpen() || !buffer || length == 0 || length > 0xffff)
        return false;

    if (impl_->testOpen) {
        return impl_->testTransport && impl_->testTransport->getFeatureReport
                   ? impl_->testTransport->getFeatureReport(reportId, buffer, length,
                                                            timeoutMs)
                   : false;
    }

    for (std::size_t i = 0; i < length; ++i)
        buffer[i] = 0;
    buffer[0] = static_cast<uint8_t>(reportId & 0xff);

    const int transferred = libusb_control_transfer(
        impl_->handle,
        kGetReportRequestType,
        kGetReportRequest,
        reportId,
        static_cast<uint16_t>(impl_->interfaceNumber),
        buffer,
        static_cast<uint16_t>(length),
        timeoutMs);
    return transferred == static_cast<int>(length);
}

InterruptStatus UsbSession::readInterrupt(uint8_t endpoint, uint8_t *buffer, int capacity,
                                          int timeoutMs, int &bytesRead)
{
    bytesRead = 0;
    if (!isOpen() || !buffer || capacity <= 0)
        return InterruptStatus::Error;

    if (impl_->testOpen) {
        return impl_->testTransport && impl_->testTransport->readInterrupt
                   ? impl_->testTransport->readInterrupt(endpoint, buffer, capacity,
                                                        timeoutMs, bytesRead)
                   : InterruptStatus::Error;
    }

    int transferred = 0;
    const int result = libusb_interrupt_transfer(
        impl_->handle, endpoint, buffer, capacity, &transferred, timeoutMs);
    bytesRead = transferred;

    if (result == 0)
        return InterruptStatus::Data;
    if (result == LIBUSB_ERROR_TIMEOUT)
        return InterruptStatus::Timeout;
    return InterruptStatus::Error;
}

} // namespace r1::hardware
