#ifndef R1_UI_WIDGETS_H
#define R1_UI_WIDGETS_H

#include <QAbstractSpinBox>
#include <QAbstractButton>
#include <QColor>
#include <QComboBox>
#include <QEvent>
#include <QFont>
#include <QStringList>
#include <QLabel>
#include <QPushButton>
#include <QSpinBox>
#include <QWidget>

class QBoxLayout;
class QGridLayout;
class QLayout;
class QPropertyAnimation;

constexpr QEvent::Type UiScaleChangeEvent =
    static_cast<QEvent::Type>(QEvent::User + 731);

namespace UiTheme {
constexpr qreal kReferenceWidth = 1336.0;
constexpr qreal kReferenceHeight = 754.0;

qreal scale();
void setScale(qreal scale);
int px(int base);
qreal pxF(qreal base);

QFont makeFont(int pixelSize, int weight = QFont::Normal);
// Font family actually available on this system: Open Sans, else Noto Sans,
// else DejaVu Sans, else Liberation Sans, else the platform default.
QString interfaceFontFamily();
// Same resolution over an explicit candidate list (test seam).
QString resolveInterfaceFontFamily(const QStringList &candidates);

// Secondary text colours. Each reaches at least 4.5:1 against both the card
// (#1e2022) and window (#181a1c) backgrounds, which the previous muted greys
// (#7f868c, #6f767c, #767c82) did not.
QString secondaryTextColor(); // #9099a0
QString mutedTextColor();     // #8f979e
QString subtleTextColor();    // #8e959b
QColor cardBackgroundColor();
QColor windowBackgroundColor();

void setFontSpec(QWidget *widget, int pixelSize, int weight = QFont::Normal);
QLabel *makeLabel(const QString &text, int pixelSize, int weight,
                  const QString &color, QWidget *parent = nullptr);
QPushButton *makePrimaryButton(const QString &text, QWidget *parent = nullptr);
QPushButton *makeSecondaryButton(const QString &text, QWidget *parent = nullptr);
QPushButton *makeDialogButton(const QString &text, QWidget *parent = nullptr);
void styleWhiteDialogButton(QPushButton *button);

void setResponsiveWidth(QWidget *widget, int baseWidth);
void setResponsiveHeight(QWidget *widget, int baseHeight);
void setResponsiveSize(QWidget *widget, int baseWidth, int baseHeight);
void setResponsiveMargins(QLayout *layout, int left, int top, int right, int bottom);
void setResponsiveSpacing(QBoxLayout *layout, int baseSpacing);
void setResponsiveGridSpacing(QGridLayout *layout, int baseHorizontal, int baseVertical);
void addGap(QBoxLayout *layout, int basePx, bool horizontal = false,
            QWidget *parent = nullptr);
void refreshResponsive(QWidget *root);
} // namespace UiTheme

// Rounded card painted with the panel palette.
class CardWidget : public QWidget
{
public:
    explicit CardWidget(QWidget *parent = nullptr);

protected:
    void paintEvent(QPaintEvent *event) override;
};

// Rounded pill switch with a small sliding animation.
class ToggleSwitch : public QAbstractButton
{
    Q_OBJECT
    Q_PROPERTY(qreal knobPos READ knobPos WRITE setKnobPos)

public:
    explicit ToggleSwitch(QWidget *parent = nullptr);

    qreal knobPos() const { return m_knobPos; }
    void setKnobPos(qreal pos);

    QSize sizeHint() const override { return QSize(UiTheme::px(48), UiTheme::px(24)); }

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    qreal m_knobPos = 0.0;
    QPropertyAnimation *m_animation = nullptr;
};

// Slider with the look from the reference: thin track, white filled part and
// round white handle.
class SmartSlider : public QWidget
{
    Q_OBJECT

public:
    explicit SmartSlider(QWidget *parent = nullptr);

    void setRange(int minimum, int maximum);
    void setSingleStep(int step);
    void setValue(int value);
    int value() const { return m_value; }
    int minimum() const { return m_min; }
    int maximum() const { return m_max; }

    QSize sizeHint() const override { return QSize(UiTheme::px(240), UiTheme::px(28)); }
    QSize minimumSizeHint() const override { return QSize(UiTheme::px(80), UiTheme::px(28)); }

signals:
    void valueChanged(int value);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;

private:
    QRectF handleRect() const;
    void updateFromX(qreal x);
    int snapped(int raw) const;

    int m_min = 0;
    int m_max = 100;
    int m_step = 1;
    int m_value = 0;
    bool m_dragging = false;
};

// Combo box painted to match the dark rounded fields of the reference.
class StyledComboBox : public QComboBox
{
    Q_OBJECT

public:
    explicit StyledComboBox(QWidget *parent = nullptr);

    // Text painted when the combo has no items. Without it an empty combo is an
    // unexplained blank field (for example when no mouse is connected).
    void setEmptyText(const QString &text);
    QString emptyText() const { return m_emptyText; }

protected:
    void paintEvent(QPaintEvent *event) override;
    bool event(QEvent *event) override;

private:
    void updatePopupStyle();

