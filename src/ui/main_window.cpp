#include "ui/main_window.h"

#include "core/device_settings.h"
#include "core/profile_catalog.h"
#include "core/system_integration.h"
#include "hardware/device_discovery.h"
#include "hardware/mouse_controller.h"
#include "hardware/protocol.h"
#include "ui/widgets.h"

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QCloseEvent>
#include <QDateTime>
#include <QElapsedTimer>
#include <QFont>
#include <QFrame>
#include <QGridLayout>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QPixmap>
#include <QPushButton>
#include <QResizeEvent>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QShortcut>
#include <QSignalBlocker>
#include <QStackedWidget>
#include <QTimer>
#include <QVBoxLayout>
#include <QtConcurrent/QtConcurrent>

namespace r1::ui {

namespace {

class PageScrollArea : public QScrollArea
{
public:
    explicit PageScrollArea(QWidget *parent = nullptr)
        : QScrollArea(parent)
    {
        setFrameShape(QFrame::NoFrame);
        setWidgetResizable(false);
        setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
        setStyleSheet(QStringLiteral("QScrollArea { background: transparent; border: none; }"));
        setAutoFillBackground(false);
        viewport()->setAutoFillBackground(false);
        viewport()->setStyleSheet(QStringLiteral("background: transparent;"));
    }

    void setPageContent(QWidget *content)
    {
        m_content = content;
        setWidget(content);
        syncContentSize();
    }

    void syncContentSize()
    {
        if (!m_content)
            return;
        const int vw = viewport()->width();
        const int vh = viewport()->height();
        if (vw <= 0 || vh <= 0)
            return;
        int requiredHeight = vh;
        if (QLayout *layout = m_content->layout()) {
            layout->activate();
            requiredHeight = qMax(requiredHeight, layout->minimumSize().height());
        }
        if (m_content->width() != vw || m_content->height() != requiredHeight)
            m_content->resize(vw, requiredHeight);
    }

protected:
    void resizeEvent(QResizeEvent *event) override
    {
        QScrollArea::resizeEvent(event);
        syncContentSize();
    }

    void showEvent(QShowEvent *event) override
    {
        QScrollArea::showEvent(event);
        syncContentSize();
    }

private:
    QWidget *m_content = nullptr;
};

constexpr auto kAppTitle = "Attack Shark R1 Unofficial";
constexpr int kPreservedColorItem = 4;

QString preservedLightingModeName(int nibble)
{
    switch (nibble) {
    case 0x01:
        return QStringLiteral("Static");
    case 0x05:
        return QStringLiteral("StaticDpi");
    case 0x06:
        return QStringLiteral("BreathingDpi");
    default:
        return QStringLiteral("firmware mode %1").arg(nibble);
    }
}

QString preservedLightingItemText(int nibble)
{
    return QStringLiteral("Preserved (%1)").arg(preservedLightingModeName(nibble));
}

QString formatHalfMinutes(int halfMinutes)
{
    if (halfMinutes % 2 == 0)
        return QStringLiteral("%1 min").arg(halfMinutes / 2);
    return QStringLiteral("%1.5 min").arg(halfMinutes / 2);
}

bool sameDeviceSettings(const core::DeviceSettings &a,
                        const core::DeviceSettings &b)
{
    return a.pollingRate == b.pollingRate
        && a.keyResponseMs == b.keyResponseMs
        && a.angleSnap == b.angleSnap
        && a.rippleControl == b.rippleControl
        && a.sleepMinutes == b.sleepMinutes
        && a.preservedSleepHalfMinutes == b.preservedSleepHalfMinutes
        && a.deepSleepMinutes == b.deepSleepMinutes
        && a.colorMode == b.colorMode
        && a.preservedColorModeNibble == b.preservedColorModeNibble
        && a.dpiStages == b.dpiStages
        && a.activeStage == b.activeStage;
}

QString const kFieldLabelColor = QStringLiteral("#a4abb1");
QString const kValueColor = QStringLiteral("#e9ebed");

void activateLayoutTree(QLayout *layout)
{
    if (!layout)
        return;
    for (int i = 0; i < layout->count(); ++i) {
        if (QLayoutItem *item = layout->itemAt(i)) {
            if (QLayout *child = item->layout())
                activateLayoutTree(child);
        }
    }
    layout->activate();
}

QWidget *makeTransparentWidget(QWidget *parent = nullptr)
{
    auto *widget = new QWidget(parent);
    widget->setStyleSheet(QStringLiteral("background: transparent;"));
    return widget;
}

QString scrollBarStyle(int width, int minHeight, int radius)
{
    return QStringLiteral(
        "QScrollBar:vertical { background: transparent; width: %1px; margin: 0px; }"
        "QScrollBar::handle:vertical { background: #3a3d40; min-height: %2px; border-radius: %3px; }"
        "QScrollBar::handle:vertical:hover { background: #4a4e52; }"
        "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0px; }"
        "QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical { background: transparent; }")
        .arg(width).arg(minHeight).arg(radius);
}

} // namespace

MainWindow::MainWindow(QWidget *parent)
    : MainWindow(HardwareBackend{}, parent)
{
}

MainWindow::MainWindow(const HardwareBackend &backend, QWidget *parent)
    : QMainWindow(parent),
      m_applyImplementation(backend.apply),
      m_readImplementation(backend.read),
      m_batteryImplementation(backend.battery),
      m_enumerateDevicesImplementation(backend.enumerateDevices),
      m_preferredDeviceImplementation(backend.preferredDevice),
      m_locationResolverImplementation(backend.resolveLocation)
{
    setWindowFlags(Qt::Window | Qt::FramelessWindowHint);
    setAttribute(Qt::WA_TranslucentBackground, true);
    setWindowTitle(QString::fromLatin1(kAppTitle));
    setWindowIcon(QIcon(QStringLiteral(":/images/assets/mouse.png")));
    resize(1336, 754);
    setMinimumSize(640, 440);

    buildUi();
    loadSettings();
    refreshSettingsPageFromStorage();
    m_connectionKey = connectionKey();
    if (backend.syncOnStartup) {
        auto *monitor = new QTimer(this);
        connect(monitor, &QTimer::timeout, this, [this]() {
            if (refreshConnection())
                return;
            // Wall time also advances while the system is suspended.
            if (m_refreshDue && QDateTime::currentMSecsSinceEpoch() >= m_refreshDue) {
                if (m_readWatcher || m_applyWatcher) {
                    showBattery(QStringLiteral("Wireless · Busy"), m_lastSample);
                    return;
                }
                loadDeviceAndBattery(m_currentDevicePath);
            }
        });
        monitor->start(2000);
    }
    if (!m_currentDevicePath.isEmpty()) {
        if (backend.syncOnStartup && selectedDeviceIsAuthorized()
            && selectedDevicePath() == m_currentDevicePath) {
            m_initialRead = true;
            startRead(m_currentDevicePath);
        } else {
            loadDeviceAndBattery(m_currentDevicePath);
        }
    }
    setCurrentPage(0);

    if (m_store.loadPreferences().minimizeToTray)
        setupSystemTray();

    createResizeGrips();
    updateResponsiveLayout();
    updateResizeGrips();
}

MainWindow::~MainWindow() = default;

// ---------------------------------------------------------------------------
// UI construction
// ---------------------------------------------------------------------------

void MainWindow::buildUi()
{
    auto *root = new QWidget(this);
    root->setObjectName(QStringLiteral("root"));
    root->setStyleSheet(QStringLiteral("QWidget#root { background: transparent; }"));
    setCentralWidget(root);

    auto *rootLayout = new QVBoxLayout(root);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(0);

    m_titleBar = new TitleBar(root);
    rootLayout->addWidget(m_titleBar);

    // Keyboard access: Ctrl+Q quits (deferring until any in-flight Apply/read
    // finishes) and Escape closes the window, matching the title bar buttons.
    auto *quitShortcut = new QShortcut(QKeySequence(QStringLiteral("Ctrl+Q")), this);
    quitShortcut->setObjectName(QStringLiteral("quitShortcut"));
    connect(quitShortcut, &QShortcut::activated, this, &MainWindow::onQuitTriggered);
    auto *escapeShortcut = new QShortcut(QKeySequence(Qt::Key_Escape), this);
    escapeShortcut->setObjectName(QStringLiteral("escapeShortcut"));
    connect(escapeShortcut, &QShortcut::activated, this, &QWidget::close);

    auto *body = new QWidget(root);
    body->setObjectName(QStringLiteral("body"));
    body->setAttribute(Qt::WA_TranslucentBackground, true);
    body->setStyleSheet(QStringLiteral("QWidget#body { background: transparent; }"));
    auto *bodyLayout = new QHBoxLayout(body);
    bodyLayout->setContentsMargins(0, 0, 0, 0);
    bodyLayout->setSpacing(0);

    auto *sidebar = new SidebarWidget(body);
    auto *sidebarLayout = new QVBoxLayout(sidebar);
    UiTheme::setResponsiveMargins(sidebarLayout, 15, 16, 18, 20);
    UiTheme::setResponsiveSpacing(sidebarLayout, 8);

    m_nav[0] = new NavButton(NavButton::Pulse, QStringLiteral("Performance"), sidebar);
    m_nav[0]->setObjectName(QStringLiteral("navPerformance"));
    m_nav[1] = new NavButton(NavButton::Bulb, QStringLiteral("Power & LED"), sidebar);
    m_nav[1]->setObjectName(QStringLiteral("navPowerLed"));
    m_nav[2] = new NavButton(NavButton::Gear, QStringLiteral("Settings"), sidebar);
    m_nav[2]->setObjectName(QStringLiteral("navSettings"));
    for (int i = 0; i < 3; ++i) {
        m_nav[i]->setAutoExclusive(false);
        sidebarLayout->addWidget(m_nav[i]);
        connect(m_nav[i], &QAbstractButton::clicked, this, [this, i]() {
            setCurrentPage(i);
        });
    }
    sidebarLayout->addStretch(1);

    m_stack = new QStackedWidget(body);
    m_stack->setStyleSheet(QStringLiteral("QStackedWidget { background: transparent; }"));
    m_stack->setFocusPolicy(Qt::StrongFocus);
    m_stack->addWidget(createPerformancePage());
    m_stack->addWidget(createPowerPage());
    m_stack->addWidget(createSettingsPage());

    bodyLayout->addWidget(sidebar);
    bodyLayout->addWidget(m_stack, 1);
    rootLayout->addWidget(body, 1);

    connect(m_titleBar, &TitleBar::minimizeRequested, this, &QWidget::showMinimized);
    connect(m_titleBar, &TitleBar::maximizeRequested, this, &MainWindow::onMaximizeRequested);
    connect(m_titleBar, &TitleBar::closeRequested, this, &QWidget::close);
}

QWidget *MainWindow::createPageContent(PageWidget *page)
{
    auto *outer = new QVBoxLayout(page);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);

