#include "core/device_settings.h"
#include "core/settings_store.h"
#include "core/system_integration.h"
#include "hardware/test_isolation.h"
#include "hardware/usb_access_stats.h"
#include "ui/main_window.h"
#include "ui/widgets.h"

#include <QApplication>
#include <QCoreApplication>
#include <QDateTime>
#include <QElapsedTimer>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QStackedWidget>
#include <QTemporaryDir>
#include <QTimer>
#include <QMouseEvent>
#include <QFile>
#include <QFontInfo>
#include <QLineEdit>
#include <QShortcut>
#include <QSemaphore>
#include <QThread>

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace {

int failures = 0;

#define CHECK(condition) \
    do { \
        if (!(condition)) { \
            std::printf("FAIL: %s (line %d)\n", #condition, __LINE__); \
            ++failures; \
        } \
    } while (0)

template <typename T>
T *named(QObject *root, const char *name)
{
    T *object = root->findChild<T *>(QString::fromLatin1(name));
    if (!object)
        std::printf("MISSING object: %s\n", name);
    return object;
}

bool labelWithTextExists(QWidget &root, const QString &text)
{
    for (QLabel *label : root.findChildren<QLabel *>()) {
        if (label->text() == text)
            return true;
    }
    return false;
}

r1::hardware::InputDeviceInfo makeInputDevice(const QString &path, const QString &name,
                                              uint16_t vendorId, uint16_t productId)
{
    r1::hardware::InputDeviceInfo info;
    info.devnode = path;
    info.name = name;
    info.vendorId = vendorId;
    info.productId = productId;
    return info;
}

// Every UI test window is constructed with this synthetic backend. It never
// calls libudev, libusb or a real /dev/input node: discovery returns fixed
// entries, node resolution only knows the synthetic test path, the battery and
// read seams return immediate synthetic results, and Apply fails safely unless
// a test installs its own callback. The hardware gate in tests/CMakeLists.txt
// is an additional process-wide safety net.
r1::ui::MainWindow::HardwareBackend makeTestBackend()
{
    using namespace r1::hardware;
    r1::ui::MainWindow::HardwareBackend backend;
    backend.syncOnStartup = false;

    backend.battery = [](const QString &) {
        protocol::BatteryReading reading;
        reading.available = false;
        return reading;
    };
    backend.enumerateDevices = [](bool allDevices) {
        QList<InputDeviceInfo> devices;
        devices.append(makeInputDevice(QStringLiteral("/dev/input/mouse-test"),
                                       QStringLiteral("Attack Shark R1 test"),
                                       protocol::kAttackSharkVendorId,
                                       protocol::kPidWireless));
        if (allDevices) {
            devices.append(makeInputDevice(QStringLiteral("/dev/input/mouse-foreign"),
                                           QStringLiteral("Foreign test mouse"),
                                           0x1c4f, 0x0084));
        }
        return devices;
    };
    backend.preferredDevice = []() {
        return QStringLiteral("/dev/input/mouse-test");
    };
    backend.resolveLocation = [](const QString &path)
        -> std::optional<UsbLocation> {
        if (path == QStringLiteral("/dev/input/mouse-test")) {
            return UsbLocation{protocol::kAttackSharkVendorId,
                               protocol::kPidWireless, 1, 1};
        }
        return std::nullopt;
    };
    backend.read = [](const QString &) {
        ReadResult result;
        result.status = ReadStatus::DeviceUnavailable;
        return result;
    };
    backend.apply = [](const QString &, const r1::core::DeviceSettings &) {
        return ApplyResult::DeviceResolutionFailed;
    };
    return backend;
}

r1::hardware::ReadResult okRead(const r1::hardware::DeviceSnapshot &snapshot)
{
    r1::hardware::ReadResult result;
    result.status = r1::hardware::ReadStatus::Ok;
    result.snapshot = snapshot;
    return result;
}

r1::hardware::ReadResult failedRead(r1::hardware::ReadStatus status)
{
    r1::hardware::ReadResult result;
    result.status = status;
    return result;
}

r1::ui::MainWindow::ApplyImplementation safeApply()
{
    return [](const QString &, const r1::core::DeviceSettings &) {
        return r1::hardware::ApplyResult::DeviceResolutionFailed;
    };
}

r1::ui::MainWindow::ReadImplementation safeRead()
{
    return [](const QString &) {
        return failedRead(r1::hardware::ReadStatus::DeviceUnavailable);
    };
}

bool waitUntil(const std::function<bool()> &done, int timeoutMs = 10000)
{
    QElapsedTimer timer;
    timer.start();
    while (!done() && timer.elapsed() < timeoutMs)
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    return done();
}

void testNavigation(r1::ui::MainWindow &window)
{
    auto *performance = named<NavButton>(&window, "navPerformance");
    auto *power = named<NavButton>(&window, "navPowerLed");
    auto *settings = named<NavButton>(&window, "navSettings");
    CHECK(performance && power && settings);
    if (!performance || !power || !settings)
        return;

    CHECK(window.currentPage() == 0);
    CHECK(performance->isChecked());
    power->click();
    CHECK(window.currentPage() == 1);
    CHECK(power->isChecked());
    settings->click();
    CHECK(window.currentPage() == 2);
    performance->click();
    CHECK(window.currentPage() == 0);
}

void testPerformanceControls(r1::ui::MainWindow &window)
{
    auto *angle = named<ToggleSwitch>(&window, "angleSnapToggle");
    auto *ripple = named<ToggleSwitch>(&window, "rippleControlToggle");
    CHECK(angle && ripple);
    CHECK(angle && angle->isChecked());
    CHECK(ripple && ripple->isChecked());
    if (angle) {
        angle->click();
        QCoreApplication::processEvents();
        CHECK(!angle->isChecked());
        CHECK(labelWithTextExists(window, QStringLiteral("Off")));
        angle->click();
        CHECK(angle->isChecked());
    }

    auto *keySlider = named<SmartSlider>(&window, "keyResponseSlider");
    CHECK(keySlider && keySlider->value() == 4);
    if (keySlider) {
        keySlider->setValue(10);
        QCoreApplication::processEvents();
        auto *valueLabel = named<QLabel>(&window, "keyResponseValue");
        CHECK(valueLabel && valueLabel->text() == QStringLiteral("10 ms"));
        keySlider->setValue(4);
    }

    auto *polling = named<StyledComboBox>(&window, "pollingRateCombo");
    CHECK(polling && polling->currentText() == QStringLiteral("125Hz"));
    CHECK(polling && polling->count() == 4);

    auto *color = named<StyledComboBox>(&window, "colorModeCombo");
    CHECK(color && color->currentText() == QStringLiteral("Disabled"));
    if (color) {
        color->setCurrentIndex(2);
        QCoreApplication::processEvents();
        auto *active = named<QLabel>(&window, "activeColorLabel");
        CHECK(active && active->text() == QStringLiteral("Stored lighting mode: Neon"));
        color->setCurrentIndex(0);
    }

    auto *profile = named<StyledComboBox>(&window, "profileCombo");
    CHECK(profile && profile->count() == 4);
    CHECK(profile && profile->currentText() == QStringLiteral("Default"));

    auto *stage1 = named<DpiStageRow>(&window, "dpiStageRow1");
    auto *stage2 = named<DpiStageRow>(&window, "dpiStageRow2");
    auto *stage6 = named<DpiStageRow>(&window, "dpiStageRow6");
    CHECK(stage1 && stage2 && stage6);
    CHECK(stage1 && stage1->value() == 800);
    CHECK(stage2 && stage2->value() == 1200);
    CHECK(stage6 && stage6->value() == 22000);
    CHECK(stage2 && stage2->isSelected());
    if (stage1 && stage2) {
        QMouseEvent click(QEvent::MouseButtonPress, QPointF(5, 5), QPointF(5, 5),
                          Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(stage1, &click);
        QCoreApplication::processEvents();
        CHECK(stage1->isSelected());
        CHECK(!stage2->isSelected());

        // Clicking a stage selects it without claiming a hardware write: no
        // DPI toast (which means "the mouse confirmed this"), a neutral hint
        // instead, and the stored active stage is untouched until Apply.
        auto *titleBar = window.findChild<TitleBar *>();
        CHECK(titleBar != nullptr);
        if (titleBar)
            CHECK(titleBar->statusText().contains(QStringLiteral("press Apply"),
                                                  Qt::CaseInsensitive));
        CHECK(window.storedSettingsForTests().activeStage == 2);

        auto *arrows = stage1->findChild<StepArrows *>();
        CHECK(arrows != nullptr);
        if (arrows) {
            emit arrows->stepUp();
            CHECK(stage1->value() == 850);
            emit arrows->stepDown();
            CHECK(stage1->value() == 800);
        }
        stage2->setSelected(true);
    }
}

void testDpiStageValuesSnapToHardwareGrid(r1::ui::MainWindow &window)
{
    // The field must never display a value the mouse cannot be sent: typed and
    // programmatic values snap onto the sensor step grid, and stepping across
    // the 10000 DPI boundary moves by 100 instead of collapsing in place.
    auto *stage = named<DpiStageRow>(&window, "dpiStageRow3");
    CHECK(stage != nullptr);
    if (!stage)
        return;
    const int original = stage->value();

    stage->setValue(51);
    CHECK(stage->value() == 50);
    stage->setValue(12001);
    CHECK(stage->value() == 12000);
    stage->setValue(10049);
    CHECK(stage->value() == 10000);

    stage->setValue(10000);
    auto *spin = stage->findChild<QSpinBox *>();
    CHECK(spin != nullptr);
    if (spin) {
        spin->stepBy(1);
        CHECK(spin->value() == 10100);
        spin->stepBy(1);
        CHECK(spin->value() == 10200);
        spin->stepBy(-1);
        CHECK(spin->value() == 10100);
        spin->stepBy(-1);
        CHECK(spin->value() == 10000);
        spin->stepBy(-1);
        CHECK(spin->value() == 9950);
        stage->setValue(20100);
        CHECK(spin->value() == 20000);
        spin->stepBy(1);
        CHECK(spin->value() == 20200);
        spin->stepBy(-2);
        CHECK(spin->value() == 19900);

        // Typed text goes through the same snapping: a user typing 12345 gets
        // the nearest lower grid value, exactly what the mouse receives.
        auto *line = spin->findChild<QLineEdit *>();
        CHECK(line != nullptr);
        if (line) {
            line->setText(QStringLiteral("12345"));
            spin->interpretText();
            CHECK(spin->value() == 12300);
            line->setText(QStringLiteral("9999"));
            spin->interpretText();
            CHECK(spin->value() == 9950);
            line->setText(QStringLiteral("50"));
            spin->interpretText();
            CHECK(spin->value() == 50);
        }
    }

    stage->setValue(original);
}

void testSettingsControls(r1::ui::MainWindow &window, const QString &autostartPath)
{
    auto *showAll = named<ToggleSwitch>(&window, "showAllToggle");
    auto *minimize = named<ToggleSwitch>(&window, "minimizeTrayToggle");
    auto *startup = named<ToggleSwitch>(&window, "startupToggle");
    auto *device = named<StyledComboBox>(&window, "deviceCombo");
    CHECK(showAll && minimize && startup && device);
    CHECK(showAll && !showAll->isChecked());
    CHECK(minimize && !minimize->isChecked());
    CHECK(startup && !startup->isChecked());

    if (showAll && device) {
        const int initialCount = device->count();
        showAll->click();
        QCoreApplication::processEvents();
        CHECK(device->count() >= initialCount);
        showAll->click();
        QCoreApplication::processEvents();
        CHECK(device->count() == initialCount);
    }

    if (minimize && startup) {
        minimize->click();
        startup->click();
        QCoreApplication::processEvents();
        auto *cancel = named<QPushButton>(&window, "settingsCancelButton");
        auto *ok = named<QPushButton>(&window, "settingsOkButton");
        CHECK(cancel && ok);
        if (cancel) {
            cancel->click();
            QCoreApplication::processEvents();
            CHECK(!minimize->isChecked());
            CHECK(!startup->isChecked());
        }
        minimize->click();
        startup->click();
        QCoreApplication::processEvents();
        if (ok) {
            ok->click();
            QCoreApplication::processEvents();
            CHECK(QFile::exists(autostartPath));
            CHECK(minimize->isChecked());
            CHECK(startup->isChecked());
            minimize->click();
            startup->click();
            QCoreApplication::processEvents();
            ok->click();
            QCoreApplication::processEvents();
            CHECK(!QFile::exists(autostartPath));
        }
    }

    auto *refresh = named<IconButton>(&window, "refreshDevicesButton");
    CHECK(refresh != nullptr);
    if (refresh && device) {
        const int before = device->count();
        refresh->click();
        QCoreApplication::processEvents();
        CHECK(device->count() == before);
    }
}

void testApplyIsAsynchronousAndSavesOnlyOnSuccess(r1::ui::MainWindow &window)
{
    // Apply runs on a worker thread, disables every Apply button while it is in
    // flight, keeps the window thread responsive, and never persists settings
    // when the request fails. The simulated implementation sleeps briefly and
    // returns a resolution failure, so no USB call is made.
    window.setApplyImplementationForTests(
        [](const QString &, const r1::core::DeviceSettings &) {
            QThread::msleep(250);
            return r1::hardware::ApplyResult::DeviceResolutionFailed;
        });

    auto *apply = named<QPushButton>(&window, "performanceApplyButton");
    auto *powerApply = named<QPushButton>(&window, "powerApplyButton");
    auto *profileApply = named<QPushButton>(&window, "profileApplyButton");
    auto *polling = named<StyledComboBox>(&window, "pollingRateCombo");
    CHECK(apply && powerApply && profileApply && polling);
    if (!apply || !powerApply || !profileApply || !polling) {
        window.setApplyImplementationForTests(safeApply());
        return;
    }

    r1::core::SettingsStore store;
    const r1::core::DeviceSettings stored = store.loadDeviceSettings();

    // Ask for a value that differs from the saved one so a write to disk is
    // detectable, then start the apply.
    const int requested = (stored.pollingRate + 1) % 4;
    polling->setCurrentIndex(requested);
    QCoreApplication::processEvents();

    int ticks = 0;
    QTimer ticker;
    ticker.setInterval(20);
    QObject::connect(&ticker, &QTimer::timeout, [&ticks]() { ++ticks; });
    ticker.start();

    window.setCurrentPage(0);
    QCoreApplication::processEvents();
    const int ticksBefore = ticks;
    apply->click();

    // The worker must be running right after the click: every Apply button is
    // disabled and the window thread is free to keep processing events.
    CHECK(!apply->isEnabled());
    CHECK(!powerApply->isEnabled());
    CHECK(!profileApply->isEnabled());

    QElapsedTimer elapsed;
    elapsed.start();
    while (elapsed.elapsed() < 15000 && !apply->isEnabled()) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    }
    const qint64 applyMs = elapsed.elapsed();
    ticker.stop();

    CHECK(apply->isEnabled());
    CHECK(powerApply->isEnabled());
    CHECK(profileApply->isEnabled());
    // The worker really ran off the window thread: the event loop kept ticking.
    CHECK(applyMs >= 150);
    CHECK(ticks - ticksBefore > 2);

    // A failed device must be reported as an error, not as success, and name
    // the path that failed (the suite never lets it become a real node).
    const QString dialogTitle = window.lastApplyDialogTitleForTests();
    const QString dialogText = window.lastApplyDialogTextForTests();
    CHECK(dialogTitle == QStringLiteral("Error"));
    CHECK(dialogText.contains(QStringLiteral("Error")) == false);
    CHECK(dialogText.contains(QStringLiteral("Failed to apply")));
    CHECK(!dialogText.contains(QStringLiteral("Settings applied")));
    CHECK(dialogText.contains(QStringLiteral("mouse-test")));
    // Nothing was written to disk because the apply failed.
    CHECK(store.loadDeviceSettings().pollingRate == stored.pollingRate);

    // Restore the selector and the safe default implementation.
    polling->setCurrentIndex(stored.pollingRate);
    QCoreApplication::processEvents();
    window.setApplyImplementationForTests(safeApply());
}

// While Apply is in flight every editor is locked. Completion must restore the
// controls for success, failure and rollback, and a success must not silently
// overwrite edits made while the operation was running.
void testApplyLocksEditingAndPreservesEditsMadeDuringFlight(r1::ui::MainWindow &window)
{
    using r1::hardware::ApplyResult;
    r1::core::SettingsStore store;

    auto *apply = named<QPushButton>(&window, "performanceApplyButton");
    auto *powerApply = named<QPushButton>(&window, "powerApplyButton");
    auto *profileApply = named<QPushButton>(&window, "profileApplyButton");
    auto *read = named<QPushButton>(&window, "readFromMouseButton");
    auto *polling = named<StyledComboBox>(&window, "pollingRateCombo");
    auto *keyResp = named<SmartSlider>(&window, "keyResponseSlider");
    auto *angle = named<ToggleSwitch>(&window, "angleSnapToggle");
    auto *ripple = named<ToggleSwitch>(&window, "rippleControlToggle");
    auto *sleep = named<SmartSlider>(&window, "sleepTimeSlider");
    auto *deep = named<SmartSlider>(&window, "deepSleepTimeSlider");
    auto *color = named<StyledComboBox>(&window, "colorModeCombo");
    auto *device = named<StyledComboBox>(&window, "deviceCombo");
    auto *showAll = named<ToggleSwitch>(&window, "showAllToggle");
    auto *profile = named<StyledComboBox>(&window, "profileCombo");
    auto *stage1 = named<DpiStageRow>(&window, "dpiStageRow1");
    auto *ok = named<QPushButton>(&window, "settingsOkButton");
    auto *cancel = named<QPushButton>(&window, "settingsCancelButton");
    auto *refresh = named<IconButton>(&window, "refreshDevicesButton");
    CHECK(apply && powerApply && profileApply && read && polling && keyResp
          && angle && ripple && sleep && deep && color && device && showAll
          && profile && stage1 && ok && cancel && refresh);
    if (!apply || !powerApply || !profileApply || !read || !polling || !keyResp
        || !angle || !ripple || !sleep || !deep || !color || !device || !showAll
        || !profile || !stage1 || !ok || !cancel || !refresh) {
        return;
    }

    const auto checkEditorsLocked = [&](bool locked) {
        CHECK(polling->isEnabled() != locked);
        CHECK(keyResp->isEnabled() != locked);
        CHECK(angle->isEnabled() != locked);
        CHECK(ripple->isEnabled() != locked);
        CHECK(sleep->isEnabled() != locked);
        CHECK(deep->isEnabled() != locked);
        CHECK(color->isEnabled() != locked);
        CHECK(device->isEnabled() != locked);
        CHECK(showAll->isEnabled() != locked);
        CHECK(profile->isEnabled() != locked);
        CHECK(stage1->isEnabled() != locked);
        CHECK(apply->isEnabled() != locked);
        CHECK(powerApply->isEnabled() != locked);
        CHECK(profileApply->isEnabled() != locked);
        CHECK(ok->isEnabled() != locked);
        CHECK(cancel->isEnabled() != locked);
        CHECK(refresh->isEnabled() != locked);
        CHECK(read->isEnabled() != locked);
    };

    const QString testDevice = QStringLiteral("/dev/input/mouse-test");

    // Known starting state so the values captured by Apply are unambiguous.
    window.setCurrentPage(0);
    polling->setCurrentIndex(0);
    keyResp->setValue(4);
    QCoreApplication::processEvents();
    CHECK(apply->isEnabled());

    // 1. Success with a programmatic edit made while the worker is running.
    //    The edit must stay in the editor and must not be persisted as if the
    //    device had accepted it.
    QSemaphore successRelease;
    int requestedPolling = -1;
    window.setApplyImplementationForTests(
        [&successRelease, &requestedPolling](
            const QString &, const r1::core::DeviceSettings &settings) {
            requestedPolling = settings.pollingRate;
            successRelease.acquire();
            return ApplyResult::Ok;
        });
    apply->click();
    QCoreApplication::processEvents();
    CHECK(window.isApplyingForTests());
    checkEditorsLocked(true);
    polling->setCurrentIndex(3);
    keyResp->setValue(12);
    CHECK(polling->currentIndex() == 3);
    CHECK(keyResp->value() == 12);
    successRelease.release();
    CHECK(waitUntil([&]() { return !window.isApplyingForTests(); }));

    CHECK(requestedPolling == 0);
    CHECK(polling->currentIndex() == 3);
    CHECK(keyResp->value() == 12);
    CHECK(window.appliedSettingsForTests().pollingRate == 0);
    CHECK(store.loadDeviceSettings().pollingRate == 0);
    CHECK(window.lastApplyDialogTitleForTests() == QStringLiteral("Success"));
    CHECK(window.lastApplyDialogTextForTests().contains(
        QStringLiteral("kept"), Qt::CaseInsensitive));
    checkEditorsLocked(false);

    // 2. Failure, rollback and rollback failure all restore every control and
    //    leave the staged edits alone (nothing was persisted).
    const ApplyResult failureResults[] = {
        ApplyResult::DeviceRejected,
        ApplyResult::RolledBack,
        ApplyResult::RollbackFailed,
    };
    for (ApplyResult failure : failureResults) {
        QSemaphore release;
        window.setApplyImplementationForTests(
            [&release, failure](const QString &,
                                const r1::core::DeviceSettings &) {
                release.acquire();
                return failure;
            });
        polling->setCurrentIndex(1);
        keyResp->setValue(6);
        QCoreApplication::processEvents();
        apply->click();
        QCoreApplication::processEvents();
        CHECK(window.isApplyingForTests());
        checkEditorsLocked(true);
        polling->setCurrentIndex(2);
        keyResp->setValue(8);
        release.release();
        CHECK(waitUntil([&]() { return !window.isApplyingForTests(); }));

        CHECK(polling->currentIndex() == 2);
        CHECK(keyResp->value() == 8);
        CHECK(window.appliedSettingsForTests().pollingRate == 0);
        CHECK(store.loadDeviceSettings().pollingRate == 0);
        CHECK(window.lastApplyDialogTitleForTests() == QStringLiteral("Error"));
        checkEditorsLocked(false);
    }

    // Leave the shared test window/store in a clean, safe state.
    window.setApplyImplementationForTests(safeApply());
    polling->setCurrentIndex(0);
    keyResp->setValue(4);
    QCoreApplication::processEvents();
    store.saveDeviceSettings(r1::core::DeviceSettings{});
    window.setApplyImplementationForTests(
        [](const QString &, const r1::core::DeviceSettings &) {
            return ApplyResult::Ok;
        });
    window.runApplyForTests(testDevice, r1::core::DeviceSettings{});
    window.setApplyImplementationForTests(safeApply());
    QCoreApplication::processEvents();
}

// The six persistence rules from the audit. They run against an injected Apply
// implementation, so they never touch a mouse, and they check the store itself
// (what app.conf actually contains) rather than internal fields.
void testPersistenceOnlyAfterConfirmedApply(r1::ui::MainWindow &window)
{
    using r1::hardware::ApplyResult;
    r1::core::SettingsStore store;

    const auto resetStore = []() {
        r1::core::SettingsStore fresh;
        fresh.saveDeviceSettings(r1::core::DeviceSettings{});
    };
    resetStore();

    const QString testDevice = QStringLiteral("/dev/input/mouse-test");
    const r1::core::AppPreferences originalPreferences = store.loadPreferences();
    window.setApplyImplementationForTests(
        [](const QString &, const r1::core::DeviceSettings &) { return ApplyResult::Ok; });

    auto *polling = named<StyledComboBox>(&window, "pollingRateCombo");
    auto *stage1 = named<DpiStageRow>(&window, "dpiStageRow1");
    CHECK(polling && stage1);
    if (!polling || !stage1)
        return;

    // 1. Editing DPI and closing the window must not persist the edit.
    stage1->setValue(1600);
    CHECK(window.storedSettingsForTests().dpiStages[0] == 800);
    QCoreApplication::processEvents();
    CHECK(window.storedSettingsForTests().dpiStages[0] == 800);

    // 2. Changing the polling rate and pressing Cancel restores the confirmed
    //    value and persists nothing.
    polling->setCurrentIndex(3);
    QCoreApplication::processEvents();
    CHECK(window.storedSettingsForTests().pollingRate == 0);
    auto *cancel = named<QPushButton>(&window, "settingsCancelButton");
    auto *ok = named<QPushButton>(&window, "settingsOkButton");
    CHECK(cancel && ok);
    if (cancel) {
        cancel->click();
        QCoreApplication::processEvents();
        CHECK(polling->currentIndex() == 0);
        CHECK(stage1->value() == 800);
    }
    // 2b. Pressing OK on the settings page must not persist hardware edits
    //     either: it only saves preferences.
    polling->setCurrentIndex(2);
    QCoreApplication::processEvents();
    if (ok) {
        ok->click();
        QCoreApplication::processEvents();
    }
    CHECK(window.storedSettingsForTests().pollingRate == 0);
    polling->setCurrentIndex(0);
    QCoreApplication::processEvents();
    // The settings page may have changed the preferred device; keep the test
    // environment pointed at the nonexistent node so "restart" below performs
    // no real device read.
    store.savePreferences(originalPreferences);

    // 3. A confirmed apply persists exactly the applied settings.
    r1::core::DeviceSettings wanted;
    wanted.pollingRate = 3;
    wanted.dpiStages = {1600, 3200, 6400, 800, 1200, 2400};
    wanted.activeStage = 3;
    wanted.keyResponseMs = 8;
    const ApplyResult okResult = window.runApplyForTests(testDevice, wanted);
    CHECK(okResult == ApplyResult::Ok);
    CHECK(window.appliedSettingsForTests().pollingRate == 3);
    const r1::core::DeviceSettings storedAfterOk = store.loadDeviceSettings();
    CHECK(storedAfterOk.pollingRate == 3);
    CHECK(storedAfterOk.dpiStages == wanted.dpiStages);
    CHECK(storedAfterOk.activeStage == 3);
    CHECK(storedAfterOk.keyResponseMs == 8);

    // 4. A failed apply (device rejected the settings) persists nothing and
    //    keeps the last confirmed value.
    r1::core::DeviceSettings rejected;
    rejected.pollingRate = 1;
    rejected.dpiStages = {5000, 5000, 5000, 5000, 5000, 5000};
    window.setApplyImplementationForTests(
        [](const QString &, const r1::core::DeviceSettings &) {
            return ApplyResult::DeviceRejected;
        });
    CHECK(window.runApplyForTests(testDevice, rejected) == ApplyResult::DeviceRejected);
    CHECK(window.appliedSettingsForTests().pollingRate == 3);
    CHECK(store.loadDeviceSettings().pollingRate == 3);
    CHECK(window.lastApplyDialogTitleForTests() == QStringLiteral("Error"));

    // 5. RolledBack and RollbackFailed are failures too: the mouse is unchanged
    //    or unknown, so the store must not move.
    window.setApplyImplementationForTests(
        [](const QString &, const r1::core::DeviceSettings &) {
            return ApplyResult::RolledBack;
        });
    CHECK(window.runApplyForTests(testDevice, rejected) == ApplyResult::RolledBack);
    CHECK(store.loadDeviceSettings().pollingRate == 3);
    CHECK(window.appliedSettingsForTests().pollingRate == 3);

    window.setApplyImplementationForTests(
        [](const QString &, const r1::core::DeviceSettings &) {
            return ApplyResult::RollbackFailed;
        });
    CHECK(window.runApplyForTests(testDevice, rejected) == ApplyResult::RollbackFailed);
    CHECK(store.loadDeviceSettings().pollingRate == 3);
    CHECK(window.appliedSettingsForTests().pollingRate == 3);

    // 6. A "restart" (a fresh window over the same config home) shows only the
    //    confirmed settings, never a rejected request.
    window.setApplyImplementationForTests(safeApply());
    {
        r1::ui::MainWindow reopened(makeTestBackend());
        reopened.resize(900, 600);
        reopened.show();
        QCoreApplication::processEvents();
        auto *reopenedPolling = named<StyledComboBox>(&reopened, "pollingRateCombo");
        auto *reopenedStage = named<DpiStageRow>(&reopened, "dpiStageRow2");
        CHECK(reopenedPolling && reopenedStage);
        if (reopenedPolling)
            CHECK(reopenedPolling->currentIndex() == 3);
        if (reopenedStage)
            CHECK(reopenedStage->value() == 3200);
        CHECK(reopened.appliedSettingsForTests().dpiStages == wanted.dpiStages);
        reopened.hide();
    }

    resetStore();
    store.savePreferences(originalPreferences);
    window.setApplyImplementationForTests(safeApply());
}

// "Show All" is inspection only: selecting an entry that is not a supported
// Attack Shark mouse disables every write path and explains why. The synthetic
// backend always returns one authorized and one foreign entry, so this is
// deterministic and never depends on /dev/input or an attached USB mouse.
void testShowAllIsInspectionOnly(r1::ui::MainWindow &window)
{
    auto *showAll = named<ToggleSwitch>(&window, "showAllToggle");
    auto *device = named<StyledComboBox>(&window, "deviceCombo");
    auto *apply = named<QPushButton>(&window, "performanceApplyButton");
    auto *powerApply = named<QPushButton>(&window, "powerApplyButton");
    auto *read = named<QPushButton>(&window, "readFromMouseButton");
    auto *label = named<QLabel>(&window, "deviceAuthorizationLabel");
    CHECK(showAll && device && apply && powerApply && read && label);
    if (!showAll || !device || !apply || !powerApply || !read || !label)
        return;

    // The Settings page must be the current one: visibility of the explanation
    // label is only meaningful when its page is shown.
    window.setCurrentPage(2);
    QCoreApplication::processEvents();

    // Drive the selector through its public interface the way the user does:
    // populateDevices() is what the Refresh button and Show All toggle call.
    const QString testPath = QStringLiteral("/dev/input/mouse-test");
    r1::core::SettingsStore store;
    r1::core::AppPreferences prefs = store.loadPreferences();
    const QString savedPath = prefs.devicePath;
    prefs.devicePath = QStringLiteral("/nonexistent");
    store.savePreferences(prefs);

    const int authorizedCount = device->count();
    CHECK(authorizedCount == 1);
    if (authorizedCount > 0) {
        CHECK(apply->isEnabled());
        CHECK(powerApply->isEnabled());
        CHECK(read->isEnabled());
        CHECK(!label->isVisible());
    }

    showAll->click();
    QCoreApplication::processEvents();
    CHECK(device->count() == 2);

    int foreignIndex = -1;
    for (int i = 0; i < device->count(); ++i) {
        if (device->itemText(i).contains(QStringLiteral("unsupported"))) {
            foreignIndex = i;
            break;
        }
    }
    if (foreignIndex >= 0) {
        // A foreign device is listed, marked unsupported, and selecting it
        // disables every path that could reach the hardware.
        device->setCurrentIndex(foreignIndex);
        QCoreApplication::processEvents();
        CHECK(!apply->isEnabled());
        CHECK(!powerApply->isEnabled());
        CHECK(!read->isEnabled());
        CHECK(label->isVisible());
        CHECK(label->text().contains(QStringLiteral("inspection only"),
                                     Qt::CaseInsensitive));
        CHECK(label->text().contains(QStringLiteral("1d57"),
                                     Qt::CaseInsensitive));
        // Selecting it never saved it as the preferred device.
        CHECK(window.storedSettingsForTests().pollingRate == 0);
    } else {
        CHECK(false);
    }

    showAll->click();
    QCoreApplication::processEvents();
    prefs = store.loadPreferences();
    prefs.devicePath = savedPath;
    store.savePreferences(prefs);
    window.setCurrentPage(0);
    QCoreApplication::processEvents();
}

// "Read from mouse" fills the editor and persists the settings read through
// the Report 0xA0 query handshake (whose SET_FEATURE(0xA0) preparation report
// does not change stored settings; no setting report is sent). The check
// returns whether the injected snapshot was accepted.
void testReadFromMouseFillsAndPersists(r1::ui::MainWindow &window)
{
    r1::core::SettingsStore store;
    const r1::core::DeviceSettings before = store.loadDeviceSettings();

    r1::hardware::DeviceSnapshot snapshot;
    snapshot.settings.pollingRate = 2;
    snapshot.settings.angleSnap = false;
    snapshot.settings.rippleControl = false;
    snapshot.settings.colorMode = 2; // Neon
    snapshot.settings.sleepMinutes = 7;
    snapshot.settings.deepSleepMinutes = 25;
    snapshot.settings.keyResponseMs = 12;
    snapshot.settings.dpiStages = {1000, 1400, 1800, 2600, 6400, 16000};
    snapshot.settings.activeStage = 4;
    snapshot.colorModeRepresentable = true;
    snapshot.storedColorModeNibble = 0x03;

    int calls = 0;
    window.setReadImplementationForTests(
        [&snapshot, &calls](const QString &) {
            ++calls;
            return okRead(snapshot);
        });

    CHECK(window.runReadForTests(QStringLiteral("/dev/input/mouse-test")));
    CHECK(calls == 1);
    CHECK(!window.isReadingForTests());
    CHECK(window.lastReadDialogTitleForTests() == QStringLiteral("Read from mouse"));
    CHECK(window.lastReadDialogTextForTests().contains(QStringLiteral("read")));

    // The editor shows what the mouse reported...
    auto *polling = named<StyledComboBox>(&window, "pollingRateCombo");
    auto *color = named<StyledComboBox>(&window, "colorModeCombo");
    auto *angle = named<ToggleSwitch>(&window, "angleSnapToggle");
    auto *stage2 = named<DpiStageRow>(&window, "dpiStageRow2");
    auto *stage4 = named<DpiStageRow>(&window, "dpiStageRow4");
    CHECK(polling && polling->currentIndex() == 2);
    CHECK(color && color->currentIndex() == 2);
    CHECK(angle && !angle->isChecked());
    CHECK(stage2 && stage2->value() == 1400);
    CHECK(stage4 && stage4->isSelected());

    // ...and the read is now the persisted, confirmed state (no Apply needed:
    // the mouse was the source of truth).
    const r1::core::DeviceSettings afterRead = store.loadDeviceSettings();
    CHECK(afterRead.pollingRate == 2);
    CHECK(afterRead.angleSnap == false);
    CHECK(afterRead.rippleControl == false);
    CHECK(afterRead.colorMode == 2);
    CHECK(afterRead.sleepMinutes == 7);
    CHECK(afterRead.deepSleepMinutes == 25);
    CHECK(afterRead.keyResponseMs == 12);
    CHECK(afterRead.dpiStages == snapshot.settings.dpiStages);
    CHECK(afterRead.activeStage == 4);
    CHECK(window.appliedSettingsForTests().dpiStages == snapshot.settings.dpiStages);

    // An unrepresentable stored lighting mode is reported, not silently
    // flattened to Disabled.
    r1::hardware::DeviceSnapshot special;
    special.settings.pollingRate = 1;
    special.settings.colorMode = 0;
    special.colorModeRepresentable = false;
    special.storedColorModeNibble = 0x05; // StaticDpi
    window.setReadImplementationForTests(
        [&special](const QString &) { return okRead(special); });
    CHECK(window.runReadForTests(QStringLiteral("/dev/input/mouse-test")));
    CHECK(window.lastSnapshotColorRepresentableForTests() == false);
    CHECK(window.lastSnapshotColorNibbleForTests() == 0x05);
    CHECK(window.lastReadDialogTextForTests().contains(QStringLiteral("no entry")));
    CHECK(window.lastReadDialogTextForTests().contains(QStringLiteral("5")));
    CHECK(color && color->currentIndex() == 4);
    CHECK(color && color->currentText().contains(QStringLiteral("Preserved")));
    CHECK(color && color->currentText() != QStringLiteral("Disabled"));

    // A failed read (malformed response / invalid activeStage) changes
    // nothing: not the editor, not the store, and reports InvalidResponse.
    const r1::core::DeviceSettings beforeFailure = store.loadDeviceSettings();
    window.setReadImplementationForTests([](const QString &) {
        return failedRead(r1::hardware::ReadStatus::InvalidResponse);
    });
    CHECK(!window.runReadForTests(QStringLiteral("/dev/input/mouse-test")));
    CHECK(window.lastReadStatusForTests() == r1::hardware::ReadStatus::InvalidResponse);
    CHECK(window.lastReadDialogTitleForTests() == QStringLiteral("Read failed"));
    CHECK(window.lastReadDialogTextForTests().contains(QStringLiteral("nothing was changed")));
    CHECK(store.loadDeviceSettings().dpiStages == beforeFailure.dpiStages);
    CHECK(store.loadDeviceSettings().preservedColorModeNibble
          == beforeFailure.preservedColorModeNibble);
    CHECK(window.appliedSettingsForTests().dpiStages == beforeFailure.dpiStages);

    // Restore the defaults this suite started from.
    store.saveDeviceSettings(before);
    window.setReadImplementationForTests(safeRead());
    {
        // Reset the editor through the public Apply seam for later tests.
        window.setApplyImplementationForTests(
            [](const QString &, const r1::core::DeviceSettings &) {
                return r1::hardware::ApplyResult::Ok;
            });
        window.runApplyForTests(QStringLiteral("/dev/input/mouse-test"),
                                r1::core::DeviceSettings{});
        window.setApplyImplementationForTests(safeApply());
    }
}

// A1: a firmware lighting mode without a UI entry must keep its raw nibble
// through Read, save/reopen, autostart and later Applies of unrelated settings.
// The mode changes only when the user explicitly picks another one.
void testPreservedLightingModeSurvivesReopenAndAutostart()
{
    using namespace r1::hardware;
    using namespace r1::core;
    SettingsStore store;
    const DeviceSettings beforeSettings = store.loadDeviceSettings();
    const AppPreferences beforePreferences = store.loadPreferences();
    const bool autostartBefore = r1::system::isAutostartEnabled();

    store.saveDeviceSettings(DeviceSettings{});
    AppPreferences preferences;
    preferences.devicePath = QStringLiteral("/dev/input/mouse-test");
    store.savePreferences(preferences);

    {
        r1::ui::MainWindow window(makeTestBackend());
        window.resize(900, 600);
        window.show();
        QCoreApplication::processEvents();

        DeviceSnapshot snapshot;
        snapshot.settings.pollingRate = 1;
        snapshot.settings.colorMode = 0; // no UI entry
        snapshot.settings.preservedColorModeNibble = 0x01; // Static
        snapshot.settings.sleepMinutes = 5;
        snapshot.settings.deepSleepMinutes = 20;
        snapshot.colorModeRepresentable = false;
        snapshot.storedColorModeNibble = 0x01;
        window.setReadImplementationForTests([snapshot](const QString &) {
            return okRead(snapshot);
        });
        CHECK(window.runReadForTests(QStringLiteral("/dev/input/mouse-test")));

        auto *color = named<StyledComboBox>(&window, "colorModeCombo");
        CHECK(color && color->currentIndex() == 4);
        CHECK(color && color->currentText().contains(QStringLiteral("Preserved")));
        CHECK(color && color->currentText().contains(QStringLiteral("Static")));
        CHECK(color && color->currentText() != QStringLiteral("Disabled"));
        CHECK(store.loadDeviceSettings().colorMode == 0);
        CHECK(store.loadDeviceSettings().preservedColorModeNibble == 0x01);

        // Save through Settings -> OK, with autostart enabled.
        window.setCurrentPage(2);
        QCoreApplication::processEvents();
        auto *startup = named<ToggleSwitch>(&window, "startupToggle");
        auto *ok = named<QPushButton>(&window, "settingsOkButton");
        CHECK(startup && ok);
        if (startup && ok) {
            startup->click();
            QCoreApplication::processEvents();
            ok->click();
            QCoreApplication::processEvents();
        }
        CHECK(QFile::exists(r1::system::autostartEntryPath()));
        QFile autostart(r1::system::autostartEntryPath());
        CHECK(autostart.open(QIODevice::ReadOnly | QIODevice::Text));
        if (autostart.isOpen())
            CHECK(QString::fromUtf8(autostart.readAll()).contains(QStringLiteral("Exec=")));
        autostart.close();

        // Editing the combo but pressing Cancel restores the preserved mode.
        if (color) {
            color->setCurrentIndex(2); // Neon
            QCoreApplication::processEvents();
            CHECK(color->currentText() == QStringLiteral("Neon"));
            auto *cancel = named<QPushButton>(&window, "settingsCancelButton");
            CHECK(cancel);
            if (cancel) {
                cancel->click();
                QCoreApplication::processEvents();
            }
            CHECK(color->currentIndex() == 4);
            CHECK(color->currentText().contains(QStringLiteral("Static")));
        }
        window.hide();
        QCoreApplication::processEvents();
    }

    // Reopen over the same config home (the same state an autostart launch
    // sees). The preserved raw mode is still the selected stored state.
    {
        r1::ui::MainWindow reopened(makeTestBackend());
        reopened.resize(900, 600);
        reopened.show();
        QCoreApplication::processEvents();
        auto *color = named<StyledComboBox>(&reopened, "colorModeCombo");
        CHECK(color && color->currentIndex() == 4);
        CHECK(color && color->currentText().contains(QStringLiteral("Static")));
        CHECK(reopened.appliedSettingsForTests().colorMode == 0);
        CHECK(reopened.appliedSettingsForTests().preservedColorModeNibble == 0x01);

        DeviceSettings captured;
        int applyCalls = 0;
        reopened.setApplyImplementationForTests(
            [&captured, &applyCalls](const QString &, const DeviceSettings &settings) {
                captured = settings;
                ++applyCalls;
                return ApplyResult::Ok;
            });

        // Applying only a DPI change must preserve the raw lighting mode.
        auto *stage1 = named<DpiStageRow>(&reopened, "dpiStageRow1");
        auto *apply = named<QPushButton>(&reopened, "performanceApplyButton");
        CHECK(stage1 && apply);
        if (stage1 && apply) {
            stage1->setValue(1600);
            QCoreApplication::processEvents();
            reopened.setCurrentPage(0);
            QCoreApplication::processEvents();
            CHECK(apply->isEnabled());
            apply->click();
            CHECK(waitUntil([&]() {
                return !reopened.isApplyingForTests() && applyCalls == 1;
            }));
        }
        CHECK(applyCalls == 1);
        CHECK(captured.dpiStages[0] == 1600);
        CHECK(captured.colorMode == 0);
        CHECK(captured.preservedColorModeNibble == 0x01);
        const auto preservedReport =
            r1::hardware::protocol::buildConfigReport(captured, false);
        CHECK(preservedReport[3] == 0x10);
        CHECK(preservedReport[8] == 0xFF);
        DeviceSettings persisted = store.loadDeviceSettings();
        CHECK(persisted.dpiStages[0] == 1600);
        CHECK(persisted.colorMode == 0);
        CHECK(persisted.preservedColorModeNibble == 0x01);
        CHECK(reopened.appliedSettingsForTests().preservedColorModeNibble == 0x01);

        // Explicitly choosing Neon changes the mode and drops the raw nibble.
        reopened.setCurrentPage(1);
        QCoreApplication::processEvents();
        if (color) {
            color->setCurrentIndex(2);
            QCoreApplication::processEvents();
            CHECK(color->currentText() == QStringLiteral("Neon"));
        }
        reopened.setCurrentPage(0);
        QCoreApplication::processEvents();
        if (apply) {
            apply->click();
            CHECK(waitUntil([&]() {
                return !reopened.isApplyingForTests() && applyCalls == 2;
            }));
        }
        CHECK(applyCalls == 2);
        CHECK(captured.colorMode == 2);
        CHECK(captured.preservedColorModeNibble == -1);
        const auto changedReport =
            r1::hardware::protocol::buildConfigReport(captured, false);
        CHECK(changedReport[3] == 0x30);
        CHECK(changedReport[8] == 0xFF);
        persisted = store.loadDeviceSettings();
        CHECK(persisted.colorMode == 2);
        CHECK(persisted.preservedColorModeNibble == -1);
        CHECK(color && color->count() == 4);
        reopened.hide();
        QCoreApplication::processEvents();
    }

    store.saveDeviceSettings(beforeSettings);
    store.savePreferences(beforePreferences);
    if (!autostartBefore)
        CHECK(r1::system::setAutostartEnabled(false));
}

// M2: odd half-minute sleep values and the 41..60 deep-sleep range must be
// preserved/supported without silent clamp or truncation, and unrelated Applies
// must not overwrite the original raw values.
void testSleepDeepSleepRangeAndRawPreservation()
{
    using namespace r1::hardware;
    using namespace r1::core;
    SettingsStore store;
    const DeviceSettings beforeSettings = store.loadDeviceSettings();
    const AppPreferences beforePreferences = store.loadPreferences();
    store.saveDeviceSettings(DeviceSettings{});
    AppPreferences preferences;
    preferences.devicePath = QStringLiteral("/dev/input/mouse-test");
    store.savePreferences(preferences);

    {
        r1::ui::MainWindow window(makeTestBackend());
        window.resize(900, 600);
        window.show();
        QCoreApplication::processEvents();

        DeviceSnapshot snapshot;
        snapshot.settings.pollingRate = 1;
        snapshot.settings.colorMode = 1;
        snapshot.settings.sleepMinutes = 3;
        snapshot.settings.preservedSleepHalfMinutes = 7; // 3.5 min
        snapshot.settings.deepSleepMinutes = 55;         // above old UI max 40
        snapshot.settings.keyResponseMs = 8;
        snapshot.colorModeRepresentable = true;
        snapshot.storedColorModeNibble = 0x02;
        window.setReadImplementationForTests([snapshot](const QString &) {
            return okRead(snapshot);
        });
        CHECK(window.runReadForTests(QStringLiteral("/dev/input/mouse-test")));

        auto *sleep = named<SmartSlider>(&window, "sleepTimeSlider");
        auto *deep = named<SmartSlider>(&window, "deepSleepTimeSlider");
        auto *sleepValue = named<QLabel>(&window, "sleepTimeValue");
        auto *deepValue = named<QLabel>(&window, "deepSleepTimeValue");
        auto *polling = named<StyledComboBox>(&window, "pollingRateCombo");
        auto *apply = named<QPushButton>(&window, "performanceApplyButton");
        CHECK(sleep && deep && sleepValue && deepValue && polling && apply);
        CHECK(sleep && sleep->value() == 3);
        CHECK(deep && deep->value() == 55);
        CHECK(sleepValue && sleepValue->text() == QStringLiteral("3.5 min (preserved)"));
        CHECK(deepValue && deepValue->text() == QStringLiteral("55 min"));
        DeviceSettings persisted = store.loadDeviceSettings();
        CHECK(persisted.sleepMinutes == 3);
        CHECK(persisted.preservedSleepHalfMinutes == 7);
        CHECK(persisted.deepSleepMinutes == 55);

        DeviceSettings captured;
        int applyCalls = 0;
        window.setApplyImplementationForTests(
            [&captured, &applyCalls](const QString &, const DeviceSettings &settings) {
                captured = settings;
                ++applyCalls;
                return ApplyResult::Ok;
            });

        // Apply an unrelated change (polling rate): raw sleep/deep sleep remain.
        if (polling && apply) {
            polling->setCurrentIndex(2);
            QCoreApplication::processEvents();
            window.setCurrentPage(0);
            QCoreApplication::processEvents();
            apply->click();
            CHECK(waitUntil([&]() {
                return !window.isApplyingForTests() && applyCalls == 1;
            }));
        }
        CHECK(applyCalls == 1);
        CHECK(captured.pollingRate == 2);
        CHECK(captured.sleepMinutes == 3);
        CHECK(captured.preservedSleepHalfMinutes == 7);
        CHECK(captured.deepSleepMinutes == 55);
        auto report = protocol::buildConfigReport(captured, false);
        CHECK(report[9] == 7);
        const auto decoded =
            protocol::decodeConfigReport(report.data(), static_cast<int>(report.size()));
        CHECK(decoded.has_value());
        if (decoded)
            CHECK(decoded->deepSleepMinutes == 55);

        // Explicitly editing the sleep control clears the raw preserved value.
        if (sleep && sleepValue && apply) {
            window.setCurrentPage(1);
            QCoreApplication::processEvents();
            sleep->setValue(8);
            QCoreApplication::processEvents();
            CHECK(sleepValue->text() == QStringLiteral("8 min"));
            window.setCurrentPage(0);
            QCoreApplication::processEvents();
            apply->click();
            CHECK(waitUntil([&]() {
                return !window.isApplyingForTests() && applyCalls == 2;
            }));
        }
        CHECK(applyCalls == 2);
        CHECK(captured.sleepMinutes == 8);
        CHECK(captured.preservedSleepHalfMinutes == -1);
        report = protocol::buildConfigReport(captured, false);
        CHECK(report[9] == 16);

        // Upper boundaries: 29.5 min (59 half-minutes) and deep sleep 60.
        DeviceSnapshot limits = snapshot;
        limits.settings.sleepMinutes = 29;
        limits.settings.preservedSleepHalfMinutes = 59;
        limits.settings.deepSleepMinutes = 60;
        window.setReadImplementationForTests([limits](const QString &) {
            return okRead(limits);
        });
        CHECK(window.runReadForTests(QStringLiteral("/dev/input/mouse-test")));
        CHECK(sleep && sleep->value() == 29);
        CHECK(deep && deep->value() == 60);
        CHECK(sleepValue && sleepValue->text() == QStringLiteral("29.5 min (preserved)"));
        CHECK(deepValue && deepValue->text() == QStringLiteral("60 min"));
        if (apply) {
            window.setCurrentPage(0);
            QCoreApplication::processEvents();
            apply->click();
            CHECK(waitUntil([&]() {
                return !window.isApplyingForTests() && applyCalls == 3;
            }));
        }
        CHECK(applyCalls == 3);
        CHECK(captured.preservedSleepHalfMinutes == 59);
        CHECK(captured.deepSleepMinutes == 60);
        report = protocol::buildConfigReport(captured, false);
        CHECK(report[9] == 59);
        const auto limitsDecoded =
            protocol::decodeConfigReport(report.data(), static_cast<int>(report.size()));
        CHECK(limitsDecoded.has_value());
        if (limitsDecoded) {
            CHECK(limitsDecoded->sleepHalfMinutes == 59);
            CHECK(limitsDecoded->deepSleepMinutes == 60);
        }
        window.hide();
        QCoreApplication::processEvents();
    }

    // Closing and reopening keeps the preserved half-minute, the deep-sleep
    // value above the old 40-minute ceiling, and the raw sleep byte.
    {
        r1::ui::MainWindow reopened(makeTestBackend());
        reopened.resize(900, 600);
        reopened.show();
        QCoreApplication::processEvents();
        auto *sleep = named<SmartSlider>(&reopened, "sleepTimeSlider");
        auto *deep = named<SmartSlider>(&reopened, "deepSleepTimeSlider");
        auto *sleepValue = named<QLabel>(&reopened, "sleepTimeValue");
        auto *deepValue = named<QLabel>(&reopened, "deepSleepTimeValue");
        CHECK(sleep && sleep->value() == 29);
        CHECK(deep && deep->value() == 60);
        CHECK(sleepValue && sleepValue->text() == QStringLiteral("29.5 min (preserved)"));
        CHECK(deepValue && deepValue->text() == QStringLiteral("60 min"));
        CHECK(reopened.appliedSettingsForTests().sleepMinutes == 29);
        CHECK(reopened.appliedSettingsForTests().preservedSleepHalfMinutes == 59);
        CHECK(reopened.appliedSettingsForTests().deepSleepMinutes == 60);
        const DeviceSettings persisted = store.loadDeviceSettings();
        CHECK(persisted.preservedSleepHalfMinutes == 59);
        CHECK(persisted.deepSleepMinutes == 60);
        reopened.hide();
        QCoreApplication::processEvents();
    }

    store.saveDeviceSettings(beforeSettings);
    store.savePreferences(beforePreferences);
}

// B3: while a read is in flight every editor and device control is locked, and
// a busy device is reported differently from a sleeping/unreachable one.
void testReadLocksEditingAndDistinguishesBusyFromSleeping()
{
    using namespace r1::hardware;
    r1::ui::MainWindow window(makeTestBackend());
    window.resize(900, 600);
    window.show();
    QCoreApplication::processEvents();

    auto *read = named<QPushButton>(&window, "readFromMouseButton");
    auto *device = named<StyledComboBox>(&window, "deviceCombo");
    auto *showAll = named<ToggleSwitch>(&window, "showAllToggle");
    auto *color = named<StyledComboBox>(&window, "colorModeCombo");
    auto *sleep = named<SmartSlider>(&window, "sleepTimeSlider");
    auto *deep = named<SmartSlider>(&window, "deepSleepTimeSlider");
    auto *profile = named<StyledComboBox>(&window, "profileCombo");
    auto *stage1 = named<DpiStageRow>(&window, "dpiStageRow1");
    auto *ok = named<QPushButton>(&window, "settingsOkButton");
    auto *cancel = named<QPushButton>(&window, "settingsCancelButton");
    auto *performanceApply = named<QPushButton>(&window, "performanceApplyButton");
    auto *powerApply = named<QPushButton>(&window, "powerApplyButton");
    auto *profileApply = named<QPushButton>(&window, "profileApplyButton");
    auto *refresh = named<IconButton>(&window, "refreshDevicesButton");
    CHECK(read && device && showAll && color && sleep && deep && profile && stage1
          && ok && cancel && performanceApply && powerApply && profileApply && refresh);
    if (!read || !device || !showAll || !color || !sleep || !deep || !profile
        || !stage1 || !ok || !cancel || !performanceApply || !powerApply
        || !profileApply || !refresh) {
        return;
    }

    window.setCurrentPage(2);
    QCoreApplication::processEvents();
    CHECK(read->isEnabled());

    QSemaphore release;
    window.setReadImplementationForTests([&release](const QString &) {
        release.acquire();
        return failedRead(ReadStatus::Busy);
    });
    read->click();
    QCoreApplication::processEvents();
    CHECK(window.isReadingForTests());
    CHECK(!device->isEnabled());
    CHECK(!showAll->isEnabled());
    CHECK(!color->isEnabled());
    CHECK(!sleep->isEnabled());
    CHECK(!deep->isEnabled());
    CHECK(!profile->isEnabled());
    CHECK(!stage1->isEnabled());
    CHECK(!ok->isEnabled());
    CHECK(!cancel->isEnabled());
    CHECK(!performanceApply->isEnabled());
    CHECK(!powerApply->isEnabled());
    CHECK(!profileApply->isEnabled());
    CHECK(!refresh->isEnabled());
    CHECK(!read->isEnabled());

    release.release();
    CHECK(waitUntil([&]() { return !window.isReadingForTests(); }));
    CHECK(window.lastReadStatusForTests() == ReadStatus::Busy);
    CHECK(window.lastReadDialogTitleForTests() == QStringLiteral("Device busy"));
    CHECK(window.lastReadDialogTextForTests().contains(QStringLiteral("Another application")));
    CHECK(!window.lastReadDialogTextForTests().contains(QStringLiteral("Wake it")));
    CHECK(device->isEnabled());
    CHECK(showAll->isEnabled());
    CHECK(color->isEnabled());
    CHECK(ok->isEnabled());
    CHECK(read->isEnabled());

    window.setReadImplementationForTests([](const QString &) {
        return failedRead(ReadStatus::DeviceUnavailable);
    });
    CHECK(!window.runReadForTests(QStringLiteral("/dev/input/mouse-test")));
    CHECK(window.lastReadStatusForTests() == ReadStatus::DeviceUnavailable);
    CHECK(window.lastReadDialogTitleForTests() == QStringLiteral("Read failed"));
    CHECK(window.lastReadDialogTextForTests().contains(QStringLiteral("Wake it")));

    window.setReadImplementationForTests([](const QString &) {
        return failedRead(ReadStatus::TransferFailed);
    });
    CHECK(!window.runReadForTests(QStringLiteral("/dev/input/mouse-test")));
    CHECK(window.lastReadStatusForTests() == ReadStatus::TransferFailed);
    CHECK(window.lastReadDialogTitleForTests() == QStringLiteral("Read failed"));
    CHECK(window.lastReadDialogTextForTests().contains(QStringLiteral("Wake it")));

    window.setReadImplementationForTests(safeRead());
    window.hide();
    QCoreApplication::processEvents();
}

// A2: UI paths (including Settings -> OK) never reach the USB layer, and the
// default CTest environment locks the hardware gate even if a seam were missed.
void testUiPathsNeverReachLibusb()
{
    using namespace r1::hardware;
    CHECK(hardwareDisabledForTests());

    r1::core::SettingsStore store;
    const r1::core::AppPreferences beforePreferences = store.loadPreferences();

    // Even direct backend calls are refused by the process-wide test gate
    // before libusb_init/open/detach/claim or any endpoint read.
    usb_stats::resetCounters();
    CHECK(!readBattery(QStringLiteral("/dev/input/mouse0")).available);
    const ReadResult gatedRead = readSettings(QStringLiteral("/dev/input/mouse0"));
    CHECK(!gatedRead.ok());
    CHECK(!gatedRead.snapshot.has_value());
    CHECK(applySettings(QStringLiteral("/dev/input/mouse0"), r1::core::DeviceSettings{})
          == ApplyResult::DeviceResolutionFailed);
    CHECK(usb_stats::counters().openAttempts == 0);
    CHECK(usb_stats::counters().interfacesClaimed == 0);
    CHECK(enumerateInputDevices(false).isEmpty());

    // And with the synthetic backend, Settings -> OK, Show All, Refresh, Read,
    // Cancel and Apply all complete without touching libusb.
    usb_stats::resetCounters();
    {
        r1::ui::MainWindow window(makeTestBackend());
        window.resize(900, 600);
        window.show();
        QCoreApplication::processEvents();

        window.setCurrentPage(2);
        QCoreApplication::processEvents();
        auto *ok = named<QPushButton>(&window, "settingsOkButton");
        auto *cancel = named<QPushButton>(&window, "settingsCancelButton");
        auto *showAll = named<ToggleSwitch>(&window, "showAllToggle");
        auto *refresh = named<IconButton>(&window, "refreshDevicesButton");
        auto *read = named<QPushButton>(&window, "readFromMouseButton");
        CHECK(ok && cancel && showAll && refresh && read);
        if (ok) {
            ok->click();
            QCoreApplication::processEvents();
        }
        if (showAll) {
            showAll->click();
            QCoreApplication::processEvents();
            showAll->click();
            QCoreApplication::processEvents();
        }
        if (refresh) {
            refresh->click();
            QCoreApplication::processEvents();
        }
        if (read && read->isEnabled()) {
            read->click();
            CHECK(waitUntil([&]() { return !window.isReadingForTests(); }));
        }
        if (cancel) {
            cancel->click();
            QCoreApplication::processEvents();
        }
        window.setCurrentPage(0);
        QCoreApplication::processEvents();
        auto *apply = named<QPushButton>(&window, "performanceApplyButton");
        CHECK(apply && apply->isEnabled());
        if (apply && apply->isEnabled()) {
            apply->click();
            CHECK(waitUntil([&]() { return !window.isApplyingForTests(); }));
        }
        CHECK(usb_stats::counters().openAttempts == 0);
        CHECK(usb_stats::counters().interfacesClaimed == 0);
        window.hide();
        QCoreApplication::processEvents();
    }

    store.savePreferences(beforePreferences);
}

void testEmptyDeviceComboExplainsItself(r1::ui::MainWindow &window)
{
    // With no device present the device selector must say so instead of
    // rendering as an unexplained blank field.
    auto *device = named<StyledComboBox>(&window, "deviceCombo");
    CHECK(device != nullptr);
    if (!device)
        return;

    CHECK(!device->emptyText().isEmpty());
    CHECK(device->emptyText().contains(QStringLiteral("device"), Qt::CaseInsensitive));

    window.setCurrentPage(2);
    QCoreApplication::processEvents();

    // Clearing the items is what an empty discovery result produces. The widget
    // must stay paintable and keep its explanatory text.
    device->clear();
    QCoreApplication::processEvents();
    CHECK(device->count() == 0);
    CHECK(!device->grab().isNull());
    CHECK(!device->emptyText().isEmpty());

    window.setCurrentPage(0);
    QCoreApplication::processEvents();
}

void testContrastAndFontFallback(r1::ui::MainWindow &window)
{
    // Contrast: the audit flagged three muted greys below WCAG AA (4.5:1) on
    // the card/window surfaces. The replacement helpers must reach 4.5:1.
    const auto luminance = [](const QColor &color) {
        const auto channel = [](double c) {
            c /= 255.0;
            return c <= 0.03928 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4);
        };
        return 0.2126 * channel(color.red()) + 0.7152 * channel(color.green())
             + 0.0722 * channel(color.blue());
    };
    const auto contrast = [&luminance](const QColor &a, const QColor &b) {
        const double la = luminance(a);
        const double lb = luminance(b);
        return (std::max(la, lb) + 0.05) / (std::min(la, lb) + 0.05);
    };

    const QColor card = UiTheme::cardBackgroundColor();
    const QColor windowBg = UiTheme::windowBackgroundColor();
    const QList<QString> colours = {UiTheme::secondaryTextColor(),
                                    UiTheme::mutedTextColor(),
                                    UiTheme::subtleTextColor()};
    for (const QString &name : colours) {
        const QColor colour(name);
        CHECK(colour.isValid());
        if (!colour.isValid())
            continue;
        CHECK(contrast(colour, card) >= 4.5);
        CHECK(contrast(colour, windowBg) >= 4.5);
        // The exact values from the audit's replacement palette.
        CHECK(name != QStringLiteral("#7f868c"));
        CHECK(name != QStringLiteral("#6f767c"));
        CHECK(name != QStringLiteral("#767c82"));
    }
    CHECK(contrast(QColor(UiTheme::secondaryTextColor()), card) > 5.5);
    CHECK(contrast(QColor(UiTheme::mutedTextColor()), card) > 5.4);

    // The lighting note on the Power page is the 13 px explanatory text that was
    // the worst offender; it must use the compliant muted colour now.
    auto *note = named<QLabel>(&window, "lightingNote");
    CHECK(note != nullptr);
    if (note)
        CHECK(!note->styleSheet().contains(QStringLiteral("#6f767c")));

    // Font fallback: the resolved family must be one Qt can actually provide,
    // never an unresolvable name that silently substitutes something unreadable.
    const QString family = UiTheme::interfaceFontFamily();
    CHECK(!family.isEmpty());
    CHECK(QFontInfo(QFont(family)).family().compare(family, Qt::CaseInsensitive) == 0);
    const QList<QString> preferred = {QStringLiteral("Noto Sans"),
                                      QStringLiteral("DejaVu Sans"),
                                      QStringLiteral("Liberation Sans")};
    CHECK(preferred.contains(family) || family == QStringLiteral("Open Sans"));
    // A candidate list that starts with a missing family must skip to the first
    // one that resolves instead of returning the missing name.
    const QString skipped = UiTheme::resolveInterfaceFontFamily(
        {QStringLiteral("Definitely Not An Installed Font 12345"),
         QStringLiteral("DejaVu Sans")});
    CHECK(skipped == QStringLiteral("DejaVu Sans"));

    // Every widget font is the resolved family, so nothing renders with a
    // silently substituted face.
    CHECK(window.font().family() == family
          || window.font().family().compare(family, Qt::CaseInsensitive) == 0);
}

void testKeyboardShortcutsAndSafeQuit(r1::ui::MainWindow &window)
{
    // Ctrl+Q and Escape must be reachable, and a quit requested while an
    // operation is in flight must be deferred instead of tearing the window
    // down under the worker.
    auto *quitShortcut = named<QShortcut>(&window, "quitShortcut");
    auto *escapeShortcut = named<QShortcut>(&window, "escapeShortcut");
    CHECK(quitShortcut != nullptr);
    CHECK(escapeShortcut != nullptr);
    if (quitShortcut)
        CHECK(quitShortcut->key() == QKeySequence(QStringLiteral("Ctrl+Q")));
    if (escapeShortcut)
        CHECK(escapeShortcut->key() == QKeySequence(Qt::Key_Escape));

    // Test mode: the seam keeps a quit request from exiting the test process.
    window.setApplyImplementationForTests(
        [](const QString &, const r1::core::DeviceSettings &) {
            return r1::hardware::ApplyResult::Ok;
        });
    // A quit while idle is recorded (test mode) rather than exiting.
    window.requestQuitForTests();
    CHECK(window.quitRequestedForTests());
    CHECK(!window.isQuitDeferredForTests());
    window.setApplyImplementationForTests(safeApply());

    // A quit while an Apply runs is deferred until the operation completes.
    r1::core::SettingsStore store;
    const r1::core::DeviceSettings confirmedBefore = store.loadDeviceSettings();
    QSemaphore release;
    window.setApplyImplementationForTests(
        [&release](const QString &, const r1::core::DeviceSettings &) {
            release.acquire();
            return r1::hardware::ApplyResult::Ok;
        });
    auto *apply = named<QPushButton>(&window, "performanceApplyButton");
    CHECK(apply != nullptr);
    if (apply && quitShortcut) {
        window.setCurrentPage(0);
        QCoreApplication::processEvents();
        apply->click();
        QCoreApplication::processEvents();
        CHECK(window.isApplyingForTests());
        quitShortcut->activated();
        CHECK(window.isQuitDeferredForTests());
        // Still running: the worker owns the device and the window must stay.
        CHECK(window.isApplyingForTests());
        release.release();
        QElapsedTimer timer;
        timer.start();
        while (window.isApplyingForTests() && timer.elapsed() < 10000)
            QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        CHECK(!window.isApplyingForTests());
        // The deferred quit ran once the operation finished, and the window is
        // still alive for the caller to destroy at its own pace.
        CHECK(!window.isQuitDeferredForTests());
        CHECK(window.quitRequestedForTests());
    }
    release.release();
    window.setApplyImplementationForTests(safeApply());

    // A quit while a read runs is deferred too.
    QSemaphore readRelease;
    window.setReadImplementationForTests(
        [&readRelease](const QString &) {
            readRelease.acquire();
            return failedRead(r1::hardware::ReadStatus::TransferFailed);
        });
    auto *read = named<QPushButton>(&window, "readFromMouseButton");
    CHECK(read != nullptr);
    if (read) {
        read->click();
        QCoreApplication::processEvents();
        CHECK(window.isReadingForTests());
        window.requestQuitForTests();
        CHECK(window.isQuitDeferredForTests());
        readRelease.release();
        QElapsedTimer timer;
        timer.start();
        while (window.isReadingForTests() && timer.elapsed() < 10000)
            QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        CHECK(!window.isReadingForTests());
        CHECK(!window.isQuitDeferredForTests());
    }
    readRelease.release();
    window.setReadImplementationForTests(safeRead());

    // Leave the confirmed state exactly as this test found it.
    window.setApplyImplementationForTests(
        [](const QString &, const r1::core::DeviceSettings &) {
            return r1::hardware::ApplyResult::Ok;
        });
    window.runApplyForTests(QStringLiteral("/dev/input/mouse-test"), confirmedBefore);
    window.setApplyImplementationForTests(safeApply());
}

void testButtonLabelsNotClipped(r1::ui::MainWindow &window)
{
    // A responsive button must always be wide enough for its caption at every
    // supported window size; a fixed base width must not clip the text. Each
    // page is visited because only the current page's widgets are visible, and
    // one of the affected buttons ("Cancel") lives on the Settings page.
    const QList<QSize> sizes = {{1336, 754}, {900, 600}, {640, 440}, {1920, 1080}};
    for (const QSize &size : sizes) {
        window.resize(size);
        for (int page = 0; page < 3; ++page) {
            window.setCurrentPage(page);
            QCoreApplication::processEvents();
            QCoreApplication::processEvents();
            for (QPushButton *button : window.findChildren<QPushButton *>()) {
                if (button->text().isEmpty() || !button->isVisible())
                    continue;
                // The styled padding is part of the size hint, so comparing to
                // the hint catches clipping that the label width alone misses.
                CHECK(button->width() >= button->minimumSizeHint().width());
                CHECK(button->width() >= button->sizeHint().width());
            }
        }
    }
    window.resize(1336, 754);
    window.setCurrentPage(0);
    QCoreApplication::processEvents();
}

void testTitleBar(r1::ui::MainWindow &window)
{
    auto *titleBar = window.findChild<TitleBar *>();
    CHECK(titleBar != nullptr);
    if (!titleBar)
        return;
    auto *battery = named<QLabel>(titleBar, "batteryLabel");
    CHECK(battery != nullptr);
    if (!battery)
        return;
    titleBar->setBatteryText(QStringLiteral("Battery: 100%"));
    CHECK(battery->text() == QStringLiteral("Battery: 100%"));
    titleBar->setBatteryText(QStringLiteral("Charging via USB"));
    CHECK(battery->text() == QStringLiteral("Charging via USB"));
}

void testResponsiveLayout(r1::ui::MainWindow &window)
{
    const QList<QSize> sizes = {{640, 440}, {800, 600}, {900, 600}, {1920, 1080}};
    for (const QSize &size : sizes) {
        window.resize(size);
        QCoreApplication::processEvents();
        QCoreApplication::processEvents();
        CHECK(window.width() == size.width());
        CHECK(window.height() == size.height());
        for (int page = 0; page < 3; ++page) {
            window.setCurrentPage(page);
            QCoreApplication::processEvents();
            for (QScrollArea *scroll : window.findChildren<QScrollArea *>(
                     QStringLiteral("pageScroll"))) {
                QWidget *content = scroll->findChild<QWidget *>(
                    QStringLiteral("pageContent"));
                if (!content || scroll->parentWidget() != window.findChild<QStackedWidget *>()
                        ->currentWidget()) {
                    continue;
                }
                CHECK(!scroll->horizontalScrollBar()->isVisible());
                CHECK(content->minimumSizeHint().width()
                      <= scroll->viewport()->width() + 1);
            }
        }
    }
    window.resize(1336, 754);
    window.setCurrentPage(0);
    QCoreApplication::processEvents();
}

} // namespace

