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

#include <functional>
#include <optional>

class QCloseEvent;
class QLabel;
class QMenu;
class QPushButton;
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
    // Test seam: replaces the hardware read used by "Read from mouse" with a
    // caller-supplied function returning a status + optional snapshot.
    using ReadImplementation =
        std::function<hardware::ReadResult(const QString &)>;
    using BatteryImplementation =
        std::function<hardware::protocol::BatteryReading(const QString &)>;
    using DiscoveryImplementation =
        std::function<QList<hardware::InputDeviceInfo>(bool)>;
    using PreferredDeviceImplementation = std::function<QString()>;
    using LocationResolverImplementation =
        std::function<std::optional<hardware::UsbLocation>(const QString &)>;
    using ApplyImplementation =
        std::function<hardware::ApplyResult(const QString &, const core::DeviceSettings &)>;

    // All hardware entry points MainWindow can use. Empty functions mean the
    // real libudev/libusb backend. Tests pass synthetic implementations for
    // every field before construction, so no UI path can discover or open a
    // physical device; the default CTest environment also locks the hardware
    // gate in hardware/test_isolation.h.
    struct HardwareBackend {
        ApplyImplementation apply;
        ReadImplementation read;
        BatteryImplementation battery;
        DiscoveryImplementation enumerateDevices;
        PreferredDeviceImplementation preferredDevice;
        LocationResolverImplementation resolveLocation;
        bool syncOnStartup = true;
    };

    explicit MainWindow(QWidget *parent = nullptr);
    explicit MainWindow(const HardwareBackend &backend, QWidget *parent = nullptr);
    ~MainWindow() override;

    void setCurrentPage(int index);
    int currentPage() const;

    // Test seam: replaces the hardware write used by Apply with a caller-supplied
    // function, so the persistence rules (store only after ApplyResult::Ok,
    // never on failure/rollback) can be exercised without a mouse. Passing an
    // empty function restores the real implementation. Never used by the app.
    void setApplyImplementationForTests(ApplyImplementation implementation);

    // Test seam: runs a full Apply cycle (start, run, finish) synchronously and
    // returns the result the UI acted on. Requires the seam above.
    hardware::ApplyResult runApplyForTests(const QString &devicePath,
                                           const core::DeviceSettings &settings,
                                           const QString &profileName = QString());

    // Test seam: replaces the 0xA0 read used by "Read from mouse" so the UI
    // flow (fill editors, persist, async guard) runs without hardware.
    void setReadImplementationForTests(ReadImplementation implementation);
    // Runs one full read cycle synchronously; true when a snapshot was applied.
    bool runReadForTests(const QString &devicePath);
    bool isReadingForTests() const { return m_readWatcher != nullptr; }
    core::DeviceSettings lastSnapshotSettingsForTests() const
    {
        return m_lastSnapshotSettings;
    }
    bool lastSnapshotColorRepresentableForTests() const
    {
        return m_lastSnapshotColorRepresentable;
    }
    int lastSnapshotColorNibbleForTests() const { return m_lastSnapshotColorNibble; }
    hardware::ReadStatus lastReadStatusForTests() const { return m_lastReadStatus; }

    // Test helpers exposing observable state without reaching into widgets.
    core::DeviceSettings appliedSettingsForTests() const { return m_appliedSettings; }
    core::DeviceSettings storedSettingsForTests() const;
    bool isApplyingForTests() const { return m_applyWatcher != nullptr; }
    QString lastApplyDialogTitleForTests() const { return m_lastApplyDialogTitle; }
    QString lastApplyDialogTextForTests() const { return m_lastApplyDialogText; }
    QString lastReadDialogTitleForTests() const { return m_lastReadDialogTitle; }
    QString lastReadDialogTextForTests() const { return m_lastReadDialogText; }
    // A quit requested while an operation was in flight is deferred; in test
    // mode it is only recorded, so this reports that a quit was asked for.
    bool quitRequestedForTests() const { return m_quitRequested; }
    bool isQuitDeferredForTests() const { return m_quitAfterApply; }
    void requestQuitForTests() { onQuitTriggered(); }
    void requestCloseForTests() { close(); }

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
    void onReadFromMouseClicked();
    void onReadFinished();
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

    void loadDeviceAndBattery(const QString &devicePath);
    void startBatteryRead(const QString &devicePath);
    void showBattery(const QString &text, const QString &detail);
    QString connectionKey() const;
    bool refreshConnection();
    void loadSettings();
    // Persists only application preferences (selected device, Show All, tray,
    // autostart). Hardware settings are stored exclusively after a confirmed
    // apply, never from the editors.
    core::DeviceSettings collectSettings() const;
    void applySettingsToUi(const core::DeviceSettings &settings);
    void setEditingEnabled(bool enabled);
    QList<hardware::InputDeviceInfo> discoverDevices(bool allDevices) const;
    QString preferredDevice() const;
    std::optional<hardware::UsbLocation> resolveDeviceLocation(
        const QString &devicePath) const;
    void startApply(const QString &devicePath, const core::DeviceSettings &settings,
                    const QString &profileName = QString());
    void setApplyControlsEnabled(bool enabled);
    void updateValueLabels();
    void updateActiveColorLabel();
    void applyDpiSelection(int activeStage);
    void setToggleSilently(ToggleSwitch *toggle, bool checked);

    void populateDevices(bool allDevices, const QString &preferredPath = QString());
    QString selectedDevicePath() const;
    bool selectedDeviceIsAuthorized() const;
    void updateDeviceAuthorizationState();
    void refreshSettingsPageFromStorage();

    void showDpiToast(int dpi);
    void showApplyDialog(bool warning, const QString &title, const QString &text);
    void showReadDialog(bool warning, const QString &title, const QString &text);
    void setReadControlsEnabled(bool enabled);
    void startRead(const QString &devicePath);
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
    QLabel *m_deviceAuthorizationLabel = nullptr;
    QPushButton *m_readFromMouseButton = nullptr;
    StyledComboBox *m_profileCombo = nullptr;
    ToggleSwitch *m_minimizeTrayToggle = nullptr;
    ToggleSwitch *m_startupToggle = nullptr;
    QList<hardware::InputDeviceInfo> m_devices;

    core::SettingsStore m_store;
    QString m_currentDevicePath;
    // Last settings the mouse confirmed with ApplyResult::Ok. This is the only
    // thing the UI persists and the value Cancel restores, so an edited but
    // unapplied form is never written to disk or treated as device state.
    core::DeviceSettings m_appliedSettings;
    ApplyImplementation m_applyImplementation;
    ReadImplementation m_readImplementation;
    BatteryImplementation m_batteryImplementation;
    DiscoveryImplementation m_enumerateDevicesImplementation;
    PreferredDeviceImplementation m_preferredDeviceImplementation;
    LocationResolverImplementation m_locationResolverImplementation;
    QFutureWatcher<hardware::ReadResult> *m_readWatcher = nullptr;
    QString m_readDevicePath;
    bool m_initialRead = false;
    bool m_requiresSnapshot = false;
    core::DeviceSettings m_lastSnapshotSettings;
    bool m_lastSnapshotColorRepresentable = true;
    int m_lastSnapshotColorNibble = 0;
    hardware::ReadStatus m_lastReadStatus = hardware::ReadStatus::Ok;
    int m_preservedColorModeNibble = -1;
    int m_preservedSleepHalfMinutes = -1;
    QString m_lastReadDialogTitle;
    QString m_lastReadDialogText;
    QFutureWatcher<hardware::protocol::BatteryReading> *m_batteryWatcher = nullptr;
    QFutureWatcher<hardware::ApplyResult> *m_applyWatcher = nullptr;
    QString m_applyDevicePath;
    core::DeviceSettings m_applySettings;
    // Editor state captured when Apply started. At completion it tells whether
    // anything changed while the worker was in flight, so a late
    // applySettingsToUi() cannot silently discard newer edits.
    core::DeviceSettings m_applyStartEditorSettings;
    QString m_applyProfileName;
    bool m_quitAfterApply = false;
    // Set when a quit was requested in a test (the process must not exit); the
    // real path calls QApplication::quit() directly.
    bool m_quitRequested = false;
    // Result and modal dialog of the last finished apply, readable by the test
    // entry point after the watcher has been destroyed.
    hardware::ApplyResult m_lastApplyResult = hardware::ApplyResult::Ok;
    QString m_lastApplyDialogTitle;
    QString m_lastApplyDialogText;
    QString m_pendingBatteryPath;
    QString m_connectionKey;
    QString m_batteryKey;
    QString m_lastSample;
    QString m_batteryTip;
    qint64 m_refreshDue = 0;

    QSystemTrayIcon *m_tray = nullptr;
    QMenu *m_trayMenu = nullptr;
    bool m_minimizeHintShown = false;

    QLabel *m_dpiToast = nullptr;
    QTimer *m_dpiToastTimer = nullptr;
};

} // namespace r1::ui