    auto *scroll = new PageScrollArea(page);
    scroll->setObjectName(QStringLiteral("pageScroll"));

    auto *content = new QWidget;
    content->setObjectName(QStringLiteral("pageContent"));
    content->setAutoFillBackground(false);
    content->setAttribute(Qt::WA_TranslucentBackground, true);
    content->setStyleSheet(QStringLiteral("QWidget#pageContent { background: transparent; }"));
    scroll->setPageContent(content);
    m_pageScrolls.append(scroll);
    outer->addWidget(scroll);
    return content;
}

void MainWindow::registerCard(CardWidget *card, int baseHeight)
{
    if (!card)
        return;
    m_cardBases.append(qMakePair(card, baseHeight));
    card->setFixedHeight(UiTheme::px(baseHeight));
}

QWidget *MainWindow::createMouseColumn()
{
    auto *column = makeTransparentWidget();
    UiTheme::setResponsiveWidth(column, 390);
    column->setAttribute(Qt::WA_TranslucentBackground, true);

    auto *layout = new QVBoxLayout(column);
    UiTheme::setResponsiveMargins(layout, 0, 95, 0, 0);
    layout->setSpacing(0);

    auto *mouse = new QLabel(column);
    mouse->setAlignment(Qt::AlignCenter);
    mouse->setStyleSheet(QStringLiteral("background: transparent;"));
    mouse->setAttribute(Qt::WA_TranslucentBackground, true);
    m_mouseColumns.append(column);
    m_mouseImages.append(mouse);

    layout->addWidget(mouse, 0, Qt::AlignHCenter | Qt::AlignTop);
    layout->addStretch(1);
    return column;
}

PageWidget *MainWindow::createPerformancePage()
{
    auto *page = new PageWidget;
    QWidget *content = createPageContent(page);
    auto *pageLayout = new QHBoxLayout(content);
    pageLayout->setContentsMargins(0, 0, 0, 0);
    pageLayout->setSpacing(0);
    pageLayout->addWidget(createMouseColumn());

    auto *right = makeTransparentWidget(content);
    auto *rightLayout = new QVBoxLayout(right);
    UiTheme::setResponsiveMargins(rightLayout, 0, 69, 33, 36);
    rightLayout->setSpacing(0);

    // --- Sensor & Performance card ---
    auto *card1 = new CardWidget(right);
    registerCard(card1, 253);
    auto *c1 = new QVBoxLayout(card1);
    UiTheme::setResponsiveMargins(c1, 25, 24, 26, 15);
    c1->setSpacing(0);

    QLabel *title1 = UiTheme::makeLabel(QStringLiteral("Sensor & Performance"),
                                        19, QFont::DemiBold, QStringLiteral("#f0f2f3"), card1);
    UiTheme::setResponsiveHeight(title1, 26);
    c1->addWidget(title1);
    UiTheme::addGap(c1, 26, false, card1);

    auto makeColumn = [](const QString &labelText, int labelHeight, int gap,
                         QWidget *control, QWidget *parent) -> QWidget * {
        auto *column = makeTransparentWidget(parent);
        auto *layout = new QVBoxLayout(column);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(0);
        QLabel *label = UiTheme::makeLabel(labelText, 16, QFont::Normal,
                                           kFieldLabelColor, column);
        UiTheme::setResponsiveHeight(label, labelHeight);
        layout->addWidget(label);
        UiTheme::addGap(layout, gap, false, column);
        layout->addWidget(control);
        return column;
    };

    auto *row1 = new QHBoxLayout;
    row1->setContentsMargins(0, 0, 0, 0);
    UiTheme::setResponsiveSpacing(row1, 24);

    m_pollingCombo = new StyledComboBox;
    m_pollingCombo->setObjectName(QStringLiteral("pollingRateCombo"));
    m_pollingCombo->addItems({QStringLiteral("125Hz"), QStringLiteral("250Hz"),
                              QStringLiteral("500Hz"), QStringLiteral("1000Hz")});
    m_pollingCombo->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    row1->addWidget(makeColumn(QStringLiteral("Polling Rate"), 22, 13,
                               m_pollingCombo, card1), 1);

    auto *keyControl = makeTransparentWidget();
    UiTheme::setResponsiveHeight(keyControl, 37);
    auto *keyLayout = new QHBoxLayout(keyControl);
    keyLayout->setContentsMargins(0, 0, 0, 0);
    keyLayout->setSpacing(0);
    m_keyRespSlider = new SmartSlider(keyControl);
    m_keyRespSlider->setObjectName(QStringLiteral("keyResponseSlider"));
    m_keyRespSlider->setRange(4, 50);
    m_keyRespSlider->setSingleStep(2);
    m_keyRespValue = UiTheme::makeLabel(QStringLiteral("4 ms"), 16, QFont::Normal,
                                        kValueColor, keyControl);
    m_keyRespValue->setObjectName(QStringLiteral("keyResponseValue"));
    m_keyRespValue->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    keyLayout->addWidget(m_keyRespSlider, 1, Qt::AlignVCenter);
    UiTheme::addGap(keyLayout, 14, true, keyControl);
    keyLayout->addWidget(m_keyRespValue, 0, Qt::AlignVCenter);
    row1->addWidget(makeColumn(QStringLiteral("Key Response Time"), 22, 13,
                               keyControl, card1), 1);
    c1->addLayout(row1);
    UiTheme::addGap(c1, 28, false, card1);

    auto *row2 = new QHBoxLayout;
    row2->setContentsMargins(0, 0, 0, 0);
    UiTheme::setResponsiveSpacing(row2, 24);

    auto makeToggleControl = [](ToggleSwitch *toggle, QLabel *&labelOut,
                                QWidget *parent) -> QWidget * {
        auto *control = makeTransparentWidget(parent);
        UiTheme::setResponsiveHeight(control, 26);
        auto *layout = new QHBoxLayout(control);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(0);
        layout->addWidget(toggle, 0, Qt::AlignVCenter);
        UiTheme::addGap(layout, 12, true, control);
        labelOut = UiTheme::makeLabel(QStringLiteral("Off"), 16, QFont::Normal,
                                      QStringLiteral("#e3e6e8"), control);
        layout->addWidget(labelOut, 0, Qt::AlignVCenter);
        layout->addStretch(1);
        return control;
    };

    m_angleToggle = new ToggleSwitch;
    m_angleToggle->setObjectName(QStringLiteral("angleSnapToggle"));
    row2->addWidget(makeColumn(QStringLiteral("Angle Snap"), 22, 14,
                               makeToggleControl(m_angleToggle, m_angleValue, card1),
                               card1), 1);

    m_rippleToggle = new ToggleSwitch;
    m_rippleToggle->setObjectName(QStringLiteral("rippleControlToggle"));
    row2->addWidget(makeColumn(QStringLiteral("Ripple Control"), 22, 14,
                               makeToggleControl(m_rippleToggle, m_rippleValue, card1),
                               card1), 1);
    c1->addLayout(row2);

    connect(m_angleToggle, &QAbstractButton::toggled, this, [this](bool) { updateValueLabels(); });
    connect(m_rippleToggle, &QAbstractButton::toggled, this, [this](bool) { updateValueLabels(); });
    connect(m_keyRespSlider, &SmartSlider::valueChanged, this, [this](int) { updateValueLabels(); });

    // --- DPI Stages card ---
    auto *card2 = new CardWidget(right);
    registerCard(card2, 253);
    auto *c2 = new QVBoxLayout(card2);
    UiTheme::setResponsiveMargins(c2, 25, 24, 26, 29);
    c2->setSpacing(0);

    QLabel *title2 = UiTheme::makeLabel(QStringLiteral("DPI Stages"),
                                        19, QFont::DemiBold, QStringLiteral("#f0f2f3"), card2);
    UiTheme::setResponsiveHeight(title2, 26);
    c2->addWidget(title2);
    UiTheme::addGap(c2, 22, false, card2);

    auto *grid = new QGridLayout;
    grid->setContentsMargins(0, 0, 0, 0);
    UiTheme::setResponsiveGridSpacing(grid, 24, 19);
    const core::DeviceSettings defaultSettings;
    for (int i = 0; i < 6; ++i) {
        auto *row = new DpiStageRow(i, card2);
        row->setObjectName(QStringLiteral("dpiStageRow%1").arg(i + 1));
        row->setValue(defaultSettings.dpiStages[i]);
        m_dpiRows[i] = row;
        grid->addWidget(row, i / 2, i % 2);
        connect(row, &DpiStageRow::selected, this, &MainWindow::onDpiRowSelected);
    }
    grid->setColumnStretch(0, 1);
    grid->setColumnStretch(1, 1);
    c2->addLayout(grid);

    rightLayout->addWidget(card1);
    UiTheme::addGap(rightLayout, 24, false, right);
    rightLayout->addWidget(card2);
    rightLayout->addStretch(1);

    auto *bottomRow = new QHBoxLayout;
    bottomRow->setContentsMargins(0, 0, 0, 0);
    bottomRow->setSpacing(0);
    bottomRow->addStretch(1);
    auto *readButton = UiTheme::makeSecondaryButton(QStringLiteral("Read from mouse"));
    readButton->setObjectName(QStringLiteral("readFromMouseButton"));
    m_readFromMouseButton = readButton;
    UiTheme::setResponsiveSize(readButton, 170, 39);
    readButton->setToolTip(
        QStringLiteral("Read the settings currently stored in the mouse (Report 0xA0)"));
    connect(readButton, &QPushButton::clicked, this, &MainWindow::onReadFromMouseClicked);
    bottomRow->addWidget(readButton);
    UiTheme::addGap(bottomRow, 12, true, content);
    auto *applyButton = UiTheme::makePrimaryButton(QStringLiteral("Apply"));
    applyButton->setObjectName(QStringLiteral("performanceApplyButton"));
    UiTheme::setResponsiveSize(applyButton, 85, 39);
    connect(applyButton, &QPushButton::clicked, this, &MainWindow::onApplyClicked);
    bottomRow->addWidget(applyButton);
    rightLayout->addLayout(bottomRow);

    pageLayout->addWidget(right, 1);
    return page;
}

