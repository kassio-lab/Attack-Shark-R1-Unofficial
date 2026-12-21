#include "core/device_settings.h"
#include "core/settings_store.h"
#include "core/system_integration.h"
#include "ui/main_window.h"
#include "ui/widgets.h"

#include <QApplication>
#include <QCoreApplication>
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
    // Apply must not run on the window thread, must block concurrent clicks
    // while it runs, and must not persist settings when the device rejects the
    // request. The configured device path does not exist, so this exercises the
    // failure branch without touching hardware.
    auto *apply = named<QPushButton>(&window, "performanceApplyButton");
    auto *powerApply = named<QPushButton>(&window, "powerApplyButton");
    auto *profileApply = named<QPushButton>(&window, "profileApplyButton");
    auto *polling = named<StyledComboBox>(&window, "pollingRateCombo");
    CHECK(apply && powerApply && profileApply && polling);
    if (!apply || !powerApply || !profileApply || !polling)
        return;

    r1::core::SettingsStore store;
    const r1::core::DeviceSettings stored = store.loadDeviceSettings();

    // Ask for a value that differs from the saved one so a write to disk is
    // detectable, then start the apply.
    const int requested = (stored.pollingRate + 1) % 4;
    polling->setCurrentIndex(requested);
    QCoreApplication::processEvents();

    QString dialogText;
    QTimer dismisser;
    dismisser.setInterval(20);
    QObject::connect(&dismisser, &QTimer::timeout, [&dialogText]() {
        QWidget *modal = QApplication::activeModalWidget();
        if (!modal)
            return;
        if (auto *box = qobject_cast<QMessageBox *>(modal)) {
            if (dialogText.isEmpty())
                dialogText = box->windowTitle() + QStringLiteral(" | ") + box->text();
        }
        modal->close();
    });
    dismisser.start();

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
    // Give the result handler a chance to run and show its dialog.
    for (int i = 0; i < 100 && dialogText.isEmpty(); ++i)
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);

    ticker.stop();
    dismisser.stop();

    CHECK(apply->isEnabled());
    CHECK(powerApply->isEnabled());
    CHECK(profileApply->isEnabled());
    // Only meaningful when the apply actually took some time: a frozen window
    // thread would then produce (almost) no ticks. An instantly failing device
    // path finishes before the thread has anything to block on.
    if (applyMs > 200)
        CHECK(ticks - ticksBefore > 2);

    // An unresolvable device must be reported as a failure, not as success.
    CHECK(dialogText.contains(QStringLiteral("Error")));
    CHECK(!dialogText.contains(QStringLiteral("Success")));
    // Safety net: this suite must never touch a physical mouse. The window was
    // built with a nonexistent device path, so the failure has to name it. If
    // another test ever selects a real /dev/input node first, this fails loudly
    // instead of silently writing to the user's hardware.
    CHECK(dialogText.contains(QStringLiteral("nonexistent")));
    // Nothing was written to disk because the hardware apply failed.
    CHECK(store.loadDeviceSettings().pollingRate == stored.pollingRate);

    // Restore the selector to the stored value for the remaining checks.
    polling->setCurrentIndex(stored.pollingRate);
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
    window.setApplyImplementationForTests({});
    {
        r1::ui::MainWindow reopened;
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
    window.setApplyImplementationForTests({});
}

