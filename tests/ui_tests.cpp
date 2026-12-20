#include "core/device_settings.h"
#include "core/settings_store.h"
#include "core/system_integration.h"
#include "ui/main_window.h"
#include "ui/widgets.h"

#include <QApplication>
#include <QCoreApplication>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QStackedWidget>
#include <QTemporaryDir>
#include <QMouseEvent>
#include <QFile>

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
        CHECK(active && active->text() == QStringLiteral("Active LED Color: Neon"));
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
    testSettingsControls(window, r1::system::autostartEntryPath());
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