PageWidget *MainWindow::createPowerPage()
{
    auto *page = new PageWidget;
    QWidget *content = createPageContent(page);
    auto *pageLayout = new QHBoxLayout(content);
    pageLayout->setContentsMargins(0, 0, 0, 0);
    pageLayout->setSpacing(0);
    pageLayout->addWidget(createMouseColumn());

    auto *right = makeTransparentWidget(content);
    auto *rightLayout = new QVBoxLayout(right);
    UiTheme::setResponsiveMargins(rightLayout, 0, 69, 33, 36);
    rightLayout->setSpacing(0);

    // --- Power Management card ---
    auto *card1 = new CardWidget(right);
    registerCard(card1, 261);
    auto *c1 = new QVBoxLayout(card1);
    UiTheme::setResponsiveMargins(c1, 25, 24, 26, 26);
    c1->setSpacing(0);

    QLabel *title1 = UiTheme::makeLabel(QStringLiteral("Power Management"),
                                        19, QFont::DemiBold, QStringLiteral("#f0f2f3"), card1);
    UiTheme::setResponsiveHeight(title1, 26);
    c1->addWidget(title1);
    UiTheme::addGap(c1, 26, false, card1);

    auto makeTimerBlock = [](const QString &text, SmartSlider *&sliderOut,
                             QLabel *&valueOut, int minValue, int maxValue,
                             QWidget *parent) -> QWidget * {
        auto *block = makeTransparentWidget(parent);
        auto *layout = new QVBoxLayout(block);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(0);

        QLabel *label = UiTheme::makeLabel(text, 16, QFont::Normal, kFieldLabelColor, block);
        UiTheme::setResponsiveHeight(label, 22);
        layout->addWidget(label);
        UiTheme::addGap(layout, 16, false, block);

        auto *control = makeTransparentWidget(block);
        UiTheme::setResponsiveHeight(control, 28);
        auto *controlLayout = new QHBoxLayout(control);
        controlLayout->setContentsMargins(0, 0, 0, 0);
        controlLayout->setSpacing(0);

        sliderOut = new SmartSlider(control);
        sliderOut->setObjectName(text == QStringLiteral("Sleep Time")
                                 ? QStringLiteral("sleepTimeSlider")
                                 : QStringLiteral("deepSleepTimeSlider"));
        sliderOut->setRange(minValue, maxValue);
        sliderOut->setSingleStep(1);
        valueOut = UiTheme::makeLabel(QStringLiteral("1 min"), 16, QFont::Normal,
                                      kValueColor, control);
        valueOut->setObjectName(text == QStringLiteral("Sleep Time")
                                ? QStringLiteral("sleepTimeValue")
                                : QStringLiteral("deepSleepTimeValue"));
        valueOut->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        controlLayout->addWidget(sliderOut, 1, Qt::AlignVCenter);
        UiTheme::addGap(controlLayout, 14, true, control);
        controlLayout->addWidget(valueOut, 0, Qt::AlignVCenter);
        layout->addWidget(control);
        return block;
    };

    c1->addWidget(makeTimerBlock(QStringLiteral("Sleep Time"), m_sleepSlider,
                                 m_sleepValue, 1, 30, card1));
    UiTheme::addGap(c1, 27, false, card1);
    c1->addWidget(makeTimerBlock(QStringLiteral("Deep Sleep Time"), m_deepSlider,
                                 m_deepValue, 1, core::kMaxDeepSleepMinutes, card1));

    connect(m_sleepSlider, &SmartSlider::valueChanged, this, [this](int) {
        // A user edit replaces any preserved odd half-minute value. Programmatic
        // updates in applySettingsToUi() block signals, so they do not clear it.
        m_preservedSleepHalfMinutes = -1;
        updateValueLabels();
    });
    connect(m_deepSlider, &SmartSlider::valueChanged, this, [this](int) { updateValueLabels(); });

    // --- Lighting card ---
    auto *card2 = new CardWidget(right);
    registerCard(card2, 243);
    auto *c2 = new QVBoxLayout(card2);
    UiTheme::setResponsiveMargins(c2, 25, 26, 26, 0);
    c2->setSpacing(0);

    QLabel *title2 = UiTheme::makeLabel(QStringLiteral("Lighting"),
                                        19, QFont::DemiBold, QStringLiteral("#f0f2f3"), card2);
    UiTheme::setResponsiveHeight(title2, 26);
    c2->addWidget(title2);
    UiTheme::addGap(c2, 24, false, card2);

    QLabel *colorLabel = UiTheme::makeLabel(QStringLiteral("Color mode"), 16,
                                            QFont::Normal, kFieldLabelColor, card2);
    UiTheme::setResponsiveHeight(colorLabel, 22);
    c2->addWidget(colorLabel);
    UiTheme::addGap(c2, 10, false, card2);

    m_colorCombo = new StyledComboBox(card2);
    m_colorCombo->setObjectName(QStringLiteral("colorModeCombo"));
    m_colorCombo->addItems({QStringLiteral("Disabled"), QStringLiteral("Breathing"),
                            QStringLiteral("Neon"), QStringLiteral("Color Breathing")});
    UiTheme::setResponsiveHeight(m_colorCombo, 38);
    m_colorCombo->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    c2->addWidget(m_colorCombo);
    UiTheme::addGap(c2, 22, false, card2);

    m_activeColorLabel = UiTheme::makeLabel(QStringLiteral("Stored lighting mode: Disabled"),
                                            16, QFont::Normal,
                                            QStringLiteral("#848b91"), card2);
    m_activeColorLabel->setObjectName(QStringLiteral("activeColorLabel"));
    UiTheme::setResponsiveHeight(m_activeColorLabel, 22);
    c2->addWidget(m_activeColorLabel);
    UiTheme::addGap(c2, 14, false, card2);

    // The 2.4 GHz R1 unit validated for this project has no addressable
    // lighting: the firmware accepts and stores the mode, but the LEDs do not
    // change. Say so instead of implying the setting has a visible effect.
    auto *colorNote = UiTheme::makeLabel(
        QStringLiteral("This R1 receiver has no addressable lighting: the mode is "
                       "stored in firmware but the LEDs do not change. It applies to "
                       "X11-family devices."),
        13, QFont::Normal, QStringLiteral("#8f979e"), card2);
    colorNote->setObjectName(QStringLiteral("lightingNote"));
    colorNote->setWordWrap(true);
    c2->addWidget(colorNote);
    c2->addStretch(1);

    connect(m_colorCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &MainWindow::onColorModeChanged);

    rightLayout->addWidget(card1);
    UiTheme::addGap(rightLayout, 25, false, right);
    rightLayout->addWidget(card2);
    rightLayout->addStretch(1);

    auto *bottomRow = new QHBoxLayout;
    bottomRow->setContentsMargins(0, 0, 0, 0);
    bottomRow->setSpacing(0);
    bottomRow->addStretch(1);
    auto *applyButton = UiTheme::makePrimaryButton(QStringLiteral("Apply"));
    applyButton->setObjectName(QStringLiteral("powerApplyButton"));
    UiTheme::setResponsiveSize(applyButton, 85, 39);
    connect(applyButton, &QPushButton::clicked, this, &MainWindow::onApplyClicked);
    bottomRow->addWidget(applyButton);
    rightLayout->addLayout(bottomRow);

    pageLayout->addWidget(right, 1);
    return page;
}

