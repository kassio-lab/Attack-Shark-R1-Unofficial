#pragma once

#include "core/device_settings.h"
#include "core/profile_catalog.h"
#include "core/settings_store.h"
#include "hardware/device_discovery.h"
#include "hardware/mouse_controller.h"
#include "hardware/protocol.h"

#include <QFutureWatcher>
#include <QList>
#include <QMainWindow>
#include <QPixmap>
#include <QSize>
#include <QSystemTrayIcon>
#include <QTimer>

class QCloseEvent;
class QLabel;
class QMenu;
class QScrollArea;
class QStackedWidget;
class CardWidget;
class DpiStageRow;
class NavButton;
class PageWidget;
class ResizeGrip;
class SmartSlider;
class StyledComboBox;
class TitleBar;
class ToggleSwitch;

namespace r1::ui {

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

    void setCurrentPage(int index);
    int currentPage() const;

protected:
    void closeEvent(QCloseEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void showEvent(QShowEvent *event) override;

private slots:
    void onBatteryReady();
    void onApplyFinished();
    void onTrayActivated(QSystemTrayIcon::ActivationReason reason);
    void onShowHideTriggered();
    void onQuitTriggered();

    void onApplyClicked();
    void onDpiRowSelected(int index);
    void onColorModeChanged();
    void onShowAllToggled(bool checked);
    void onRefreshDevicesClicked();
    void onApplyProfileClicked();
    void onSettingsOkClicked();
    void onSettingsCancelClicked();
    void onMaximizeRequested();

private:
    void buildUi();
    PageWidget *createPerformancePage();
    PageWidget *createPowerPage();
    PageWidget *createSettingsPage();
    QWidget *createMouseColumn();
    QWidget *createPageContent(PageWidget *page);
    void registerCard(CardWidget *card, int baseHeight);
    void createResizeGrips();
    void updateResizeGrips();
    void updateResponsiveLayout();
    void updateMouseImages();
    void adjustCardHeights();

    void loadDeviceAndBattery(const QString &devicePath, bool quiet = false);
    void startBatteryRead(const QString &devicePath, bool quiet);
    void loadSettings();
    void saveSettings();
    core::DeviceSettings collectSettings() const;
    void applySettingsToUi(const core::DeviceSettings &settings);
    void startApply(const QString &devicePath, const core::DeviceSettings &settings,
                    const QString &profileName = QString());
    void setApplyControlsEnabled(bool enabled);
    void updateValueLabels();
    void updateActiveColorLabel();
    void applyDpiSelection(int activeStage);
    void setToggleSilently(ToggleSwitch *toggle, bool checked);

    void populateDevices(bool allDevices, const QString &preferredPath = QString());
    QString selectedDevicePath() const;
    void refreshSettingsPageFromStorage();

    void showDpiToast(int dpi);
    void setupSystemTray();
    void setTrayEnabled(bool enabled);

    TitleBar *m_titleBar = nullptr;
    QStackedWidget *m_stack = nullptr;
    NavButton *m_nav[3] = {};
    ResizeGrip *m_grips[8] = {};

    bool m_responsiveInitialized = false;
    bool m_showMouseColumn = true;
    QPixmap m_mouseSource;
    QSize m_mouseBaseSize;
    QList<QWidget *> m_mouseColumns;
    QList<QLabel *> m_mouseImages;
    QList<QPair<CardWidget *, int>> m_cardBases;
    QList<QScrollArea *> m_pageScrolls;

    // Performance page
    StyledComboBox *m_pollingCombo = nullptr;
    SmartSlider *m_keyRespSlider = nullptr;
    QLabel *m_keyRespValue = nullptr;
    ToggleSwitch *m_angleToggle = nullptr;
    ToggleSwitch *m_rippleToggle = nullptr;
    QLabel *m_angleValue = nullptr;
    QLabel *m_rippleValue = nullptr;
    DpiStageRow *m_dpiRows[6] = {};
    int m_activeStage = 2;

    // Power & LED page
    SmartSlider *m_sleepSlider = nullptr;
    QLabel *m_sleepValue = nullptr;
    SmartSlider *m_deepSlider = nullptr;
    QLabel *m_deepValue = nullptr;
    StyledComboBox *m_colorCombo = nullptr;
    QLabel *m_activeColorLabel = nullptr;

    // Settings page
    StyledComboBox *m_deviceCombo = nullptr;
    ToggleSwitch *m_showAllToggle = nullptr;
    StyledComboBox *m_profileCombo = nullptr;
    ToggleSwitch *m_minimizeTrayToggle = nullptr;
    ToggleSwitch *m_startupToggle = nullptr;
    QList<hardware::InputDeviceInfo> m_devices;

    core::SettingsStore m_store;
    QString m_currentDevicePath;
    QFutureWatcher<hardware::protocol::BatteryReading> *m_batteryWatcher = nullptr;
    QFutureWatcher<hardware::ApplyResult> *m_applyWatcher = nullptr;
    QString m_applyDevicePath;
    core::DeviceSettings m_applySettings;
    QString m_applyProfileName;
    QTimer *m_batteryRefreshTimer = nullptr;
    bool m_batteryReadQuiet = false;
    QString m_pendingBatteryPath;
    bool m_pendingBatteryQuiet = false;
    int m_lastKnownBatteryPercent = -1;

    QSystemTrayIcon *m_tray = nullptr;
    QMenu *m_trayMenu = nullptr;
    bool m_minimizeHintShown = false;

    QLabel *m_dpiToast = nullptr;
    QTimer *m_dpiToastTimer = nullptr;
};

} // namespace r1::ui