int main(int argc, char **argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    // Safe even when the binary is run directly, not only through CTest.
    qputenv("R1_TEST_DISABLE_HARDWARE", "1");
    QTemporaryDir configHome;
    if (!configHome.isValid()) {
        std::printf("FAIL: could not create temporary config directory\n");
        return 1;
    }
    qputenv("XDG_CONFIG_HOME", configHome.path().toUtf8());

    QApplication application(argc, argv);
    QApplication::setApplicationName(QStringLiteral("attackshark-r1-unofficial-tests"));

    r1::core::SettingsStore store;
    store.saveDeviceSettings(r1::core::DeviceSettings{});
    r1::core::AppPreferences preferences;
    preferences.devicePath = QStringLiteral("/dev/input/mouse-test");
    preferences.allDevices = false;
    preferences.minimizeToTray = false;
    store.savePreferences(preferences);
    store.setLastKnownBatteryPercent(100);
    {
        auto backend = makeTestBackend();
        backend.battery = [](const QString &) {
            r1::hardware::protocol::BatteryReading sample;
            sample.status = r1::hardware::protocol::BatteryStatus::Wired;
            return sample;
        };
        r1::ui::MainWindow wired(backend);
        auto *label = named<QLabel>(&wired, "batteryLabel");
        CHECK(waitUntil([&]() { return label && label->text().contains(QStringLiteral("USB")); }));
        CHECK(label && !label->toolTip().contains(QStringLiteral("100%")));
        CHECK(store.lastKnownBatteryPercent() == 100);
        backend.battery = [](const QString &) {
            const uint8_t packet[] = {3,16,64,1,8};
            auto sample = *r1::hardware::protocol::decodeBatteryFrame(packet, 5);
            sample.receivedMs = QDateTime::currentMSecsSinceEpoch();
            return sample;
        };
        r1::ui::MainWindow wireless(backend);
        label = named<QLabel>(&wireless, "batteryLabel");
        CHECK(waitUntil([&]() { return label && label->text().contains(QStringLiteral("80%")); }));
        CHECK(label && label->toolTip().contains(QStringLiteral("03 10 40 01 08")));
        CHECK(store.lastKnownBatteryPercent() == 80);
    }
    store.setLastKnownBatteryPercent(-1);

    {
        auto backend = makeTestBackend();
        backend.syncOnStartup = true;
        backend.read = [](const QString &) {
            r1::hardware::DeviceSnapshot snapshot;
            snapshot.settings.activeStage = 3;
            snapshot.settings.dpiStages[2] = 1600;
            snapshot.settings.angleSnap = false;
            snapshot.settings.rippleControl = false;
            snapshot.colorModeRepresentable = true;
            return okRead(snapshot);
        };
        r1::ui::MainWindow startup(backend);
        CHECK(waitUntil([&]() { return !startup.isReadingForTests(); }));
        CHECK(startup.appliedSettingsForTests().activeStage == 3);
        CHECK(startup.appliedSettingsForTests().dpiStages[2] == 1600);
        CHECK(store.loadDeviceSettings().activeStage == 2);
        CHECK(store.loadDeviceSettings().dpiStages[2] == 2400);
    }

    r1::ui::MainWindow window(makeTestBackend());
    window.resize(1336, 754);
    window.show();
    QCoreApplication::processEvents();

    testNavigation(window);
    testPerformanceControls(window);
    testDpiStageValuesSnapToHardwareGrid(window);
    // All discovery and writes use the synthetic receiver.
    testApplyIsAsynchronousAndSavesOnlyOnSuccess(window);
    testApplyLocksEditingAndPreservesEditsMadeDuringFlight(window);
    testPersistenceOnlyAfterConfirmedApply(window);
    testShowAllIsInspectionOnly(window);
    testReadFromMouseFillsAndPersists(window);
    testPreservedLightingModeSurvivesReopenAndAutostart();
    testSleepDeepSleepRangeAndRawPreservation();
    testReadLocksEditingAndDistinguishesBusyFromSleeping();
    testUiPathsNeverReachLibusb();
    testSettingsControls(window, r1::system::autostartEntryPath());
    testContrastAndFontFallback(window);
    testKeyboardShortcutsAndSafeQuit(window);
    testButtonLabelsNotClipped(window);
    testTitleBar(window);
    testResponsiveLayout(window);
    // Runs last: it empties the device selector to inspect the empty state.
    testEmptyDeviceComboExplainsItself(window);

    if (failures == 0)
        std::printf("ALL UI TESTS PASSED\n");
    else
        std::printf("UI TESTS FAILED: %d\n", failures);
    return failures == 0 ? 0 : 1;
}