PageWidget *MainWindow::createSettingsPage()
{
    auto *page = new PageWidget;
    QWidget *content = createPageContent(page);
    auto *pageLayout = new QVBoxLayout(content);
    UiTheme::setResponsiveMargins(pageLayout, 31, 78, 33, 31);
    pageLayout->setSpacing(0);

    // --- Device & Profiles card ---
    auto *card1 = new CardWidget(content);
    registerCard(card1, 268);
    auto *c1 = new QVBoxLayout(card1);
    UiTheme::setResponsiveMargins(c1, 24, 10, 20, 0);
    c1->setSpacing(0);

    QLabel *title1 = UiTheme::makeLabel(QStringLiteral("Device & Profiles"),
                                        19, QFont::DemiBold, QStringLiteral("#f0f2f3"), card1);
    UiTheme::setResponsiveHeight(title1, 26);
    c1->addWidget(title1);
    UiTheme::addGap(c1, 8, false, card1);

    QLabel *deviceLabel = UiTheme::makeLabel(QStringLiteral("Device"), 16,
                                             QFont::Normal, kFieldLabelColor, card1);
    UiTheme::setResponsiveHeight(deviceLabel, 22);
    c1->addWidget(deviceLabel);
    UiTheme::addGap(c1, 4, false, card1);

    auto *deviceRow = makeTransparentWidget(card1);
    UiTheme::setResponsiveHeight(deviceRow, 39);
    auto *deviceRowLayout = new QHBoxLayout(deviceRow);
    deviceRowLayout->setContentsMargins(0, 0, 0, 0);
    deviceRowLayout->setSpacing(0);

    m_deviceCombo = new StyledComboBox(deviceRow);
    m_deviceCombo->setObjectName(QStringLiteral("deviceCombo"));
    m_deviceCombo->setEmptyText(QStringLiteral("No Attack Shark device found"));
    UiTheme::setResponsiveSize(m_deviceCombo, 346, 37);
    m_deviceCombo->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    connect(m_deviceCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this](int) { updateDeviceAuthorizationState(); });
    deviceRowLayout->addWidget(m_deviceCombo, 0, Qt::AlignVCenter);
    UiTheme::addGap(deviceRowLayout, 10, true, deviceRow);

    auto *refreshButton = new IconButton(deviceRow);
    refreshButton->setObjectName(QStringLiteral("refreshDevicesButton"));
    connect(refreshButton, &QAbstractButton::clicked,
            this, &MainWindow::onRefreshDevicesClicked);
    deviceRowLayout->addWidget(refreshButton, 0, Qt::AlignVCenter);
    UiTheme::addGap(deviceRowLayout, 18, true, deviceRow);

    m_showAllToggle = new ToggleSwitch(deviceRow);
    m_showAllToggle->setObjectName(QStringLiteral("showAllToggle"));
    connect(m_showAllToggle, &QAbstractButton::toggled,
            this, &MainWindow::onShowAllToggled);
    deviceRowLayout->addWidget(m_showAllToggle, 0, Qt::AlignVCenter);
    UiTheme::addGap(deviceRowLayout, 12, true, deviceRow);

    QLabel *showAllLabel = UiTheme::makeLabel(QStringLiteral("Show All"), 16,
                                              QFont::Normal, QStringLiteral("#dfe2e5"), deviceRow);
    deviceRowLayout->addWidget(showAllLabel, 0, Qt::AlignVCenter);
    deviceRowLayout->addStretch(1);
    c1->addWidget(deviceRow);
    UiTheme::addGap(c1, 8, false, card1);

    m_deviceAuthorizationLabel = UiTheme::makeLabel(QString(), 13, QFont::Normal,
                                                    QStringLiteral("#9099a0"), card1);
    m_deviceAuthorizationLabel->setObjectName(QStringLiteral("deviceAuthorizationLabel"));
    m_deviceAuthorizationLabel->setWordWrap(true);
    m_deviceAuthorizationLabel->setVisible(false);
    c1->addWidget(m_deviceAuthorizationLabel);
    UiTheme::addGap(c1, 18, false, card1);

    QLabel *profilesLabel = UiTheme::makeLabel(QStringLiteral("Profiles"), 16,
                                               QFont::Normal, kFieldLabelColor, card1);
    UiTheme::setResponsiveHeight(profilesLabel, 22);
    c1->addWidget(profilesLabel);
    UiTheme::addGap(c1, 5, false, card1);

    auto *profileRow = makeTransparentWidget(card1);
    UiTheme::setResponsiveHeight(profileRow, 39);
    auto *profileRowLayout = new QHBoxLayout(profileRow);
    profileRowLayout->setContentsMargins(0, 0, 0, 0);
    profileRowLayout->setSpacing(0);

    m_profileCombo = new StyledComboBox(profileRow);
    m_profileCombo->setObjectName(QStringLiteral("profileCombo"));
    for (const core::BuiltInProfile &profile : core::builtInProfiles())
        m_profileCombo->addItem(profile.name);
    UiTheme::setResponsiveSize(m_profileCombo, 346, 37);
    m_profileCombo->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    profileRowLayout->addWidget(m_profileCombo, 0, Qt::AlignVCenter);
    UiTheme::addGap(profileRowLayout, 10, true, profileRow);

    auto *applyButton = UiTheme::makeSecondaryButton(QStringLiteral("Apply"), profileRow);
    applyButton->setObjectName(QStringLiteral("profileApplyButton"));
    UiTheme::setResponsiveSize(applyButton, 85, 34);
    connect(applyButton, &QPushButton::clicked, this, &MainWindow::onApplyProfileClicked);
    profileRowLayout->addWidget(applyButton, 0, Qt::AlignVCenter);
    profileRowLayout->addStretch(1);
    c1->addWidget(profileRow);
    c1->addStretch(1);

    // --- System card ---
    auto *card2 = new CardWidget(content);
    registerCard(card2, 133);
    auto *c2 = new QVBoxLayout(card2);
    UiTheme::setResponsiveMargins(c2, 24, 12, 20, 21);
    c2->setSpacing(0);

    QLabel *title2 = UiTheme::makeLabel(QStringLiteral("System"),
                                        19, QFont::DemiBold, QStringLiteral("#f0f2f3"), card2);
    UiTheme::setResponsiveHeight(title2, 26);
    c2->addWidget(title2);
    UiTheme::addGap(c2, 4, false, card2);

    auto makeSystemRow = [](const QString &text, ToggleSwitch *&toggleOut,
                            QWidget *parent) -> QWidget * {
        auto *row = makeTransparentWidget(parent);
        UiTheme::setResponsiveHeight(row, 28);
        auto *layout = new QHBoxLayout(row);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(0);
        QLabel *label = UiTheme::makeLabel(text, 16, QFont::Normal,
                                           QStringLiteral("#dfe2e5"), row);
        layout->addWidget(label, 0, Qt::AlignVCenter);
        layout->addStretch(1);
        toggleOut = new ToggleSwitch(row);
        layout->addWidget(toggleOut, 0, Qt::AlignVCenter);
        return row;
    };

    c2->addWidget(makeSystemRow(QStringLiteral("Minimize to System tray"),
                                m_minimizeTrayToggle, card2));
    m_minimizeTrayToggle->setObjectName(QStringLiteral("minimizeTrayToggle"));
    UiTheme::addGap(c2, 14, false, card2);
    c2->addWidget(makeSystemRow(QStringLiteral("Run at startup"),
                                m_startupToggle, card2));
    m_startupToggle->setObjectName(QStringLiteral("startupToggle"));

    pageLayout->addWidget(card1);
    UiTheme::addGap(pageLayout, 28, false, content);
    pageLayout->addWidget(card2);
    pageLayout->addStretch(1);

    auto *bottomRow = new QHBoxLayout;
    bottomRow->setContentsMargins(0, 0, 0, 0);
    bottomRow->setSpacing(0);
    bottomRow->addStretch(1);

    auto *cancelButton = UiTheme::makeDialogButton(QStringLiteral("Cancel"), content);
    cancelButton->setObjectName(QStringLiteral("settingsCancelButton"));
    UiTheme::setResponsiveSize(cancelButton, 79, 44);
    connect(cancelButton, &QPushButton::clicked, this, &MainWindow::onSettingsCancelClicked);
    bottomRow->addWidget(cancelButton);
    UiTheme::addGap(bottomRow, 24, true, content);

    auto *okButton = new QPushButton(QStringLiteral("OK"), content);
    okButton->setObjectName(QStringLiteral("settingsOkButton"));
    UiTheme::styleWhiteDialogButton(okButton);
    UiTheme::setResponsiveSize(okButton, 60, 44);
    connect(okButton, &QPushButton::clicked, this, &MainWindow::onSettingsOkClicked);
    bottomRow->addWidget(okButton);

    pageLayout->addLayout(bottomRow);
    return page;
}

void MainWindow::createResizeGrips()
{
    m_grips[0] = new ResizeGrip(Qt::TopEdge, Qt::SizeVerCursor, this);
    m_grips[1] = new ResizeGrip(Qt::BottomEdge, Qt::SizeVerCursor, this);
    m_grips[2] = new ResizeGrip(Qt::LeftEdge, Qt::SizeHorCursor, this);
    m_grips[3] = new ResizeGrip(Qt::RightEdge, Qt::SizeHorCursor, this);
    m_grips[4] = new ResizeGrip(Qt::TopEdge | Qt::LeftEdge, Qt::SizeFDiagCursor, this);
    m_grips[5] = new ResizeGrip(Qt::TopEdge | Qt::RightEdge, Qt::SizeBDiagCursor, this);
    m_grips[6] = new ResizeGrip(Qt::BottomEdge | Qt::LeftEdge, Qt::SizeBDiagCursor, this);
    m_grips[7] = new ResizeGrip(Qt::BottomEdge | Qt::RightEdge, Qt::SizeFDiagCursor, this);
    for (auto *grip : m_grips) {
        grip->setAttribute(Qt::WA_TranslucentBackground, true);
    }
}

void MainWindow::updateResizeGrips()
{
    const int w = width();
    const int h = height();
    const qreal s = UiTheme::scale();
    const int t = qMax(4, qRound(5.0 * s));
    const int c = qMax(8, qRound(10.0 * s));
    const bool fullScreen = isMaximized() || isFullScreen();

    for (auto *grip : m_grips) {
        if (!grip)
            continue;
        if (fullScreen)
            grip->hide();
        else
            grip->show();
    }
    if (fullScreen)
        return;

    m_grips[0]->setGeometry(c, 0, w - 2 * c, t);
    m_grips[1]->setGeometry(c, h - t, w - 2 * c, t);
    m_grips[2]->setGeometry(0, c, t, h - 2 * c);
    m_grips[3]->setGeometry(w - t, c, t, h - 2 * c);
    m_grips[4]->setGeometry(0, 0, c, c);
    m_grips[5]->setGeometry(w - c, 0, c, c);
    m_grips[6]->setGeometry(0, h - c, c, c);
    m_grips[7]->setGeometry(w - c, h - c, c, c);
    for (auto *grip : m_grips)
        grip->raise();
}

void MainWindow::updateMouseImages()
{
    if (m_mouseImages.isEmpty())
        return;
    if (m_mouseSource.isNull()) {
        m_mouseSource = QPixmap(QStringLiteral(":/images/assets/mouse-2.png"));
        if (m_mouseSource.isNull())
            return;
        m_mouseBaseSize = m_mouseSource.size().scaled(QSize(242, 486), Qt::KeepAspectRatio);
    }

    const qreal s = UiTheme::scale();
    const QSize target(qMax(1, qRound(m_mouseBaseSize.width() * s)),
                       qMax(1, qRound(m_mouseBaseSize.height() * s)));
    const QPixmap scaled = m_mouseSource.scaled(target, Qt::KeepAspectRatio,
                                                 Qt::SmoothTransformation);
    for (QLabel *label : m_mouseImages) {
        if (!label)
            continue;
        label->setPixmap(scaled);
        label->setFixedSize(scaled.size());
    }
}

void MainWindow::updateResponsiveLayout()
{
    if (!m_stack)
        return;
    const qreal rawScale = qMin(width() / UiTheme::kReferenceWidth,
                                height() / UiTheme::kReferenceHeight);
    const qreal nextScale = qBound(0.68, rawScale, 3.0);
    const bool scaleChanged = qAbs(nextScale - UiTheme::scale()) > 0.0005;
    const bool metricsChanged = !m_responsiveInitialized || scaleChanged;
    const bool showMouse = width() >= 880;
    const bool mouseChanged = showMouse != m_showMouseColumn;

    if (!metricsChanged && !mouseChanged)
        return;

    if (metricsChanged) {
        UiTheme::setScale(nextScale);
        if (qApp)
            qApp->setFont(UiTheme::makeFont(14, QFont::Normal));

        UiTheme::refreshResponsive(this);
        updateMouseImages();

        const QString scrollStyle = scrollBarStyle(qMax(5, UiTheme::px(8)),
                                                   qMax(16, UiTheme::px(28)),
                                                   qMax(2, UiTheme::px(4)));
        for (QScrollArea *scroll : m_pageScrolls)
            scroll->verticalScrollBar()->setStyleSheet(scrollStyle);
    }

    if (mouseChanged) {
        m_showMouseColumn = showMouse;
        for (QWidget *column : m_mouseColumns) {
            if (column)
                column->setVisible(showMouse);
        }
    }

    adjustCardHeights();
    m_responsiveInitialized = true;

    // Some nested layouts recompute their size hints on the next layout pass.
    // Run one final adjustment after that pass so card contents can never clip.
    QTimer::singleShot(0, this, &MainWindow::adjustCardHeights);
}

void MainWindow::adjustCardHeights()
{
    if (!m_responsiveInitialized)
        return;
    const qreal s = UiTheme::scale();
    for (const auto &entry : m_cardBases) {
        CardWidget *card = entry.first;
        if (!card || !card->layout())
            continue;
        activateLayoutTree(card->layout());
        const int needed = card->layout()->sizeHint().height();
        // At the reference size keep the exact card geometry. At other scales
        // leave a tiny margin for rounded nested metrics so content never clips.
        const int height = qAbs(s - 1.0) < 0.0005
            ? entry.second
            : qMax(UiTheme::px(entry.second) + 2, needed + 6);
        if (card->height() != height)
            card->setFixedHeight(height);
    }

    for (QScrollArea *scroll : m_pageScrolls)
        static_cast<PageScrollArea *>(scroll)->syncContentSize();
}

// ---------------------------------------------------------------------------
// Window / navigation helpers
// ---------------------------------------------------------------------------

