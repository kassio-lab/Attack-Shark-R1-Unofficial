#include "hardware/device_discovery.h"

#include "hardware/protocol.h"
#include "hardware/test_isolation.h"

#include <libudev.h>

#include <QFile>
#include <QTextStream>

#include <cstring>
#include <memory>
#include <mutex>
#include <sys/stat.h>
#include <utility>

namespace r1::hardware {

namespace {

using UdevPtr = std::unique_ptr<struct udev, decltype(&udev_unref)>;
using UdevEnumeratePtr = std::unique_ptr<struct udev_enumerate, decltype(&udev_enumerate_unref)>;
using UdevDevicePtr = std::unique_ptr<struct udev_device, decltype(&udev_device_unref)>;

constexpr auto kMouseNodePrefix = "/dev/input/mouse";
constexpr auto kEventNodePrefix = "/dev/input/event";

struct RawInputDevice {
    InputDeviceInfo info;
    QString syspath;
    bool isMouseNode = false;
};

struct udev_device *findUsbParent(struct udev_device *device)
{
    for (struct udev_device *current = device; current;
         current = udev_device_get_parent(current)) {
        const char *subsystem = udev_device_get_subsystem(current);
        const char *devtype = udev_device_get_devtype(current);
        if (subsystem && devtype
            && std::strcmp(subsystem, "usb") == 0
            && std::strcmp(devtype, "usb_device") == 0) {
            return current;
        }
    }
    return nullptr;
}

uint16_t readHexAttribute(struct udev_device *usb, const char *name)
{
    const char *value = udev_device_get_sysattr_value(usb, name);
    if (!value)
        return 0;
    return static_cast<uint16_t>(QString::fromUtf8(value).toUInt(nullptr, 16));
}

QString readDeviceName(struct udev_device *device, const QString &syspath)
{
    if (const char *nameProperty = udev_device_get_property_value(device, "NAME")) {
        QString name = QString::fromUtf8(nameProperty);
        name.remove(QLatin1Char('"'));
        return name.isEmpty() ? QStringLiteral("Unknown") : name;
    }
    QFile file(syspath + QStringLiteral("/device/name"));
    if (file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        const QString line = QTextStream(&file).readLine();
        return line.isEmpty() ? QStringLiteral("Unknown") : line;
    }
    return QStringLiteral("Unknown");
}

bool isMouseEventNode(struct udev_device *device, const QString &devnode)
{
    if (!devnode.startsWith(QLatin1String(kEventNodePrefix)))
        return false;
    // udev sets ID_INPUT_MOUSE for event nodes that expose mouse buttons.
    const char *tag = udev_device_get_property_value(device, "ID_INPUT_MOUSE");
    return tag && std::strcmp(tag, "1") == 0;
}

QList<RawInputDevice> scanInputSubsystem(bool mouseOnly, bool readNames,
                                        InputNodeKind nodeKind)
{
    QList<RawInputDevice> result;

    UdevPtr udev(udev_new(), &udev_unref);
    if (!udev)
        return result;

    UdevEnumeratePtr enumerate(udev_enumerate_new(udev.get()), &udev_enumerate_unref);
    if (!enumerate)
        return result;

    udev_enumerate_add_match_subsystem(enumerate.get(), "input");
    udev_enumerate_scan_devices(enumerate.get());

    struct udev_list_entry *entry;
    udev_list_entry_foreach(entry, udev_enumerate_get_list_entry(enumerate.get())) {
        UdevDevicePtr device(
            udev_device_new_from_syspath(udev.get(), udev_list_entry_get_name(entry)),
            &udev_device_unref);
        if (!device)
            continue;

        const char *devnode = udev_device_get_devnode(device.get());
        if (!devnode)
            continue;

        RawInputDevice raw;
        raw.info.devnode = QString::fromUtf8(devnode);
        raw.isMouseNode = raw.info.devnode.startsWith(QLatin1String(kMouseNodePrefix));
        if (mouseOnly) {
            if (!raw.isMouseNode) {
                if (nodeKind != InputNodeKind::IncludeEventNodes
                    || !isMouseEventNode(device.get(), raw.info.devnode)) {
                    continue;
                }
            }
        }

        raw.syspath = QString::fromUtf8(udev_device_get_syspath(device.get()));
        if (struct udev_device *usb = findUsbParent(device.get())) {
            raw.info.vendorId = readHexAttribute(usb, "idVendor");
            raw.info.productId = readHexAttribute(usb, "idProduct");
        }
        if (readNames)
            raw.info.name = readDeviceName(device.get(), raw.syspath);
        result.append(raw);
    }
    return result;
}

std::mutex &resolverHookMutex()
{
    static std::mutex mutex;
    return mutex;
}

UsbLocationResolverForTests &resolverHook()
{
    static UsbLocationResolverForTests resolver;
    return resolver;
}

} // namespace

void setUsbLocationResolverForTests(UsbLocationResolverForTests resolver)
{
    std::lock_guard<std::mutex> lock(resolverHookMutex());
    resolverHook() = std::move(resolver);
}

bool isAttackSharkVendor(uint16_t vendorId)
{
    return vendorId == protocol::kAttackSharkVendorId;
}

bool isSupportedProduct(uint16_t productId)
{
    return productId == protocol::kPidWireless || protocol::isWiredProduct(productId);
}

bool isAuthorizedDevice(const UsbLocation &location)
{
    return isAttackSharkVendor(location.vendorId) && isSupportedProduct(location.productId);
}

bool isAuthorizedDevice(const InputDeviceInfo &device)
{
    return isAttackSharkVendor(device.vendorId) && isSupportedProduct(device.productId);
}

QList<InputDeviceInfo> enumerateInputDevices(bool allDevices, InputNodeKind nodeKind)
{
    if (hardwareDisabledForTests())
        return {};

    const auto collect = [allDevices](const QList<RawInputDevice> &rawDevices) {
        QList<InputDeviceInfo> devices;
        devices.reserve(rawDevices.size());
        for (const RawInputDevice &raw : rawDevices) {
            // Without "Show All", only devices this project can actually talk to
            // are listed: vendor and product must both be known.
            if (!allDevices && !isAuthorizedDevice(raw.info))
                continue;
            devices.append(raw.info);
        }
        return devices;
    };

    QList<InputDeviceInfo> devices =
        collect(scanInputSubsystem(!allDevices, true, nodeKind));
    if (!allDevices && devices.isEmpty()
        && nodeKind != InputNodeKind::IncludeEventNodes) {
        // Some kernels and udev configurations do not create /dev/input/mouseN.
        // Retry with event nodes before reporting that nothing was found.
        devices = collect(scanInputSubsystem(true, true,
                                            InputNodeKind::IncludeEventNodes));
    }
    return devices;
}

namespace {

QString preferredFrom(const QList<RawInputDevice> &rawDevices)
{
    QString wireless;
    QString wired;
    for (const RawInputDevice &raw : rawDevices) {
        if (!isAuthorizedDevice(raw.info))
            continue;
        if (raw.info.productId == protocol::kPidWireless && wireless.isEmpty())
            wireless = raw.info.devnode;
        else if (protocol::isWiredProduct(raw.info.productId) && wired.isEmpty())
            wired = raw.info.devnode;
    }
    return wired.isEmpty() ? wireless : wired;
}

} // namespace

QString findPreferredAttackSharkDevice(InputNodeKind nodeKind)
{
    if (hardwareDisabledForTests())
        return {};

    QString preferred = preferredFrom(scanInputSubsystem(true, false, nodeKind));
    if (preferred.isEmpty() && nodeKind != InputNodeKind::IncludeEventNodes)
        preferred = preferredFrom(scanInputSubsystem(true, false,
                                                    InputNodeKind::IncludeEventNodes));
    return preferred;
}

std::optional<UsbLocation> resolveUsbLocation(const QString &devnode)
{
    if (hardwareDisabledForTests())
        return std::nullopt;

    UsbLocationResolverForTests hook;
    {
        std::lock_guard<std::mutex> lock(resolverHookMutex());
        hook = resolverHook();
    }
    if (hook)
        return hook(devnode);

    struct stat nodeInfo {};
    if (stat(devnode.toLocal8Bit().constData(), &nodeInfo) != 0)
        return std::nullopt;

    UdevPtr udev(udev_new(), &udev_unref);
    if (!udev)
        return std::nullopt;

    UdevDevicePtr input(udev_device_new_from_devnum(udev.get(), 'c', nodeInfo.st_rdev),
                        &udev_device_unref);
    if (!input)
        return std::nullopt;

    struct udev_device *usb = findUsbParent(input.get());
    if (!usb)
        return std::nullopt;

    const char *vendor = udev_device_get_sysattr_value(usb, "idVendor");
    const char *product = udev_device_get_sysattr_value(usb, "idProduct");
    const char *bus = udev_device_get_sysattr_value(usb, "busnum");
    const char *address = udev_device_get_sysattr_value(usb, "devnum");
    if (!vendor || !product || !bus || !address)
        return std::nullopt;

    UsbLocation location;
    location.vendorId = static_cast<uint16_t>(QString::fromUtf8(vendor).toUInt(nullptr, 16));
    location.productId = static_cast<uint16_t>(QString::fromUtf8(product).toUInt(nullptr, 16));
    location.bus = static_cast<uint8_t>(QString::fromUtf8(bus).toUInt());
    location.address = static_cast<uint8_t>(QString::fromUtf8(address).toUInt());
    return location;
}

} // namespace r1::hardware