    QString m_emptyText;
};

class TitleBarButton : public QAbstractButton
{
public:
    enum Kind { Minimize, Maximize, Close };

    explicit TitleBarButton(Kind kind, QWidget *parent = nullptr);
    void setRestoreIcon(bool restore);

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    Kind m_kind;
    bool m_restore = false;
};

class TitleBar : public QWidget
{
    Q_OBJECT

public:
    explicit TitleBar(QWidget *parent = nullptr);

    void setBatteryText(const QString &text);
    void setBatteryTooltip(const QString &tooltip);
    // Transient helper text next to the title, used for neutral messages such
    // as "Stage 3 selected — press Apply". An empty string hides it.
    void setStatusText(const QString &text);
    QString statusText() const;
    void setMaximized(bool maximized);

signals:
    void minimizeRequested();
    void maximizeRequested();
    void closeRequested();

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    bool event(QEvent *event) override;

private:
    void updateBatteryStyle();

    QLabel *m_title = nullptr;
    QLabel *m_status = nullptr;
    QLabel *m_battery = nullptr;
    TitleBarButton *m_minButton = nullptr;
    TitleBarButton *m_maxButton = nullptr;
    TitleBarButton *m_closeButton = nullptr;
    bool m_dragging = false;
    QPoint m_dragOffset;
    bool m_maximized = false;
};

class NavButton : public QAbstractButton
{
    Q_OBJECT

public:
    enum IconKind { Pulse, Bulb, Gear };

    explicit NavButton(IconKind icon, const QString &text, QWidget *parent = nullptr);

    QSize sizeHint() const override { return QSize(UiTheme::px(235), UiTheme::px(48)); }

protected:
    void paintEvent(QPaintEvent *event) override;
    void focusInEvent(QFocusEvent *event) override;
    void focusOutEvent(QFocusEvent *event) override;

private:
    void paintIcon(QPainter &p, const QRectF &rect, const QColor &color) const;
    IconKind m_icon;
    bool m_keyboardFocus = false;
};

class IconButton : public QAbstractButton
{
    Q_OBJECT

public:
    explicit IconButton(QWidget *parent = nullptr);
    QSize sizeHint() const override { return QSize(UiTheme::px(39), UiTheme::px(39)); }

protected:
    void paintEvent(QPaintEvent *event) override;
};

class StepArrows : public QWidget
{
    Q_OBJECT

public:
    explicit StepArrows(QWidget *parent = nullptr);

    void setSelectedStyle(bool selected);
    QSize sizeHint() const override { return QSize(UiTheme::px(16), UiTheme::px(34)); }

signals:
    void stepUp();
    void stepDown();

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void leaveEvent(QEvent *event) override;

private:
    bool m_hoverUp = false;
    bool m_hoverDown = false;
    bool m_selected = false;
};

class DpiSpinBox : public QSpinBox
{
public:
    explicit DpiSpinBox(QWidget *parent = nullptr);

    // The sensor only exposes 320 values (50 DPI steps up to 10000, 100 DPI
    // steps above it). Typed or programmatic values are snapped down onto that
    // grid so the field never shows a value the mouse cannot be sent.
    void setValue(int value);
    int valueFromText(const QString &text) const override;
    void stepBy(int steps) override;
    QValidator::State validate(QString &text, int &position) const override;
};

// Borderless editable combo-like field for a DPI stage.
class DpiStageRow : public QWidget
{
    Q_OBJECT

public:
    explicit DpiStageRow(int index, QWidget *parent = nullptr);

    int stageIndex() const { return m_index; }
    int value() const;
    void setValue(int value);
    void setSelected(bool selected);
    bool isSelected() const { return m_selected; }

signals:
    void selected(int index);
    void dpiChanged(int index, int value);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    bool event(QEvent *event) override;

private:
    void updateColors();

    int m_index = 0;
    bool m_selected = false;
    QLabel *m_label = nullptr;
    DpiSpinBox *m_spin = nullptr;
    StepArrows *m_arrows = nullptr;
};

class SidebarWidget : public QWidget
{
    Q_OBJECT

public:
    explicit SidebarWidget(QWidget *parent = nullptr);

protected:
    void paintEvent(QPaintEvent *event) override;
};

class PageWidget : public QWidget
{
public:
    explicit PageWidget(QWidget *parent = nullptr);

protected:
    void paintEvent(QPaintEvent *event) override;
};

// Thin invisible window-edge grips for resizing the frameless window.
class ResizeGrip : public QWidget
{
public:
    ResizeGrip(Qt::Edges edges, Qt::CursorShape cursor, QWidget *parent = nullptr);

protected:
    void mousePressEvent(QMouseEvent *event) override;

private:
    Qt::Edges m_edges;
};

#endif // R1_UI_WIDGETS_H