void MainWindow::setCurrentPage(int index)
{
    if (!m_stack || index < 0 || index >= 3)
        return;
    m_stack->setCurrentIndex(index);
    for (int i = 0; i < 3; ++i) {
        if (m_nav[i])
            m_nav[i]->setChecked(i == index);
    }
}

int MainWindow::currentPage() const
{
    return m_stack ? m_stack->currentIndex() : 0;
}

void MainWindow::onMaximizeRequested()
{
    if (isMaximized())
        showNormal();
    else
        showMaximized();
    if (m_titleBar)
        m_titleBar->setMaximized(isMaximized());
    updateResizeGrips();
}

void MainWindow::resizeEvent(QResizeEvent *event)
{
    QMainWindow::resizeEvent(event);
    if (m_titleBar)
        m_titleBar->setMaximized(isMaximized());
    updateResponsiveLayout();
    updateResizeGrips();
}

void MainWindow::showEvent(QShowEvent *event)
{
    QMainWindow::showEvent(event);
    if (m_stack)
        m_stack->setFocus(Qt::OtherFocusReason);
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    // Only Settings → OK commits staged device and desktop preferences.

    if (m_tray && m_tray->isVisible()) {
        hide();
        event->ignore();
        if (!m_minimizeHintShown) {
            m_minimizeHintShown = true;
            m_tray->showMessage(
                QString::fromLatin1(kAppTitle),
                QStringLiteral("Minimized to the system tray. Click the icon to restore."),
                QSystemTrayIcon::Information, 3000);
        }
        return;
    }

    // A write or read is talking to the device. Destroying the window (and the
    // watcher that owns the UI side of the operation) while the worker still
    // runs would leave the mouse half-configured and the result unhandled, so
    // finish the operation first and quit right after.
    if (m_applyWatcher || m_readWatcher) {
        event->ignore();
        m_quitAfterApply = true;
        if (m_titleBar)
            m_titleBar->setStatusText(
                QStringLiteral("Finishing the current operation before quitting\u2026"));
        return;
    }

    QMainWindow::closeEvent(event);
}

// ---------------------------------------------------------------------------
// Settings / controls
// ---------------------------------------------------------------------------

void MainWindow::setToggleSilently(ToggleSwitch *toggle, bool checked)
{
    if (!toggle)
        return;
    toggle->setCheckedImmediately(checked);
}

void MainWindow::loadSettings()
{
    // The file may be stale. A startup read replaces this fallback in memory.
    m_appliedSettings = m_store.loadDeviceSettings();
    applySettingsToUi(m_appliedSettings);

    QString devPath = m_store.loadPreferences().devicePath;
    // Only a supported Attack Shark node may become the active device. If the
    // saved path is an existing device that is not an Attack Shark mouse (for
    // example picked through "Show All"), it is dropped and the preferred
    // Attack Shark mouse is used instead. A path that no longer resolves is
    // kept as-is: Apply reports the resolution failure instead of silently
    // switching to some other device.
    if (!devPath.isEmpty()) {
        const std::optional<hardware::UsbLocation> location =
            resolveDeviceLocation(devPath);
        if (location && !hardware::isAuthorizedDevice(*location))
            devPath.clear();
    }
    if (devPath.isEmpty())
        devPath = preferredDevice();
    m_currentDevicePath = devPath;
}

core::DeviceSettings MainWindow::storedSettingsForTests() const
{
    return m_store.loadDeviceSettings();
}

void MainWindow::setApplyImplementationForTests(ApplyImplementation implementation)
{
    m_applyImplementation = std::move(implementation);
}

QList<hardware::InputDeviceInfo> MainWindow::discoverDevices(bool allDevices) const
{
    if (m_enumerateDevicesImplementation)
        return m_enumerateDevicesImplementation(allDevices);
    return hardware::enumerateInputDevices(allDevices);
}

QString MainWindow::preferredDevice() const
{
    if (m_preferredDeviceImplementation)
        return m_preferredDeviceImplementation();
    return hardware::findPreferredAttackSharkDevice();
}

std::optional<hardware::UsbLocation> MainWindow::resolveDeviceLocation(
    const QString &devicePath) const
{
    if (m_locationResolverImplementation)
        return m_locationResolverImplementation(devicePath);
    return hardware::resolveUsbLocation(devicePath);
}

core::DeviceSettings MainWindow::collectSettings() const
{
    core::DeviceSettings settings;
    const int colorIndex = m_colorCombo->currentIndex();
    if (colorIndex == kPreservedColorItem && m_preservedColorModeNibble >= 0) {
        settings.colorMode = 0;
        settings.preservedColorModeNibble = m_preservedColorModeNibble;
    } else if (colorIndex == kPreservedColorItem) {
        // Defensive: the preserved entry is only present while a raw nibble is
        // known. Never turn a stale row into "Color Breathing".
        settings.colorMode = 0;
        settings.preservedColorModeNibble = -1;
    } else {
        settings.colorMode = qBound(0, colorIndex, core::kMaxColorMode);
        settings.preservedColorModeNibble = -1;
    }
    settings.pollingRate = m_pollingCombo->currentIndex();
    settings.angleSnap = m_angleToggle->isChecked();
    settings.rippleControl = m_rippleToggle->isChecked();
    settings.keyResponseMs = m_keyRespSlider->value();
    settings.sleepMinutes = m_sleepSlider->value();
    settings.preservedSleepHalfMinutes = m_preservedSleepHalfMinutes;
    settings.deepSleepMinutes = m_deepSlider->value();
    for (int i = 0; i < core::DeviceSettings::kDpiStageCount; ++i)
        settings.dpiStages[i] = m_dpiRows[i]->value();
    settings.activeStage = m_activeStage;
    return core::sanitized(settings);
}

void MainWindow::applySettingsToUi(const core::DeviceSettings &settings)
{
    {
        const QSignalBlocker blocker(m_colorCombo);
        if (settings.preservedColorModeNibble >= 0) {
            const QString text = preservedLightingItemText(settings.preservedColorModeNibble);
            if (m_colorCombo->count() > kPreservedColorItem)
                m_colorCombo->setItemText(kPreservedColorItem, text);
            else
                m_colorCombo->addItem(text);
            m_preservedColorModeNibble = settings.preservedColorModeNibble;
            m_colorCombo->setCurrentIndex(kPreservedColorItem);
        } else {
            if (m_colorCombo->count() > kPreservedColorItem)
                m_colorCombo->removeItem(kPreservedColorItem);
            m_preservedColorModeNibble = -1;
            m_colorCombo->setCurrentIndex(
                qBound(0, settings.colorMode, core::kMaxColorMode));
        }
    }
    m_pollingCombo->setCurrentIndex(settings.pollingRate);
    setToggleSilently(m_angleToggle, settings.angleSnap);
    setToggleSilently(m_rippleToggle, settings.rippleControl);
    {
        const QSignalBlocker blocker(m_sleepSlider);
        m_preservedSleepHalfMinutes = settings.preservedSleepHalfMinutes;
        m_sleepSlider->setValue(settings.sleepMinutes);
    }
    m_deepSlider->setValue(settings.deepSleepMinutes);
    m_keyRespSlider->setValue(settings.keyResponseMs);
    for (int i = 0; i < core::DeviceSettings::kDpiStageCount; ++i)
        m_dpiRows[i]->setValue(settings.dpiStages[i]);
    applyDpiSelection(settings.activeStage);
    updateValueLabels();
}

void MainWindow::setEditingEnabled(bool enabled)
{
    const QList<QWidget *> editors = {
        m_colorCombo,
        m_pollingCombo,
        m_keyRespSlider,
        m_angleToggle,
        m_rippleToggle,
        m_sleepSlider,
        m_deepSlider,
        m_deviceCombo,
        m_showAllToggle,
        m_profileCombo,
        m_startupToggle,
        m_minimizeTrayToggle,
    };
    for (QWidget *editor : editors) {
        if (editor)
            editor->setEnabled(enabled);
    }
    for (DpiStageRow *row : m_dpiRows) {
        if (row)
            row->setEnabled(enabled);
    }
    const char *names[] = {
        "profileApplyButton",
        "refreshDevicesButton",
        "settingsOkButton",
        "settingsCancelButton",
    };
    for (const char *name : names) {
        // Refresh is an IconButton (QAbstractButton), the others are
        // QPushButton, so look them up through their common base.
        if (auto *button = findChild<QAbstractButton *>(QString::fromLatin1(name)))
            button->setEnabled(enabled);
    }
}

void MainWindow::updateValueLabels()
{
    if (!m_keyRespValue)
        return;
    m_keyRespValue->setText(QString::number(m_keyRespSlider->value()) + QStringLiteral(" ms"));
    m_angleValue->setText(m_angleToggle->isChecked() ? QStringLiteral("On") : QStringLiteral("Off"));
    m_rippleValue->setText(m_rippleToggle->isChecked() ? QStringLiteral("On") : QStringLiteral("Off"));
    if (m_preservedSleepHalfMinutes > 0) {
        m_sleepValue->setText(formatHalfMinutes(m_preservedSleepHalfMinutes)
                              + QStringLiteral(" (preserved)"));
    } else {
        m_sleepValue->setText(QString::number(m_sleepSlider->value())
                              + QStringLiteral(" min"));
    }
    m_deepValue->setText(QString::number(m_deepSlider->value()) + QStringLiteral(" min"));
    updateActiveColorLabel();
}

void MainWindow::updateActiveColorLabel()
{
    if (!m_activeColorLabel || !m_colorCombo)
        return;
    m_activeColorLabel->setText(QStringLiteral("Stored lighting mode: ")
                                + m_colorCombo->currentText());
}

void MainWindow::onColorModeChanged()
{
    updateActiveColorLabel();
}

void MainWindow::applyDpiSelection(int activeStage)
{
    m_activeStage = qBound(1, activeStage, 6);
    for (int i = 0; i < 6; ++i) {
        if (m_dpiRows[i])
            m_dpiRows[i]->setSelected((i + 1) == m_activeStage);
    }
}

void MainWindow::onDpiRowSelected(int index)
{
    if (index < 0 || index >= 6)
        return;
    // Clicking a stage only selects it, exactly like the other staged editors
    // on this page. Nothing has been sent to the mouse yet, so no DPI value is
    // presented as active; the confirmed DPI is shown after a successful Apply.
    applyDpiSelection(index + 1);
    if (m_titleBar)
        m_titleBar->setStatusText(
            QStringLiteral("Stage %1 selected — press Apply to write it to the mouse")
                .arg(index + 1));
}