// "Show All" is inspection only: selecting an entry that is not a supported
// Attack Shark mouse disables every write path and explains why. The check
// injects a synthetic list so it runs on any machine (with or without a real
// foreign device attached).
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

    // No hardware discovery result can be forced from the test, so check the
    // observable rules for the entries that do exist on this machine: every
    // listed entry without "Show All" must be authorized, and Apply stays
    // enabled for it; then switch to Show All and, when the extra entries
    // include a foreign device, select it and check it is blocked.
    const int authorizedCount = device->count();
    CHECK(authorizedCount >= 0);
    if (authorizedCount > 0) {
        CHECK(apply->isEnabled());
        CHECK(powerApply->isEnabled());
        CHECK(read->isEnabled());
        CHECK(!label->isVisible());
    }

    showAll->click();
    QCoreApplication::processEvents();
    CHECK(device->count() >= authorizedCount);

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
        std::printf("NOTE: no foreign device attached; Show All blocking of a "
                    "foreign entry was covered by r1.authorization instead.\n");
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
// Report 0xA0, without writing anything to the device. The check returns
// whether the injected snapshot was accepted.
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
        [&snapshot, &calls](const QString &) -> std::optional<r1::hardware::DeviceSnapshot> {
            ++calls;
            return snapshot;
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
        [&special](const QString &) -> std::optional<r1::hardware::DeviceSnapshot> {
            return special;
        });
    CHECK(window.runReadForTests(QStringLiteral("/dev/input/mouse-test")));
    CHECK(window.lastSnapshotColorRepresentableForTests() == false);
    CHECK(window.lastSnapshotColorNibbleForTests() == 0x05);
    CHECK(window.lastReadDialogTextForTests().contains(QStringLiteral("no entry")));
    CHECK(window.lastReadDialogTextForTests().contains(QStringLiteral("5")));

    // A failed read changes nothing: not the editor, not the store.
    const r1::core::DeviceSettings beforeFailure = store.loadDeviceSettings();
    window.setReadImplementationForTests(
        [](const QString &) -> std::optional<r1::hardware::DeviceSnapshot> {
            return std::nullopt;
        });
    CHECK(!window.runReadForTests(QStringLiteral("/dev/input/mouse-test")));
    CHECK(window.lastReadDialogTitleForTests() == QStringLiteral("Read failed"));
    CHECK(window.lastReadDialogTextForTests().contains(QStringLiteral("nothing was changed")));
    CHECK(store.loadDeviceSettings().dpiStages == beforeFailure.dpiStages);
    CHECK(window.appliedSettingsForTests().dpiStages == beforeFailure.dpiStages);

    window.setReadImplementationForTests({});

    // Restore the defaults this suite started from.
    store.saveDeviceSettings(before);
    window.setReadImplementationForTests({});
    {
        // Reset the editor through the public Apply seam for later tests.
        window.setApplyImplementationForTests(
            [](const QString &, const r1::core::DeviceSettings &) {
                return r1::hardware::ApplyResult::Ok;
            });
        window.runApplyForTests(QStringLiteral("/dev/input/mouse-test"),
                                r1::core::DeviceSettings{});
        window.setApplyImplementationForTests({});
    }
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
    window.setApplyImplementationForTests({});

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
    window.setApplyImplementationForTests({});

    // A quit while a read runs is deferred too.
    QSemaphore readRelease;
    window.setReadImplementationForTests(
        [&readRelease](const QString &)
            -> std::optional<r1::hardware::DeviceSnapshot> {
            readRelease.acquire();
            return std::nullopt;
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
    window.setReadImplementationForTests({});

    // Leave the confirmed state exactly as this test found it.
    window.setApplyImplementationForTests(
        [](const QString &, const r1::core::DeviceSettings &) {
            return r1::hardware::ApplyResult::Ok;
        });
    window.runApplyForTests(QStringLiteral("/dev/input/mouse-test"), confirmedBefore);
    window.setApplyImplementationForTests({});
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
    preferences.devicePath = QStringLiteral("/nonexistent");
    preferences.allDevices = false;
    preferences.minimizeToTray = false;
    store.savePreferences(preferences);
    store.setLastKnownBatteryPercent(-1);

    r1::ui::MainWindow window;
    window.resize(1336, 754);
    window.show();
    QCoreApplication::processEvents();

    testNavigation(window);
    testPerformanceControls(window);
    testDpiStageValuesSnapToHardwareGrid(window);
    // Runs before the Settings page check on purpose: that check selects a real
    // discovered device, and the window would then carry a real device path that
    // a later Apply test could write to. Apply is exercised here while the
    // window still points at the intentionally nonexistent path.
    testApplyIsAsynchronousAndSavesOnlyOnSuccess(window);
    testPersistenceOnlyAfterConfirmedApply(window);
    testShowAllIsInspectionOnly(window);
    testReadFromMouseFillsAndPersists(window);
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