void MainWindow::onApplyClicked()
{
    if (m_applyWatcher || m_readWatcher)
        return;
    if (m_currentDevicePath.isEmpty()) {
        QMessageBox::warning(this, QStringLiteral("Error"),
                             QStringLiteral("No device selected. Open Settings to choose a device."));
        return;
    }

    // Never send a write to a device the user picked through "Show All" that is
    // not a supported Attack Shark mouse. A path that does not resolve at all
    // is left to applySettings(), which reports the usual resolution failure.
    // The injected test implementation replaces the hardware write entirely.
    if (!m_applyImplementation) {
        const std::optional<hardware::UsbLocation> location =
            resolveDeviceLocation(m_currentDevicePath);
        if (location && !hardware::isAuthorizedDevice(*location)) {
            QMessageBox::warning(
                this, QStringLiteral("Unsupported device"),
                QStringLiteral("\"%1\" is not a supported Attack Shark mouse "
                               "(expected 1d57:fa60, 1d57:fa61 or 1d57:fa55). "
                               "Nothing was sent.")
                    .arg(m_currentDevicePath));
            return;
        }
    }

    startApply(m_currentDevicePath, collectSettings());
}

void MainWindow::setApplyControlsEnabled(bool enabled)
{
    const char *names[] = {
        "performanceApplyButton",
        "powerApplyButton",
        "profileApplyButton",
    };
    for (const char *name : names) {
        if (auto *button = findChild<QPushButton *>(QString::fromLatin1(name)))
            button->setEnabled(enabled);
    }
}

void MainWindow::startApply(const QString &devicePath,
                            const core::DeviceSettings &settings,
                            const QString &profileName)
{
    if (m_applyWatcher || m_readWatcher)
        return;
    if (!m_applyImplementation && refreshConnection())
        return;

    m_applyDevicePath = devicePath;
    m_applySettings = settings;
    m_applyStartEditorSettings = collectSettings();
    m_applyProfileName = profileName;
    // A write owns the whole editor while the worker runs: changing another
    // setting or switching devices mid-Apply would otherwise be overwritten or
    // interleave with the in-flight verification session.
    setEditingEnabled(false);
    setApplyControlsEnabled(false);
    setReadControlsEnabled(false);
    // Any earlier "press Apply" hint is obsolete once a write is in flight.
    if (m_titleBar)
        m_titleBar->setStatusText(QString());
    QGuiApplication::setOverrideCursor(Qt::WaitCursor);

    const ApplyImplementation implementation = m_applyImplementation;
    if (implementation) {
        // Tests: run the injected implementation on the same background path the
        // real write uses, so the UI code under test is not special-cased.
        m_applyWatcher = new QFutureWatcher<hardware::ApplyResult>(this);
        connect(m_applyWatcher, &QFutureWatcher<hardware::ApplyResult>::finished,
                this, &MainWindow::onApplyFinished);
        m_applyWatcher->setFuture(QtConcurrent::run([implementation, devicePath, settings]() {
            return implementation(devicePath, settings);
        }));
        return;
    }

    // The firmware only commits a wireless Report once its ACK is read back
    // (and closing the interface before the final ACK loses that report), so
    // the write session can take seconds. Run it off the window thread and
    // keep the UI responsive, matching the background battery reads.
    m_applyWatcher = new QFutureWatcher<hardware::ApplyResult>(this);
    connect(m_applyWatcher, &QFutureWatcher<hardware::ApplyResult>::finished,
            this, &MainWindow::onApplyFinished);
    const auto expected = m_appliedSettings;
    m_applyWatcher->setFuture(QtConcurrent::run([devicePath, settings, expected]() {
        return hardware::applySettings(devicePath, settings,
                                       hardware::kHeadlessApplyWaitMs, &expected);
    }));
}

hardware::ApplyResult MainWindow::runApplyForTests(const QString &devicePath,
                                                   const core::DeviceSettings &settings,
                                                   const QString &profileName)
{
    startApply(devicePath, settings, profileName);
    if (!m_applyWatcher)
        return hardware::ApplyResult::DeviceBusy;

    // Drive the event loop until the watcher's finished handler ran, exactly as
    // a user's click would.
    QElapsedTimer timer;
    timer.start();
    while (m_applyWatcher && timer.elapsed() < 15000)
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);

    return m_lastApplyResult;
}

// ---------------------------------------------------------------------------
// Read from mouse (Report 0xA0)
// ---------------------------------------------------------------------------

void MainWindow::onReadFromMouseClicked()
{
    if (m_readWatcher || m_applyWatcher)
        return;
    if (m_currentDevicePath.isEmpty()) {
        QMessageBox::warning(this, QStringLiteral("Error"),
                             QStringLiteral("No device selected. Open Settings to choose a device."));
        return;
    }

    const std::optional<hardware::UsbLocation> location =
        resolveDeviceLocation(m_currentDevicePath);
    if (!m_readImplementation && (!location || !hardware::isAuthorizedDevice(*location))) {
        QMessageBox::warning(
            this, QStringLiteral("Unsupported device"),
            QStringLiteral("\"%1\" is not a supported Attack Shark mouse; its settings "
                           "cannot be read.")
                .arg(m_currentDevicePath));
        return;
    }

    startRead(m_currentDevicePath);
}

void MainWindow::startRead(const QString &devicePath)
{
    if (m_readWatcher || m_applyWatcher)
        return;

    m_readDevicePath = devicePath;
    // The read result replaces the whole editor and is persisted, so edits and
    // device switches are blocked while it is in flight.
    setEditingEnabled(false);
    setReadControlsEnabled(false);
    if (m_titleBar)
        m_titleBar->setStatusText(QStringLiteral("Reading settings from the mouse\u2026"));

    const ReadImplementation implementation = m_readImplementation;
    m_readWatcher = new QFutureWatcher<hardware::ReadResult>(this);
    connect(m_readWatcher, &QFutureWatcher<hardware::ReadResult>::finished,
            this, &MainWindow::onReadFinished);
    if (implementation) {
        m_readWatcher->setFuture(QtConcurrent::run([implementation, devicePath]() {
            return implementation(devicePath);
        }));
    } else {
        m_readWatcher->setFuture(QtConcurrent::run([devicePath]() {
            return hardware::readSettings(devicePath);
        }));
    }
}

void MainWindow::onReadFinished()
{
    if (!m_readWatcher)
        return;

    const hardware::ReadResult result = m_readWatcher->result();
    const QString readPath = m_readDevicePath;
    const bool initial = m_initialRead;
    m_initialRead = false;
    m_lastReadStatus = result.status;
    m_readWatcher->deleteLater();
    m_readWatcher = nullptr;
    setEditingEnabled(true);
    setReadControlsEnabled(true);
    m_readDevicePath.clear();
    if (!m_quitAfterApply && refreshConnection())
        return;
    if (initial && !m_quitAfterApply)
        loadDeviceAndBattery(readPath);

    if (!result.ok()) {
        if (m_titleBar)
            m_titleBar->setStatusText(QString());
        if (initial) {
            m_requiresSnapshot = true;
            updateDeviceAuthorizationState();
            m_titleBar->setStatusText(
                QStringLiteral("Settings unverified — wake the mouse and use Read from mouse"));
        } else if (result.status == hardware::ReadStatus::Busy) {
            showReadDialog(true, QStringLiteral("Device busy"),
                           QStringLiteral("Another application is using the Attack Shark "
                                          "mouse. Wait for it to finish and try again; "
                                          "nothing was changed."));
        } else if (result.status == hardware::ReadStatus::UnsupportedDevice) {
            showReadDialog(true, QStringLiteral("Unsupported device"),
                           QStringLiteral("\"%1\" is not a supported Attack Shark mouse; "
                                          "its settings cannot be read. Nothing was changed.")
                               .arg(readPath));
        } else {
            showReadDialog(true, QStringLiteral("Read failed"),
                           QStringLiteral("Could not read the settings from the mouse. Wake it "
                                          "and try again; nothing was changed."));
        }
        if (m_quitAfterApply) {
            m_quitAfterApply = false;
            onQuitTriggered();
        }
        return;
    }

    m_requiresSnapshot = false;
    updateDeviceAuthorizationState();
    hardware::DeviceSnapshot snapshot = *result.snapshot;
    if (!snapshot.colorModeRepresentable && snapshot.settings.preservedColorModeNibble < 0
        && snapshot.storedColorModeNibble >= 0) {
        snapshot.settings.preservedColorModeNibble = snapshot.storedColorModeNibble;
    }
    if (snapshot.colorModeRepresentable)
        snapshot.settings.preservedColorModeNibble = -1;

    // Automatic reads refresh the editor only. Explicit reads also save the
    // snapshot, including lighting/sleep values without an exact UI entry.
    m_lastSnapshotSettings = snapshot.settings;
    m_lastSnapshotColorRepresentable = snapshot.colorModeRepresentable;
    m_lastSnapshotColorNibble = snapshot.storedColorModeNibble;
    m_appliedSettings = snapshot.settings;
    if (!initial)
        m_store.saveDeviceSettings(m_appliedSettings);
    applySettingsToUi(m_appliedSettings);
    if (m_titleBar)
        m_titleBar->setStatusText(QString());

    QString detail = QStringLiteral("Settings read from %1.").arg(readPath);
    if (!snapshot.colorModeRepresentable) {
        detail += QStringLiteral(" The stored lighting mode (firmware value %1: %2) has no "
                                 "entry in this UI, so it is preserved unchanged and will "
                                 "only be replaced when you choose another mode.")
                      .arg(snapshot.storedColorModeNibble)
                      .arg(preservedLightingModeName(snapshot.storedColorModeNibble));
    }
    if (!initial)
        showReadDialog(false, QStringLiteral("Read from mouse"), detail);

    if (m_quitAfterApply) {
        m_quitAfterApply = false;
        onQuitTriggered();
    }
}

void MainWindow::showReadDialog(bool warning, const QString &title, const QString &text)
{
    m_lastReadDialogTitle = title;
    m_lastReadDialogText = text;
    if (m_readImplementation)
        return;
    if (warning)
        QMessageBox::warning(this, title, text);
    else
        QMessageBox::information(this, title, text);
}

void MainWindow::setReadControlsEnabled(bool enabled)
{
    if (m_readFromMouseButton)
        m_readFromMouseButton->setEnabled(enabled);
    // Apply and the read path share the USB interface, so they exclude each other.
    if (enabled)
        updateDeviceAuthorizationState();
    else
        setApplyControlsEnabled(false);
}

bool MainWindow::runReadForTests(const QString &devicePath)
{
    startRead(devicePath);
    if (!m_readWatcher)
        return false;

    QElapsedTimer timer;
    timer.start();
    while (m_readWatcher && timer.elapsed() < 15000)
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);

    return m_lastReadDialogTitle == QStringLiteral("Read from mouse");
}

void MainWindow::setReadImplementationForTests(ReadImplementation implementation)
{
    m_readImplementation = std::move(implementation);
}

void MainWindow::showApplyDialog(bool warning, const QString &title, const QString &text)
{
    m_lastApplyDialogTitle = title;
    m_lastApplyDialogText = text;
    // The injected test implementation exercises the persistence logic without
    // a user to dismiss modal dialogs; the real path keeps the dialogs.
    if (m_applyImplementation)
        return;
    if (warning)
        QMessageBox::warning(this, title, text);
    else
        QMessageBox::information(this, title, text);
}

void MainWindow::onApplyFinished()
{
    if (!m_applyWatcher)
        return;

    const hardware::ApplyResult result = m_applyWatcher->result();
    m_lastApplyResult = result;
    m_applyWatcher->deleteLater();
    m_applyWatcher = nullptr;
    QGuiApplication::restoreOverrideCursor();

    const QString devicePath = m_applyDevicePath;
    const core::DeviceSettings settings = m_applySettings;
    const bool editorChangedDuringApply =
        !sameDeviceSettings(collectSettings(), m_applyStartEditorSettings);
    const QString profileName = m_applyProfileName;
    m_applyDevicePath.clear();
    m_applyProfileName.clear();

    // Restore the editor state for every outcome (success, failure, rollback
    // or a failed rollback) before any dialog or deferred quit can run.
    setEditingEnabled(true);
    updateDeviceAuthorizationState();

    if (!hardware::applySucceeded(result)) {
        // Failure, rejection, timeout, read-back mismatch, rollback or a failed
        // rollback: the mouse did not confirm the requested settings, so the
        // store keeps the last confirmed ones and the editor is left as the
        // user typed it for a retry. Nothing is persisted.
        const QString context = profileName.isEmpty()
            ? QStringLiteral("settings")
            : QStringLiteral("profile \"%1\"").arg(profileName);
        showApplyDialog(
            true, QStringLiteral("Error"),
            QStringLiteral("Failed to apply %1 to %2: %3.")
                .arg(context, devicePath, hardware::describeApplyResult(result)));
        if (m_quitAfterApply) {
            m_quitAfterApply = false;
            onQuitTriggered();
        }
        return;
    }

    // Confirmed by ACK and read-back: this is now the device state, so it
    // becomes the persisted state and the value Cancel restores.
    m_appliedSettings = settings;
    m_store.saveDeviceSettings(m_appliedSettings);
    if (m_titleBar)
        m_titleBar->setStatusText(QString());

    // Refresh the editors from the confirmed settings only when the editor did
    // not change while Apply was in flight. Newer edits stay visible so they can
    // be applied, instead of being silently discarded.
    if (!editorChangedDuringApply)
        applySettingsToUi(settings);
    if (!profileName.isEmpty()) {
        showApplyDialog(false, QStringLiteral("Success"),
                        QStringLiteral("Profile \"%1\" applied to %2.")
                            .arg(profileName, devicePath));
    } else {
        showDpiToast(settings.dpiStages[settings.activeStage - 1]);
        QString detail = QStringLiteral("Settings applied to %1.").arg(devicePath);
        if (editorChangedDuringApply) {
            detail += QStringLiteral(" Newer editor changes were kept; press Apply "
                                     "to write them.");
        }
        showApplyDialog(false, QStringLiteral("Success"), detail);
    }

    if (m_quitAfterApply) {
        m_quitAfterApply = false;
        onQuitTriggered();
    }
}

// ---------------------------------------------------------------------------
// Settings page: devices, profiles, system
// ---------------------------------------------------------------------------

void MainWindow::populateDevices(bool allDevices, const QString &preferredPath)
{
    if (!m_deviceCombo)
        return;
    QString wanted = preferredPath;
    if (wanted.isEmpty())
        wanted = m_currentDevicePath;

    m_devices = discoverDevices(allDevices);

    const QSignalBlocker blocker(m_deviceCombo);
    m_deviceCombo->clear();
    int select = -1;
    for (int i = 0; i < m_devices.size(); ++i) {
        const hardware::InputDeviceInfo &device = m_devices[i];
        // "Show All" is inspection only: mark entries this project cannot write
        // to, so the list itself explains why Apply stays disabled.
        const QString suffix = hardware::isAuthorizedDevice(device)
            ? QString()
            : QStringLiteral(" — unsupported");
        m_deviceCombo->addItem(
            QStringLiteral("%1 (%2)%3").arg(device.name, device.devnode, suffix));
        if (device.devnode == wanted)
            select = i;
    }
    if (select < 0 && !m_devices.isEmpty()) {
        // Prefer an authorized entry when the wanted one is not in the list.
        for (int i = 0; i < m_devices.size(); ++i) {
            if (hardware::isAuthorizedDevice(m_devices[i])) {
                select = i;
                break;
            }
        }
    }
    if (select < 0 && !m_devices.isEmpty())
        select = 0;
    m_deviceCombo->setCurrentIndex(select);

    // Must run after the list changes: Apply/Read availability depends on the
    // selected entry being an authorized Attack Shark device.
    updateDeviceAuthorizationState();
}

QString MainWindow::selectedDevicePath() const
{
    if (!m_deviceCombo)
        return {};
    const int index = m_deviceCombo->currentIndex();
    if (index < 0 || index >= m_devices.size())
        return {};
    return m_devices[index].devnode;
}

bool MainWindow::selectedDeviceIsAuthorized() const
{
    if (!m_deviceCombo)
        return false;
    const int index = m_deviceCombo->currentIndex();
    if (index < 0 || index >= m_devices.size())
        return false;
    return hardware::isAuthorizedDevice(m_devices[index]);
}

void MainWindow::updateDeviceAuthorizationState()
{
    // "Show All" is for inspection only. When the selected entry is not a
    // supported Attack Shark mouse the write paths are disabled and the reason
    // is shown, rather than letting Apply fail with a USB error or, worse,
    // opening the foreign device.
    const bool hasDevice = m_deviceCombo && m_deviceCombo->currentIndex() >= 0;
    const bool authorized = selectedDeviceIsAuthorized();
    const bool canWrite = hasDevice && authorized && selectedDevicePath() == m_currentDevicePath;
    const bool busy = m_applyWatcher != nullptr || m_readWatcher != nullptr;
    setApplyControlsEnabled(canWrite && !busy && !m_requiresSnapshot);
    if (m_readFromMouseButton)
        m_readFromMouseButton->setEnabled(canWrite && !busy);

    if (m_deviceAuthorizationLabel) {
        if (hasDevice && !authorized) {
            m_deviceAuthorizationLabel->setText(
                QStringLiteral("Show All lists every mouse for inspection only. Settings can "
                               "only be written to supported Attack Shark devices "
                               "(1d57:fa60, 1d57:fa61 or 1d57:fa55)."));
            m_deviceAuthorizationLabel->setVisible(true);
        } else if (hasDevice && !canWrite) {
            m_deviceAuthorizationLabel->setText(
                QStringLiteral("Press OK to use this device and read its settings."));
            m_deviceAuthorizationLabel->setVisible(true);
        } else {
            m_deviceAuthorizationLabel->clear();
            m_deviceAuthorizationLabel->setVisible(false);
        }
    }
}

void MainWindow::refreshSettingsPageFromStorage()
{
    const core::AppPreferences preferences = m_store.loadPreferences();
    QString savedPath = preferences.devicePath;
    if (savedPath.isEmpty())
        savedPath = m_currentDevicePath;

    setToggleSilently(m_showAllToggle, preferences.allDevices);
    setToggleSilently(m_minimizeTrayToggle, preferences.minimizeToTray);
    setToggleSilently(m_startupToggle, system::isAutostartEnabled());
    populateDevices(preferences.allDevices, savedPath);
    if (m_profileCombo)
        m_profileCombo->setCurrentIndex(0);
}

void MainWindow::onShowAllToggled(bool checked)
{
    QString preferred = selectedDevicePath();
    if (preferred.isEmpty())
        preferred = m_currentDevicePath;
    populateDevices(checked, preferred);
}

void MainWindow::onRefreshDevicesClicked()
{
    QString preferred = selectedDevicePath();
    if (preferred.isEmpty())
        preferred = m_currentDevicePath;
    populateDevices(m_showAllToggle->isChecked(), preferred);
}

void MainWindow::onApplyProfileClicked()
{
    if (m_applyWatcher || m_readWatcher)
        return;

    const core::BuiltInProfile *profile =
        core::findBuiltInProfile(m_profileCombo ? m_profileCombo->currentText() : QString());
    if (!profile)
        profile = core::findBuiltInProfile(QStringLiteral("Default"));

    QString devicePath = selectedDevicePath();
    if (devicePath.isEmpty())
        devicePath = m_currentDevicePath;
    if (devicePath.isEmpty()) {
        QMessageBox::warning(this, QStringLiteral("Error"),
                             QStringLiteral("No device selected. Open Settings to choose a "
                                            "device before applying a profile."));
        return;
    }

    const core::DeviceSettings updated = core::applyProfile(collectSettings(), *profile);
    startApply(devicePath, updated, profile->name);
}

void MainWindow::onSettingsOkClicked()
{
    if (m_readWatcher || m_applyWatcher)
        return;

    const QString chosen = selectedDevicePath();
    const QString previousPath = m_currentDevicePath;

    // Only application preferences belong to this page. Hardware settings are
    // written exclusively by a confirmed Apply, never by OK here, so the
    // editors' unapplied state cannot leak into app.conf.
    core::AppPreferences preferences = m_store.loadPreferences();
    if (!chosen.isEmpty())
        preferences.devicePath = chosen;
    preferences.allDevices = m_showAllToggle->isChecked();
    preferences.minimizeToTray = m_minimizeTrayToggle->isChecked();
    m_store.savePreferences(preferences);

    if (!system::setAutostartEnabled(m_startupToggle->isChecked())) {
        setToggleSilently(m_startupToggle, system::isAutostartEnabled());
        QMessageBox::warning(this, QStringLiteral("Startup"),
                             QStringLiteral("Could not update the autostart entry."));
    }
    setTrayEnabled(preferences.minimizeToTray);

    if (!chosen.isEmpty() && chosen != previousPath) {
        // Read the new device before allowing edits.
        m_currentDevicePath = chosen;
        m_connectionKey = connectionKey();
        m_lastSample.clear();
        showBattery(QStringLiteral("Reading battery…"), {});
        applySettingsToUi(m_appliedSettings);
        if (selectedDeviceIsAuthorized()) {
            m_initialRead = true;
            startRead(chosen);
        }
    }
    updateDeviceAuthorizationState();
}

void MainWindow::onSettingsCancelClicked()
{
    if (m_readWatcher || m_applyWatcher)
        return;

    // Discard everything edited on the Settings page and restore the last
    // confirmed hardware state in the editor.
    refreshSettingsPageFromStorage();
    applySettingsToUi(m_appliedSettings);
}

// ---------------------------------------------------------------------------
// Device / battery
// ---------------------------------------------------------------------------

QString MainWindow::connectionKey() const
{
    if (m_currentDevicePath.isEmpty())
        return {};
    const auto loc = resolveDeviceLocation(m_currentDevicePath);
    if (!loc || !hardware::isAuthorizedDevice(*loc))
        return {};
    return QStringLiteral("%1:%2:%3:%4").arg(m_currentDevicePath)
        .arg(loc->productId).arg(loc->bus).arg(loc->address);
}

bool MainWindow::refreshConnection()
{
    const auto key = connectionKey();
    if (key == m_connectionKey)
        return false;
    m_lastSample.clear();
    m_pendingBatteryPath.clear();
    m_refreshDue = 0;
    showBattery(key.isEmpty() ? QStringLiteral("Disconnected")
                              : QStringLiteral("Reading battery…"), {});
    if (m_readWatcher || m_applyWatcher)
        return true;
    m_connectionKey = key;
    m_requiresSnapshot = true;
    populateDevices(m_showAllToggle->isChecked(), m_currentDevicePath);
    updateDeviceAuthorizationState();
    if (!key.isEmpty() && selectedDevicePath() == m_currentDevicePath
        && selectedDeviceIsAuthorized()) {
        m_initialRead = true;
        startRead(m_currentDevicePath);
    } else {
        m_titleBar->setStatusText(QStringLiteral("Disconnected — settings are offline"));
    }
    return true;
}

void MainWindow::showBattery(const QString &text, const QString &detail)
{
    m_batteryTip = text;
    if (!detail.isEmpty())
        m_batteryTip += QLatin1Char('\n') + detail;
    m_titleBar->setBatteryText(text);
    m_titleBar->setBatteryTooltip(m_batteryTip);
    if (m_tray)
        m_tray->setToolTip(QString::fromLatin1(kAppTitle) + QLatin1Char('\n') + m_batteryTip);
}

void MainWindow::loadDeviceAndBattery(const QString &devicePath)
{
    m_currentDevicePath = devicePath;

    m_refreshDue = 0;
    showBattery(QStringLiteral("Reading battery…"), m_lastSample);

    // A read can legitimately take several seconds while the mouse is asleep
    // (the transport retries for a while before giving up). Waiting for it here
    // would freeze the window, so instead remember the request and start it as
    // soon as the in-flight read finishes.
    if (m_batteryWatcher) {
        m_pendingBatteryPath = devicePath;
        return;
    }

    startBatteryRead(devicePath);
}

void MainWindow::startBatteryRead(const QString &devicePath)
{
    m_batteryKey = connectionKey();
    m_batteryWatcher = new QFutureWatcher<hardware::protocol::BatteryReading>(this);
    connect(m_batteryWatcher, &QFutureWatcher<hardware::protocol::BatteryReading>::finished,
            this, &MainWindow::onBatteryReady);
    const BatteryImplementation implementation = m_batteryImplementation;
    m_batteryWatcher->setFuture(QtConcurrent::run([implementation, devicePath]() {
        if (implementation)
            return implementation(devicePath);
        return hardware::readBattery(devicePath);
    }));
}

void MainWindow::onBatteryReady()
{
    if (!m_batteryWatcher)
        return;

    const hardware::protocol::BatteryReading battery = m_batteryWatcher->result();
    m_batteryWatcher->deleteLater();
    m_batteryWatcher = nullptr;

    // A newer request arrived while this read was in flight; drop this result
    // and serve the latest one instead.
    if (!m_pendingBatteryPath.isEmpty()) {
        const QString pendingPath = m_pendingBatteryPath;
        m_pendingBatteryPath.clear();
        startBatteryRead(pendingPath);
        return;
    }

    if (m_batteryKey != connectionKey() || m_batteryKey != m_connectionKey) {
        refreshConnection();
        return;
    }

    using Status = hardware::protocol::BatteryStatus;
    const auto now = QDateTime::currentMSecsSinceEpoch();
    m_refreshDue = now + 60000;
    switch (battery.status) {
    case Status::Wired:
        m_refreshDue = 0;
        showBattery(QStringLiteral("USB · Battery unavailable"),
                    QStringLiteral("USB connected. Charge state and level not reported."));
        return;
    case Status::Busy:
        m_refreshDue = now + 3000;
        showBattery(QStringLiteral("Wireless · Busy"), m_lastSample);
        return;
    case Status::Timeout:
        showBattery(QStringLiteral("Wireless · No battery data"),
                    QStringLiteral("No battery frame. Mouse may be asleep.\n") + m_lastSample);
        return;
    case Status::InvalidFrame:
        showBattery(QStringLiteral("Invalid battery report"), m_lastSample);
        return;
    case Status::Error:
        showBattery(QStringLiteral("Battery read failed"), m_lastSample);
        return;
    case Status::Unavailable:
        showBattery(QStringLiteral("Battery unavailable"), m_lastSample);
        return;
    case Status::Live:
        break;
    }
    if (!battery.available || battery.percent < 0 || battery.percent > 100
        || now - battery.receivedMs >= 60000 || now < battery.receivedMs) {
        showBattery(QStringLiteral("Battery unavailable"), m_lastSample);
        m_refreshDue = now + 3000;
        return;
    }
    m_refreshDue = battery.receivedMs + 60000;
    const auto time = QDateTime::fromMSecsSinceEpoch(battery.receivedMs).toString(Qt::ISODate);
    const auto raw = QByteArray(reinterpret_cast<const char *>(battery.frame.data()), 5);
    m_lastSample = QStringLiteral("Last report: %1% at %2\n%3")
        .arg(battery.percent).arg(time, QString::fromLatin1(raw.toHex(' ')));
    if (battery.frame[1] == 0x10)
        m_lastSample += QStringLiteral("\nReported level: %1/10").arg(battery.percent / 10);
    const auto text = battery.charging ? QStringLiteral("Charging: %1%")
                                       : QStringLiteral("Wireless: %1%");
    showBattery(text.arg(battery.percent), m_lastSample
        + (!battery.chargeKnown ? QStringLiteral("\nCharge state unknown") : QString()));
    // Legacy cache has neither device identity nor time. Never display it.
    if (m_store.lastKnownBatteryPercent() != battery.percent)
        m_store.setLastKnownBatteryPercent(battery.percent);
}

// ---------------------------------------------------------------------------
// System tray
// ---------------------------------------------------------------------------

void MainWindow::setupSystemTray()
{
    if (m_tray)
        return;
    if (!QSystemTrayIcon::isSystemTrayAvailable())
        return;

    m_trayMenu = new QMenu(this);
    QAction *showAction = m_trayMenu->addAction(QStringLiteral("Show / Hide"));
    QAction *quitAction = m_trayMenu->addAction(QStringLiteral("Quit"));

    connect(showAction, &QAction::triggered, this, &MainWindow::onShowHideTriggered);
    connect(quitAction, &QAction::triggered, this, &MainWindow::onQuitTriggered);

    m_tray = new QSystemTrayIcon(this);
    m_tray->setIcon(QIcon(QStringLiteral(":/images/assets/mouse.png")));
    m_tray->setToolTip(QString::fromLatin1(kAppTitle) + QLatin1Char('\n') + m_batteryTip);
    m_tray->setContextMenu(m_trayMenu);
    connect(m_tray, &QSystemTrayIcon::activated, this, &MainWindow::onTrayActivated);
    m_tray->show();
}

void MainWindow::setTrayEnabled(bool enabled)
{
    if (enabled) {
        if (!m_tray)
            setupSystemTray();
        return;
    }
    if (m_tray) {
        m_tray->hide();
        delete m_tray;
        m_tray = nullptr;
    }
    if (m_trayMenu) {
        delete m_trayMenu;
        m_trayMenu = nullptr;
    }
}

void MainWindow::onTrayActivated(QSystemTrayIcon::ActivationReason reason)
{
    if (reason == QSystemTrayIcon::Trigger ||
        reason == QSystemTrayIcon::DoubleClick) {
        onShowHideTriggered();
    }
}

void MainWindow::onShowHideTriggered()
{
    if (isHidden() || isMinimized())
        showNormal();
    else
        hide();
}

void MainWindow::onQuitTriggered()
{
    // Quit must never interrupt an in-flight Apply or read: the worker would
    // keep running with its watcher gone, and a partial write cannot be rolled
    // back any more. Mark the request and finish when the operation completes.
    if (m_applyWatcher || m_readWatcher) {
        m_quitAfterApply = true;
        if (m_titleBar)
            m_titleBar->setStatusText(
                QStringLiteral("Finishing the current operation before quitting\u2026"));
        return;
    }

    // Tests drive quit requests with injected implementations; exiting the test
    // process is never what they are checking, so record the request instead.
    if (m_applyImplementation || m_readImplementation) {
        m_quitRequested = true;
        return;
    }

    if (m_tray)
        m_tray->hide();
    QApplication::quit();
}

// ---------------------------------------------------------------------------
// DPI toast (existing feedback feature)
// ---------------------------------------------------------------------------

void MainWindow::showDpiToast(int dpi)
{
    if (!m_dpiToast) {
        m_dpiToast = new QLabel(nullptr);
        m_dpiToast->setObjectName(QStringLiteral("dpiToast"));
        m_dpiToast->setWindowFlags(Qt::FramelessWindowHint | Qt::Tool | Qt::WindowStaysOnTopHint);
        m_dpiToast->setStyleSheet(
            QStringLiteral("QLabel{background-color:#1e2022;color:#f2f4f5;"
                           "border:1px solid #3a3d40;border-radius:8px;"
                           "padding:10px 18px;font-family:'%1';"
                           "font-size:14px;font-weight:600;}")
                .arg(UiTheme::interfaceFontFamily()));
        m_dpiToast->setAlignment(Qt::AlignCenter);
    }
    m_dpiToast->setText(QStringLiteral("DPI: %1").arg(dpi));
    m_dpiToast->adjustSize();

    if (QScreen *scr = screen()) {
        const QRect geo = scr->availableGeometry();
        m_dpiToast->move(geo.right() - m_dpiToast->width() - 24,
                         geo.bottom() - m_dpiToast->height() - 24);
    }
    m_dpiToast->show();
    m_dpiToast->raise();

    if (!m_dpiToastTimer) {
        m_dpiToastTimer = new QTimer(this);
        m_dpiToastTimer->setSingleShot(true);
        connect(m_dpiToastTimer, &QTimer::timeout, this, [this]() {
            if (m_dpiToast)
                m_dpiToast->hide();
        });
    }
    m_dpiToastTimer->start(2500);
}

} // namespace r1::ui
