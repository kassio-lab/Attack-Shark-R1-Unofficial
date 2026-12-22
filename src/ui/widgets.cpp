#include "ui/widgets.h"

#include "core/device_settings.h"

#include <QBoxLayout>
#include <QCoreApplication>
#include <QEasingCurve>
#include <QFocusEvent>
#include <QFontInfo>
#include <QFontMetricsF>
#include <QGuiApplication>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLayout>
#include <QListView>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPropertyAnimation>
#include <QValidator>
#include <QWheelEvent>
#include <QWindow>
#include <QtMath>

namespace {

namespace Color {
const QColor WindowBg("#181a1c");
const QColor TitleBg("#202225");
const QColor SidebarBg("#1a1c1e");
const QColor CardBg("#1e2022");
const QColor CardBorder("#2f3235");
const QColor Divider("#2a2d30");
const QColor ComboBg("#1a1c1e");
const QColor ComboBorder("#393c3f");
const QColor Track("#4a4e52");
const QColor TrackActive("#e8eaec");
const QColor AccentText("#e9ebed");
} // namespace Color

QPointF eventPos(const QMouseEvent *event)
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    return event->position();
#else
    return event->localPos();
#endif
}

QPointF eventGlobalPos(const QMouseEvent *event)
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    return event->globalPosition();
#else
    return event->globalPos();
#endif
}

} // namespace

namespace UiTheme {

namespace {
qreal g_scale = 1.0;
} // namespace

QString resolveInterfaceFontFamily(const QStringList &candidates)
{
    // Open Sans is not installed everywhere. Asking Qt for a family it cannot
    // provide silently substitutes an arbitrary one, so every candidate is
    // probed with QFontInfo and the first family Qt can actually resolve wins;
    // the last resort is the platform default rather than a missing name.
    for (const QString &candidate : candidates) {
        if (candidate.isEmpty())
            continue;
        const QFont probe(candidate);
        if (QFontInfo(probe).family().compare(candidate, Qt::CaseInsensitive) == 0)
            return candidate;
    }
    if (!QGuiApplication::instance())
        return QStringLiteral("Sans Serif");
    return QFont().defaultFamily();
}

QString interfaceFontFamily()
{
    static const QString family = resolveInterfaceFontFamily({
        QStringLiteral("Open Sans"),
        QStringLiteral("Noto Sans"),
        QStringLiteral("DejaVu Sans"),
        QStringLiteral("Liberation Sans"),
    });
    return family;
}

QString secondaryTextColor()
{
    return QStringLiteral("#9099a0");
}

QString mutedTextColor()
{
    return QStringLiteral("#8f979e");
}

QString subtleTextColor()
{
    return QStringLiteral("#8e959b");
}

QColor cardBackgroundColor()
{
    return Color::CardBg;
}

QColor windowBackgroundColor()
{
    return Color::WindowBg;
}

} // namespace UiTheme

namespace UiTheme {
namespace {

void applyButtonStyle(QPushButton *button, int kind)
{
    const int radius = px(kind == 1 ? 7 : 8);
    const int fontSize = px(kind == 1 ? 15 : 16);
    const int padding = px(kind == 1 ? 12 : 16);

    QString style;
    switch (kind) {
    case 0: // primary white
        style = QStringLiteral(
            "QPushButton {"
            "  background-color: #f3f4f5;"
            "  color: #151719;"
            "  border: none;"
            "  border-radius: %1px;"
            "  font-family: '%4';"
            "  font-size: %2px;"
            "  font-weight: 600;"
            "  padding: 0px %3px;"
            "}"
            "QPushButton:hover { background-color: #ffffff; }"
            "QPushButton:pressed { background-color: #dcdfe2; }"
            "QPushButton:disabled { background-color: #45494c; color: #858b90; }")
                .arg(radius).arg(fontSize).arg(padding).arg(interfaceFontFamily());
        break;
    case 1: // secondary outlined
        style = QStringLiteral(
            "QPushButton {"
            "  background-color: #1e2022;"
            "  color: #a3aab0;"
            "  border: 1px solid #3a3d40;"
            "  border-radius: %1px;"
            "  font-family: '%4';"
            "  font-size: %2px;"
            "  font-weight: 600;"
            "  padding: 0px %3px;"
            "}"
            "QPushButton:hover { border-color: #555b60; color: #e5e8ea; }"
            "QPushButton:pressed { background-color: #2a2d30; }")
                .arg(radius).arg(fontSize).arg(padding).arg(interfaceFontFamily());
        break;
    case 2: // dark dialog button
        style = QStringLiteral(
            "QPushButton {"
            "  background-color: #1b1d1f;"
            "  color: #e8eaed;"
            "  border: 1px solid #3d4144;"
            "  border-radius: %1px;"
            "  font-family: '%4';"
            "  font-size: %2px;"
            "  font-weight: 600;"
            "  padding: 0px %3px;"
            "}"
            "QPushButton:hover { background-color: #25282b; border-color: #4d5257; }"
            "QPushButton:pressed { background-color: #2f3336; }")
                .arg(radius).arg(fontSize).arg(padding).arg(interfaceFontFamily());
        break;
    default: // white dialog button
        style = QStringLiteral(
            "QPushButton {"
            "  background-color: #f3f4f5;"
            "  color: #17191b;"
            "  border: none;"
            "  border-radius: %1px;"
            "  font-family: '%4';"
            "  font-size: %2px;"
            "  font-weight: 600;"
            "  padding: 0px %3px;"
            "}"
            "QPushButton:hover { background-color: #ffffff; }"
            "QPushButton:pressed { background-color: #dcdfe2; }")
                .arg(radius).arg(fontSize).arg(padding).arg(interfaceFontFamily());
        break;
    }
    button->setStyleSheet(style);
}

QWidget *layoutOwner(QBoxLayout *layout)
{
    QObject *obj = layout;
    while (obj) {
        if (auto *widget = qobject_cast<QWidget *>(obj))
            return widget;
        if (auto *l = qobject_cast<QLayout *>(obj)) {
            if (QWidget *parent = l->parentWidget())
                return parent;
        }
        obj = obj->parent();
    }
    return nullptr;
}
} // namespace

qreal scale()
{
    return g_scale;
}

void setScale(qreal scale)
{
    g_scale = qBound(0.5, scale, 3.0);
}

int px(int base)
{
    if (base == 0)
        return 0;
    return qMax(1, qRound(base * g_scale));
}

qreal pxF(qreal base)
{
    return base * g_scale;
}

QFont makeFont(int pixelSize, int weight)
{
    QFont font(interfaceFontFamily());
    font.setPixelSize(qMax(1, qRound(pixelSize * g_scale)));
    font.setWeight(static_cast<QFont::Weight>(weight));
    return font;
}

void setFontSpec(QWidget *widget, int pixelSize, int weight)
{
    if (!widget)
        return;
    widget->setProperty("_uiFontPx", pixelSize);
    widget->setProperty("_uiFontWeight", weight);
    widget->setFont(makeFont(pixelSize, weight));
}

QLabel *makeLabel(const QString &text, int pixelSize, int weight,
                  const QString &color, QWidget *parent)
{
    auto *label = new QLabel(text, parent);
    setFontSpec(label, pixelSize, weight);
    label->setStyleSheet(QStringLiteral("color: %1; background: transparent;").arg(color));
    return label;
}

QPushButton *makePrimaryButton(const QString &text, QWidget *parent)
{
    auto *button = new QPushButton(text, parent);
    setFontSpec(button, 16, QFont::DemiBold);
    button->setCursor(Qt::PointingHandCursor);
    button->setProperty("_uiButtonStyle", 0);
    applyButtonStyle(button, 0);
    return button;
}

QPushButton *makeSecondaryButton(const QString &text, QWidget *parent)
{
    auto *button = new QPushButton(text, parent);
    setFontSpec(button, 15, QFont::DemiBold);
    button->setCursor(Qt::PointingHandCursor);
    button->setProperty("_uiButtonStyle", 1);
    applyButtonStyle(button, 1);
    return button;
}

QPushButton *makeDialogButton(const QString &text, QWidget *parent)
{
    auto *button = new QPushButton(text, parent);
    setFontSpec(button, 16, QFont::DemiBold);
    button->setCursor(Qt::PointingHandCursor);
    button->setProperty("_uiButtonStyle", 2);
    applyButtonStyle(button, 2);
    return button;
}

void styleWhiteDialogButton(QPushButton *button)
{
    setFontSpec(button, 16, QFont::DemiBold);
    button->setCursor(Qt::PointingHandCursor);
    button->setProperty("_uiButtonStyle", 3);
    applyButtonStyle(button, 3);
}

void setResponsiveWidth(QWidget *widget, int baseWidth)
{
    if (!widget)
        return;
    widget->setProperty("_uiBaseW", baseWidth);
    widget->setFixedWidth(px(baseWidth));
}

void setResponsiveHeight(QWidget *widget, int baseHeight)
{
    if (!widget)
        return;
    widget->setProperty("_uiBaseH", baseHeight);
    widget->setFixedHeight(px(baseHeight));
}

void setResponsiveSize(QWidget *widget, int baseWidth, int baseHeight)
{
    if (!widget)
        return;
    widget->setProperty("_uiBaseW", baseWidth);
    widget->setProperty("_uiBaseH", baseHeight);
    widget->setFixedSize(px(baseWidth), px(baseHeight));
}

void setResponsiveMargins(QLayout *layout, int left, int top, int right, int bottom)
{
    if (!layout)
        return;
    layout->setProperty("_uiMarginL", left);
    layout->setProperty("_uiMarginT", top);
    layout->setProperty("_uiMarginR", right);
    layout->setProperty("_uiMarginB", bottom);
    layout->setContentsMargins(px(left), px(top), px(right), px(bottom));
}

void setResponsiveSpacing(QBoxLayout *layout, int baseSpacing)
{
    if (!layout)
        return;
    layout->setProperty("_uiSpacing", baseSpacing);
    layout->setSpacing(px(baseSpacing));
}

void setResponsiveGridSpacing(QGridLayout *layout, int baseHorizontal, int baseVertical)
{
    if (!layout)
        return;
    layout->setProperty("_uiHSpacing", baseHorizontal);
    layout->setProperty("_uiVSpacing", baseVertical);
    layout->setHorizontalSpacing(px(baseHorizontal));
    layout->setVerticalSpacing(px(baseVertical));
}

void addGap(QBoxLayout *layout, int basePx, bool horizontal, QWidget *parent)
{
    if (!layout)
        return;
    QWidget *owner = parent ? parent : layoutOwner(layout);
    auto *gap = new QWidget(owner);
    gap->setStyleSheet(QStringLiteral("background: transparent;"));
    gap->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    if (horizontal) {
        gap->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Preferred);
        setResponsiveWidth(gap, basePx);
    } else {
        gap->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
        setResponsiveHeight(gap, basePx);
    }
    layout->addWidget(gap);
}

namespace {
void applyLayoutTree(QLayout *layout)
{
    if (!layout)
        return;
    const QVariant ml = layout->property("_uiMarginL");
    const QVariant mt = layout->property("_uiMarginT");
    const QVariant mr = layout->property("_uiMarginR");
    const QVariant mb = layout->property("_uiMarginB");
    if (ml.isValid() || mt.isValid() || mr.isValid() || mb.isValid()) {
        layout->setContentsMargins(px(ml.toInt()), px(mt.toInt()),
                                   px(mr.toInt()), px(mb.toInt()));
    }

    const QVariant spacing = layout->property("_uiSpacing");
    if (spacing.isValid())
        layout->setSpacing(px(spacing.toInt()));

    const QVariant hSpacing = layout->property("_uiHSpacing");
    const QVariant vSpacing = layout->property("_uiVSpacing");
    if (hSpacing.isValid() || vSpacing.isValid()) {
        if (auto *grid = qobject_cast<QGridLayout *>(layout)) {
            if (hSpacing.isValid())
                grid->setHorizontalSpacing(px(hSpacing.toInt()));
            if (vSpacing.isValid())
                grid->setVerticalSpacing(px(vSpacing.toInt()));
        }
    }

    for (int i = 0; i < layout->count(); ++i) {
        QLayoutItem *item = layout->itemAt(i);
        if (item) {
            if (QLayout *child = item->layout())
                applyLayoutTree(child);
        }
    }
}
} // namespace

void refreshResponsive(QWidget *root)
{
    if (!root)
        return;

    QList<QWidget *> widgets = root->findChildren<QWidget *>();
    widgets.prepend(root);

    for (QWidget *w : widgets) {
        const QVariant fontPx = w->property("_uiFontPx");
        if (fontPx.isValid()) {
            const int weight = w->property("_uiFontWeight").toInt();
            w->setFont(makeFont(fontPx.toInt(), weight));
        }

        const QVariant baseW = w->property("_uiBaseW");
        const QVariant baseH = w->property("_uiBaseH");
        int height = baseH.isValid() ? px(baseH.toInt()) : 0;
        if (baseH.isValid() && qobject_cast<QLabel *>(w))
            height = qMax(height, w->fontMetrics().height());
        // Buttons shrink-wrap their label: a fixed base width smaller than the
        // styled text would clip the caption (for example "Cancel"). Their
        // final width is resolved after the stylesheet is applied below.
        const bool buttonWithStyle =
            qobject_cast<QPushButton *>(w) && w->property("_uiButtonStyle").isValid();
        if (baseW.isValid() && baseH.isValid()) {
            if (!buttonWithStyle)
                w->setFixedSize(px(baseW.toInt()), height);
            else
                w->setFixedHeight(height);
        } else if (baseW.isValid()) {
            if (!buttonWithStyle)
                w->setFixedWidth(px(baseW.toInt()));
        } else if (baseH.isValid()) {
            w->setFixedHeight(height);
        }

        const QVariant styleKind = w->property("_uiButtonStyle");
        if (styleKind.isValid()) {
            if (auto *button = qobject_cast<QPushButton *>(w))
                applyButtonStyle(button, styleKind.toInt());
        }
    }

    // Second pass for buttons: the stylesheet changes padding and font, so the
    // width has to be computed after it is applied. Never go below the label's
    // natural width.
    for (QWidget *w : widgets) {
        auto *button = qobject_cast<QPushButton *>(w);
        if (!button || !w->property("_uiButtonStyle").isValid())
            continue;
        const QVariant baseW = w->property("_uiBaseW");
        if (!baseW.isValid())
            continue;
        button->ensurePolished();
        const int natural = button->sizeHint().width();
        button->setFixedWidth(qMax(px(baseW.toInt()), natural));
    }

    for (QWidget *w : widgets) {
        if (QLayout *layout = w->layout())
            applyLayoutTree(layout);
    }

    QEvent changeEvent(UiScaleChangeEvent);
    for (QWidget *w : widgets) {
        QCoreApplication::sendEvent(w, &changeEvent);
        w->update();
    }
}
} // namespace UiTheme

// ---------------------------------------------------------------------------
// CardWidget
// ---------------------------------------------------------------------------

CardWidget::CardWidget(QWidget *parent)
    : QWidget(parent)
{
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
}

void CardWidget::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    const qreal radius = UiTheme::pxF(8.0);
    p.setBrush(Color::CardBg);
    p.setPen(QPen(Color::CardBorder, 1.0));
    p.drawRoundedRect(r, radius, radius);
}

// ---------------------------------------------------------------------------
// ToggleSwitch
// ---------------------------------------------------------------------------

ToggleSwitch::ToggleSwitch(QWidget *parent)
    : QAbstractButton(parent)
{
    setCheckable(true);
    UiTheme::setResponsiveSize(this, 48, 24);
    setCursor(Qt::PointingHandCursor);
    setFocusPolicy(Qt::TabFocus);
    setAttribute(Qt::WA_Hover, true);

    m_animation = new QPropertyAnimation(this, "knobPos", this);
    m_animation->setDuration(140);
    m_animation->setEasingCurve(QEasingCurve::OutCubic);

    connect(this, &QAbstractButton::toggled, this, [this](bool checked) {
        if (!m_animation)
            return;
        // Avoid an animation when the state is initialized programmatically.
        if (!isVisible()) {
            m_animation->stop();
            m_knobPos = checked ? 1.0 : 0.0;
            update();
            return;
        }
        m_animation->stop();
        m_animation->setStartValue(m_knobPos);
        m_animation->setEndValue(checked ? 1.0 : 0.0);
        m_animation->start();
    });
}

void ToggleSwitch::setCheckedImmediately(bool checked)
{
    const QSignalBlocker blocker(this);
    m_animation->stop();
    setChecked(checked);
    setKnobPos(checked ? 1.0 : 0.0);
}

void ToggleSwitch::setKnobPos(qreal pos)
{
    m_knobPos = qBound(0.0, pos, 1.0);
    update();
}

void ToggleSwitch::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    const qreal s = UiTheme::scale();
    const QRectF trackRect(0.0, 0.0, width(), height());
    const QColor trackColor = isChecked() ? QColor("#3f454a") : QColor("#35393d");
    p.setPen(Qt::NoPen);
    p.setBrush(underMouse() ? trackColor.lighter(108) : trackColor);
    p.drawRoundedRect(trackRect, height() / 2.0, height() / 2.0);

    if (hasFocus()) {
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(QColor(105, 143, 184, 170), 1.0));
        p.drawRoundedRect(trackRect.adjusted(0.5, 0.5, -0.5, -0.5),
                          height() / 2.0, height() / 2.0);
    }

    const qreal knobDiameter = 18.0 * s;
    const qreal knobCenterX = 12.0 * s + m_knobPos * (width() - 24.0 * s);
    const QRectF knobRect(knobCenterX - knobDiameter / 2.0,
                          (height() - knobDiameter) / 2.0,
                          knobDiameter, knobDiameter);

    // Subtle drop shadow below the knob.
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0, 0, 0, 55));
    p.drawEllipse(knobRect.translated(0.0, 1.0 * s));

    const QColor offKnob("#8b9298");
    const QColor onKnob("#f5f6f7");
    const qreal mix = m_knobPos;
    const QColor knobColor(
        qRound(offKnob.red() + (onKnob.red() - offKnob.red()) * mix),
        qRound(offKnob.green() + (onKnob.green() - offKnob.green()) * mix),
        qRound(offKnob.blue() + (onKnob.blue() - offKnob.blue()) * mix));
    p.setBrush(knobColor);
    p.setPen(Qt::NoPen);
    p.drawEllipse(knobRect);
}

// ---------------------------------------------------------------------------
// SmartSlider
// ---------------------------------------------------------------------------

SmartSlider::SmartSlider(QWidget *parent)
    : QWidget(parent)
{
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    UiTheme::setResponsiveHeight(this, 28);
    setCursor(Qt::PointingHandCursor);
    setFocusPolicy(Qt::StrongFocus);
    setAttribute(Qt::WA_Hover, true);
}

void SmartSlider::setRange(int minimum, int maximum)
{
    if (maximum < minimum)
        maximum = minimum;
    m_min = minimum;
    m_max = maximum;
    setValue(m_value);
    update();
}

void SmartSlider::setSingleStep(int step)
{
    m_step = qMax(1, step);
    setValue(m_value);
}

int SmartSlider::snapped(int raw) const
{
    const int clamped = qBound(m_min, raw, m_max);
    const int relative = clamped - m_min;
    const int steps = qRound(static_cast<double>(relative) / m_step);
    return qBound(m_min, m_min + steps * m_step, m_max);
}

void SmartSlider::setValue(int value)
{
    const int next = snapped(value);
    if (next == m_value)
        return;
    m_value = next;
    update();
    emit valueChanged(m_value);
}

QRectF SmartSlider::handleRect() const
{
    const qreal s = UiTheme::scale();
    const qreal left = width() * 0.10;
    const qreal right = width() - 8.0 * s;
    const qreal norm = (m_max > m_min)
        ? static_cast<qreal>(m_value - m_min) / static_cast<qreal>(m_max - m_min)
        : 0.0;
    const qreal cx = left + norm * qMax<qreal>(0.0, right - left);
    const qreal cy = height() / 2.0;
    const qreal radius = 8.0 * s;
    return QRectF(cx - radius, cy - radius, radius * 2.0, radius * 2.0);
}

void SmartSlider::updateFromX(qreal x)
{
    const qreal s = UiTheme::scale();
    const qreal left = width() * 0.10;
    const qreal right = width() - 8.0 * s;
    const qreal span = qMax<qreal>(1.0, right - left);
    const qreal norm = qBound(0.0, (x - left) / span, 1.0);
    const int raw = m_min + qRound(norm * (m_max - m_min));
    setValue(raw);
}

void SmartSlider::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    const qreal s = UiTheme::scale();
    const qreal cy = height() / 2.0;
    const qreal grooveHeight = 3.0 * s;
    const qreal grooveRadius = 1.5 * s;
    const QRectF groove(0.0, cy - grooveHeight / 2.0, width(), grooveHeight);
    p.setPen(Qt::NoPen);
    p.setBrush(Color::Track);
    p.drawRoundedRect(groove, grooveRadius, grooveRadius);

    const QRectF handle = handleRect();
    const qreal cx = handle.center().x();
    if (cx > 0.0) {
        const QRectF active(0.0, cy - grooveHeight / 2.0, cx, grooveHeight);
        p.setBrush(Color::TrackActive);
        p.drawRoundedRect(active, grooveRadius, grooveRadius);
    }

    if (hasFocus()) {
        const qreal focusPad = 2.5 * s;
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(QColor(105, 143, 184, 150), 1.0));
        p.drawEllipse(handle.adjusted(-focusPad, -focusPad, focusPad, focusPad));
    }

    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0, 0, 0, 60));
    p.drawEllipse(handle.translated(0.0, 1.0 * s));

    p.setPen(QPen(QColor("#ffffff"), 0.8));
    p.setBrush(underMouse() ? QColor("#ffffff") : QColor("#f4f5f6"));
    p.drawEllipse(handle);
}

void SmartSlider::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton) {
        m_dragging = true;
        setFocus(Qt::MouseFocusReason);
        updateFromX(eventPos(event).x());
        event->accept();
        return;
    }
    QWidget::mousePressEvent(event);
}

void SmartSlider::mouseMoveEvent(QMouseEvent *event)
{
    if (m_dragging && (event->buttons() & Qt::LeftButton)) {
        updateFromX(eventPos(event).x());
        event->accept();
        return;
    }
    QWidget::mouseMoveEvent(event);
}

void SmartSlider::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton) {
        m_dragging = false;
        updateFromX(eventPos(event).x());
        event->accept();
        return;
    }
    QWidget::mouseReleaseEvent(event);
}

void SmartSlider::wheelEvent(QWheelEvent *event)
{
    const int delta = event->angleDelta().y();
    if (delta == 0) {
        event->ignore();
        return;
    }
    setValue(m_value + (delta > 0 ? m_step : -m_step));
    event->accept();
}

void SmartSlider::keyPressEvent(QKeyEvent *event)
{
    switch (event->key()) {
    case Qt::Key_Left:
    case Qt::Key_Down:
        setValue(m_value - m_step);
        event->accept();
        return;
    case Qt::Key_Right:
    case Qt::Key_Up:
        setValue(m_value + m_step);
        event->accept();
        return;
    case Qt::Key_PageDown:
        setValue(m_value - m_step * 5);
        event->accept();
        return;
    case Qt::Key_PageUp:
        setValue(m_value + m_step * 5);
        event->accept();
        return;
    case Qt::Key_Home:
        setValue(m_min);
        event->accept();
        return;
    case Qt::Key_End:
        setValue(m_max);
        event->accept();
        return;
    default:
        break;
    }
    QWidget::keyPressEvent(event);
}

// ---------------------------------------------------------------------------
// StyledComboBox
// ---------------------------------------------------------------------------

StyledComboBox::StyledComboBox(QWidget *parent)
    : QComboBox(parent)
{
    setCursor(Qt::PointingHandCursor);
    setFocusPolicy(Qt::StrongFocus);
    UiTheme::setResponsiveHeight(this, 37);
    UiTheme::setFontSpec(this, 14, QFont::Normal);
    auto *list = new QListView(this);
    list->setSpacing(0);
    setView(list);
    updatePopupStyle();
}

void StyledComboBox::setEmptyText(const QString &text)
{
    m_emptyText = text;
    update();
}

void StyledComboBox::updatePopupStyle()
{
    const int itemHeight = UiTheme::px(32);
    const int itemPadding = UiTheme::px(10);
    const int padding = UiTheme::px(4);
    const int radius = UiTheme::px(6);
    setStyleSheet(QStringLiteral(
        "QComboBox QAbstractItemView {"
        "  background-color: #1e2022;"
        "  border: 1px solid #3a3d40;"
        "  border-radius: %4px;"
        "  color: #e2e5e8;"
        "  outline: 0;"
        "  padding: %3px;"
        "  selection-background-color: #3b3f43;"
        "  selection-color: #ffffff;"
        "}"
        "QComboBox QAbstractItemView::item {"
        "  min-height: %1px;"
        "  padding-left: %2px;"
        "  color: #e2e5e8;"
        "}")
            .arg(itemHeight).arg(itemPadding).arg(padding).arg(radius));

    if (auto *view = qobject_cast<QListView *>(this->view()))
        view->setFont(UiTheme::makeFont(15));
}

bool StyledComboBox::event(QEvent *event)
{
    if (event && event->type() == UiScaleChangeEvent) {
        updatePopupStyle();
        update();
        return true;
    }
    return QComboBox::event(event);
}

void StyledComboBox::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    const qreal s = UiTheme::scale();
    const QRectF field = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    p.setBrush(Color::ComboBg);
    const QColor border = hasFocus() ? QColor("#4f5459")
                         : underMouse() ? QColor("#494e53")
                                        : Color::ComboBorder;
    p.setPen(QPen(border, 1.0));
    p.drawRoundedRect(field, 7.0 * s, 7.0 * s);

    const qreal textLeft = 14.0 * s;
    const qreal chevronZone = 48.0 * s;
    const QFontMetricsF fm(font());
    const bool empty = count() == 0;
    const QString label = empty ? m_emptyText : currentText();
    const QString elided = fm.elidedText(label, Qt::ElideRight, width() - chevronZone);
    p.setFont(font());
    p.setPen(empty ? QColor("#858b90") : Color::AccentText);
    p.drawText(QRectF(textLeft, 0.0, width() - chevronZone, height()),
               Qt::AlignLeft | Qt::AlignVCenter, elided);

    if (empty) {
        // No items to open: leaving the chevron off makes the field read as a
        // status message instead of a working selector.
        return;
    }

    // Thin chevron on the right side.
    const qreal cx = width() - 22.0 * s;
    const qreal cy = height() / 2.0;
    const qreal halfW = 5.0 * s;
    const qreal halfH = 2.5 * s;
    QPainterPath chevron;
    chevron.moveTo(cx - halfW, cy - halfH);
    chevron.lineTo(cx, cy + halfH);
    chevron.lineTo(cx + halfW, cy - halfH);
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(QColor("#adb3b9"), qMax(1.0, 1.7 * s), Qt::SolidLine,
                  Qt::RoundCap, Qt::RoundJoin));
    p.drawPath(chevron);
}

// ---------------------------------------------------------------------------
// TitleBarButton
// ---------------------------------------------------------------------------

TitleBarButton::TitleBarButton(Kind kind, QWidget *parent)
    : QAbstractButton(parent)
    , m_kind(kind)
{
    UiTheme::setResponsiveSize(this, 40, 40);
    setCursor(Qt::PointingHandCursor);
    setFocusPolicy(Qt::NoFocus);
    setAttribute(Qt::WA_Hover, true);
}

void TitleBarButton::setRestoreIcon(bool restore)
{
    if (m_restore == restore)
        return;
    m_restore = restore;
    update();
}

void TitleBarButton::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    const qreal s = UiTheme::scale();
    const qreal radius = 4.0 * s;
    if (underMouse() || isDown()) {
        if (m_kind == Close) {
            p.setPen(Qt::NoPen);
            p.setBrush(isDown() ? QColor("#a32318") : QColor("#c42b1c"));
            p.drawRoundedRect(QRectF(rect()), radius, radius);
        } else {
            p.setPen(Qt::NoPen);
            p.setBrush(isDown() ? QColor("#3a3e42") : QColor("#2e3134"));
            p.drawRoundedRect(QRectF(rect()), radius, radius);
        }
    }

    const QPointF c(width() / 2.0, height() / 2.0);
    const QColor penColor = (m_kind == Close && (underMouse() || isDown()))
        ? QColor("#ffffff")
        : QColor("#c8ccd0");
    p.setPen(QPen(penColor, qMax(1.0, 1.5 * s), Qt::SolidLine,
                  Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(Qt::NoBrush);

    if (m_kind == Minimize) {
        p.drawLine(QPointF(c.x() - 5.0 * s, c.y()), QPointF(c.x() + 5.0 * s, c.y()));
        return;
    }

    if (m_kind == Close) {
        p.drawLine(QPointF(c.x() - 5.0 * s, c.y() - 5.0 * s),
                   QPointF(c.x() + 5.0 * s, c.y() + 5.0 * s));
        p.drawLine(QPointF(c.x() - 5.0 * s, c.y() + 5.0 * s),
                   QPointF(c.x() + 5.0 * s, c.y() - 5.0 * s));
        return;
    }

    if (!m_restore) {
        p.drawRoundedRect(QRectF(c.x() - 4.5 * s, c.y() - 4.5 * s, 9.0 * s, 9.0 * s),
                          1.0 * s, 1.0 * s);
    } else {
        p.drawRoundedRect(QRectF(c.x() - 4.0 * s, c.y() - 2.0 * s, 7.0 * s, 7.0 * s),
                          1.0 * s, 1.0 * s);
        QPainterPath back;
        back.moveTo(c.x() - 1.5 * s, c.y() - 2.0 * s);
        back.lineTo(c.x() - 1.5 * s, c.y() - 4.0 * s);
        back.lineTo(c.x() + 4.0 * s, c.y() - 4.0 * s);
        back.lineTo(c.x() + 4.0 * s, c.y() + 1.5 * s);
        back.lineTo(c.x() + 2.0 * s, c.y() + 1.5 * s);
        p.drawPath(back);
    }
}

// ---------------------------------------------------------------------------
// TitleBar
// ---------------------------------------------------------------------------

TitleBar::TitleBar(QWidget *parent)
    : QWidget(parent)
{
    UiTheme::setResponsiveHeight(this, 56);
    auto *layout = new QHBoxLayout(this);
    UiTheme::setResponsiveMargins(layout, 20, 0, 10, 0);
    layout->setSpacing(0);

    m_title = new QLabel(QStringLiteral("Attack Shark R1"), this);
    m_title->setObjectName(QStringLiteral("titleLabel"));
    UiTheme::setFontSpec(m_title, 16, QFont::DemiBold);
    m_title->setStyleSheet(QStringLiteral("color: #f1f3f4; background: transparent;"));
    m_title->setAttribute(Qt::WA_TransparentForMouseEvents, true);

    m_status = new QLabel(QString(), this);
    m_status->setObjectName(QStringLiteral("titleStatusLabel"));
    UiTheme::setFontSpec(m_status, 13, QFont::Normal);
    m_status->setStyleSheet(QStringLiteral("color: %1; background: transparent;")
                                .arg(UiTheme::secondaryTextColor()));
    m_status->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    m_status->setVisible(false);

    m_battery = new QLabel(QStringLiteral("Battery Info unavailable"), this);
    m_battery->setObjectName(QStringLiteral("batteryLabel"));
    UiTheme::setFontSpec(m_battery, 14, 500);
    UiTheme::setResponsiveHeight(m_battery, 26);
    m_battery->setAlignment(Qt::AlignCenter);
    updateBatteryStyle();
    m_battery->setAttribute(Qt::WA_TransparentForMouseEvents, true);

    auto *separator = new QFrame(this);
    UiTheme::setResponsiveSize(separator, 1, 28);
    separator->setStyleSheet(QStringLiteral("background-color: #2c2f32; border: none;"));
    separator->setAttribute(Qt::WA_TransparentForMouseEvents, true);

    m_minButton = new TitleBarButton(TitleBarButton::Minimize, this);
    m_maxButton = new TitleBarButton(TitleBarButton::Maximize, this);
    m_closeButton = new TitleBarButton(TitleBarButton::Close, this);

    layout->addWidget(m_title, 0, Qt::AlignVCenter);
    UiTheme::addGap(layout, 14, true, this);
    layout->addWidget(m_status, 0, Qt::AlignVCenter);
    layout->addStretch(1);
    layout->addWidget(m_battery, 0, Qt::AlignVCenter);
    UiTheme::addGap(layout, 25, true, this);
    layout->addWidget(separator, 0, Qt::AlignVCenter);
    UiTheme::addGap(layout, 7, true, this);
    layout->addWidget(m_minButton, 0, Qt::AlignVCenter);
    UiTheme::addGap(layout, 8, true, this);
    layout->addWidget(m_maxButton, 0, Qt::AlignVCenter);
    UiTheme::addGap(layout, 8, true, this);
    layout->addWidget(m_closeButton, 0, Qt::AlignVCenter);

    connect(m_minButton, &QAbstractButton::clicked, this, &TitleBar::minimizeRequested);
    connect(m_maxButton, &QAbstractButton::clicked, this, &TitleBar::maximizeRequested);
    connect(m_closeButton, &QAbstractButton::clicked, this, &TitleBar::closeRequested);
}

void TitleBar::updateBatteryStyle()
{
    if (!m_battery)
        return;
    m_battery->setStyleSheet(QStringLiteral(
        "QLabel { background-color: #2b2e31; color: #8b9298; border-radius: %1px; "
        "padding: 0px %2px; }")
            .arg(UiTheme::px(5)).arg(UiTheme::px(10)));
}

bool TitleBar::event(QEvent *event)
{
    if (event && event->type() == UiScaleChangeEvent) {
        updateBatteryStyle();
        update();
        return true;
    }
    return QWidget::event(event);
}

void TitleBar::setBatteryText(const QString &text)
{
    if (m_battery->text() == text)
        return;
    m_battery->setText(text);
    m_battery->updateGeometry();
}

void TitleBar::setBatteryTooltip(const QString &tooltip)
{
    m_battery->setToolTip(tooltip);
}

void TitleBar::setStatusText(const QString &text)
{
    if (!m_status)
        return;
    m_status->setText(text);
    m_status->setVisible(!text.isEmpty());
    m_status->updateGeometry();
}

QString TitleBar::statusText() const
{
    return m_status ? m_status->text() : QString();
}

void TitleBar::setMaximized(bool maximized)
{
    m_maximized = maximized;
    m_maxButton->setRestoreIcon(maximized);
    update();
}

void TitleBar::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    const qreal s = UiTheme::scale();
    QPainterPath path;
    const qreal r = m_maximized ? 0.0 : 8.0 * s;
    path.moveTo(0.0, height());
    path.lineTo(0.0, r);
    path.quadTo(0.0, 0.0, r, 0.0);
    path.lineTo(width() - r, 0.0);
    path.quadTo(width(), 0.0, width(), r);
    path.lineTo(width(), height());
    path.closeSubpath();

    p.setPen(Qt::NoPen);
    p.setBrush(Color::TitleBg);
    p.drawPath(path);

    p.setPen(QPen(QColor("#2b2e31"), 1.0));
    p.drawLine(QPointF(0.0, height() - 0.5), QPointF(width(), height() - 0.5));
}

void TitleBar::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton) {
        if (QWindow *handle = window()->windowHandle()) {
            if (handle->startSystemMove()) {
                event->accept();
                return;
            }
        }
        m_dragging = true;
        m_dragOffset = eventGlobalPos(event).toPoint() - window()->frameGeometry().topLeft();
        event->accept();
        return;
    }
    QWidget::mousePressEvent(event);
}

void TitleBar::mouseMoveEvent(QMouseEvent *event)
{
    if (m_dragging && (event->buttons() & Qt::LeftButton)) {
        window()->move(eventGlobalPos(event).toPoint() - m_dragOffset);
        event->accept();
        return;
    }
    QWidget::mouseMoveEvent(event);
}

void TitleBar::mouseReleaseEvent(QMouseEvent *event)
{
    m_dragging = false;
    QWidget::mouseReleaseEvent(event);
}

void TitleBar::mouseDoubleClickEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton) {
        emit maximizeRequested();
        event->accept();
        return;
    }
    QWidget::mouseDoubleClickEvent(event);
}

// ---------------------------------------------------------------------------
// NavButton
// ---------------------------------------------------------------------------

NavButton::NavButton(IconKind icon, const QString &text, QWidget *parent)
    : QAbstractButton(parent)
    , m_icon(icon)
{
    setText(text);
    setCheckable(true);
    UiTheme::setResponsiveHeight(this, 48);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setCursor(Qt::PointingHandCursor);
    setFocusPolicy(Qt::TabFocus);
    setAttribute(Qt::WA_Hover, true);
}

void NavButton::focusInEvent(QFocusEvent *event)
{
    QAbstractButton::focusInEvent(event);
    m_keyboardFocus = event->reason() == Qt::TabFocusReason
                      || event->reason() == Qt::BacktabFocusReason
                      || event->reason() == Qt::ShortcutFocusReason;
    update();
}

void NavButton::focusOutEvent(QFocusEvent *event)
{
    QAbstractButton::focusOutEvent(event);
    m_keyboardFocus = false;
    update();
}

void NavButton::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    const qreal s = UiTheme::scale();
    const qreal radius = 8.0 * s;
    if (isChecked()) {
        p.setPen(Qt::NoPen);
        p.setBrush(QColor("#363a3d"));
        p.drawRoundedRect(QRectF(rect()), radius, radius);
    } else if (underMouse()) {
        p.setPen(Qt::NoPen);
        p.setBrush(QColor("#24272a"));
        p.drawRoundedRect(QRectF(rect()), radius, radius);
    }

    if (hasFocus() && m_keyboardFocus) {
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(QColor(170, 177, 183, 160), 1.0));
        p.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), radius, radius);
    }

    const QColor iconColor = isChecked() ? QColor("#e6e9eb") : QColor("#b3bac0");
    const qreal iconSize = 24.0 * s;
    paintIcon(p, QRectF(13.0 * s, (height() - iconSize) / 2.0, iconSize, iconSize), iconColor);

    p.setFont(UiTheme::makeFont(16, isChecked() ? 500 : 400));
    p.setPen(isChecked() ? QColor("#f1f3f4") : QColor("#e3e6e9"));
    p.drawText(QRectF(48.0 * s, 0.0, width() - 56.0 * s, height()),
               Qt::AlignLeft | Qt::AlignVCenter, text());
}

void NavButton::paintIcon(QPainter &p, const QRectF &rect, const QColor &color) const
{
    p.save();
    p.translate(rect.topLeft());
    if (rect.width() > 0.0 && rect.height() > 0.0)
        p.scale(rect.width() / 24.0, rect.height() / 24.0);
    QPen pen(color, 1.7, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);

    if (m_icon == Pulse) {
        QPainterPath path;
        path.moveTo(1.5, 12.0);
        path.lineTo(6.0, 12.0);
        path.lineTo(9.0, 4.5);
        path.lineTo(12.5, 19.0);
        path.lineTo(15.5, 9.5);
        path.lineTo(18.0, 12.0);
        path.lineTo(22.5, 12.0);
        p.drawPath(path);
    } else if (m_icon == Bulb) {
        QPainterPath bulb;
        bulb.moveTo(9.2, 16.3);
        bulb.lineTo(9.2, 14.6);
        bulb.cubicTo(9.2, 13.3, 5.7, 12.4, 5.7, 9.6);
        bulb.cubicTo(5.7, 6.2, 8.4, 3.6, 12.0, 3.6);
        bulb.cubicTo(15.6, 3.6, 18.3, 6.2, 18.3, 9.6);
        bulb.cubicTo(18.3, 12.4, 14.8, 13.3, 14.8, 14.6);
        bulb.lineTo(14.8, 16.3);
        p.drawPath(bulb);
        p.drawLine(QPointF(10.2, 19.2), QPointF(13.8, 19.2));
        p.drawLine(QPointF(11.1, 21.4), QPointF(12.9, 21.4));
    } else {
        p.save();
        p.translate(12.0, 12.0);
        p.setPen(QPen(color, 2.3, Qt::SolidLine, Qt::RoundCap));
        for (int i = 0; i < 8; ++i) {
            const qreal angle = qDegreesToRadians(i * 45.0 + 22.5);
            p.drawLine(QPointF(qCos(angle) * 6.5, qSin(angle) * 6.5),
                       QPointF(qCos(angle) * 8.8, qSin(angle) * 8.8));
        }
        p.setPen(QPen(color, 1.7));
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(QPointF(0.0, 0.0), 6.4, 6.4);
        p.drawEllipse(QPointF(0.0, 0.0), 2.6, 2.6);
        p.restore();
    }
    p.restore();
}

// ---------------------------------------------------------------------------
// IconButton (refresh)
// ---------------------------------------------------------------------------

IconButton::IconButton(QWidget *parent)
    : QAbstractButton(parent)
{
    UiTheme::setResponsiveSize(this, 39, 39);
    setCursor(Qt::PointingHandCursor);
    setFocusPolicy(Qt::TabFocus);
    setAttribute(Qt::WA_Hover, true);
    setToolTip(QStringLiteral("Refresh devices"));
}

void IconButton::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    const qreal s = UiTheme::scale();
    const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    QColor bg("#1c1e20");
    QColor border("#3a3d40");
    if (isDown()) {
        bg = QColor("#2e3236");
        border = QColor("#555b60");
    } else if (underMouse()) {
        bg = QColor("#25282b");
        border = QColor("#4b5055");
    }
    p.setPen(QPen(border, 1.0));
    p.setBrush(bg);
    p.drawRoundedRect(r, 7.0 * s, 7.0 * s);

    if (hasFocus()) {
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(QColor(105, 143, 184, 170), 1.0));
        p.drawRoundedRect(r.adjusted(1.0, 1.0, -1.0, -1.0), 6.0 * s, 6.0 * s);
    }

    p.save();
    p.translate(width() / 2.0, height() / 2.0);
    p.scale(s, s);
    const qreal radius = 6.0;
    const QRectF arcRect(-radius, -radius, radius * 2.0, radius * 2.0);
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(QColor("#c3c9ce"), 1.6, Qt::SolidLine, Qt::RoundCap));

    QPainterPath arcs;
    arcs.arcMoveTo(arcRect, 40.0);
    arcs.arcTo(arcRect, 40.0, 115.0);
    arcs.arcMoveTo(arcRect, 220.0);
    arcs.arcTo(arcRect, 220.0, 115.0);
    p.drawPath(arcs);

    auto drawHead = [&](qreal angleDeg) {
        const qreal a = qDegreesToRadians(angleDeg);
        const QPointF tip(radius * qCos(a), -radius * qSin(a));
        const QPointF dir(-qSin(a), -qCos(a));
        const QPointF normal(-dir.y(), dir.x());
        p.drawLine(tip, tip - dir * 3.4 + normal * 2.4);
        p.drawLine(tip, tip - dir * 3.4 - normal * 2.4);
    };
    drawHead(155.0);
    drawHead(335.0);
    p.restore();
}

// ---------------------------------------------------------------------------
// StepArrows
// ---------------------------------------------------------------------------

StepArrows::StepArrows(QWidget *parent)
    : QWidget(parent)
{
    UiTheme::setResponsiveSize(this, 16, 34);
    setCursor(Qt::PointingHandCursor);
    setMouseTracking(true);
    setAttribute(Qt::WA_Hover, true);
}

void StepArrows::setSelectedStyle(bool selected)
{
    m_selected = selected;
    update();
}

void StepArrows::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    const qreal s = UiTheme::scale();
    const QColor baseColor = m_selected ? QColor("#aeb5bb") : QColor("#858c92");
    const qreal cx = width() / 2.0;
    const qreal upY = height() * 0.28;
    const qreal downY = height() * 0.72;
    const qreal dx = 4.0 * s;
    const qreal dy = 2.0 * s;
    const qreal penWidth = qMax(1.0, 1.6 * s);

    QPainterPath up;
    up.moveTo(cx - dx, upY + dy);
    up.lineTo(cx, upY - dy);
    up.lineTo(cx + dx, upY + dy);
    QPainterPath down;
    down.moveTo(cx - dx, downY - dy);
    down.lineTo(cx, downY + dy);
    down.lineTo(cx + dx, downY - dy);

    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(m_hoverUp ? QColor("#ffffff") : baseColor, penWidth,
                  Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.drawPath(up);
    p.setPen(QPen(m_hoverDown ? QColor("#ffffff") : baseColor, penWidth,
                  Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.drawPath(down);
}

void StepArrows::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton)
        event->accept();
    else
        QWidget::mousePressEvent(event);
}

void StepArrows::mouseMoveEvent(QMouseEvent *event)
{
    const qreal y = eventPos(event).y();
    const bool up = y < height() / 2.0;
    if (m_hoverUp != up || m_hoverDown == up) {
        m_hoverUp = up;
        m_hoverDown = !up;
        update();
    }
    QWidget::mouseMoveEvent(event);
}

void StepArrows::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton) {
        const qreal y = eventPos(event).y();
        if (rect().contains(eventPos(event).toPoint())) {
            if (y < height() / 2.0)
                emit stepUp();
            else
                emit stepDown();
        }
        event->accept();
        return;
    }
    QWidget::mouseReleaseEvent(event);
}

void StepArrows::leaveEvent(QEvent *event)
{
    m_hoverUp = false;
    m_hoverDown = false;
    update();
    QWidget::leaveEvent(event);
}

// ---------------------------------------------------------------------------
// DpiSpinBox and DpiStageRow
// ---------------------------------------------------------------------------

DpiSpinBox::DpiSpinBox(QWidget *parent)
    : QSpinBox(parent)
{
    setRange(50, 22000);
    setSingleStep(50);
    setSuffix(QStringLiteral(" DPI"));
    setToolTip(QStringLiteral("Steps: 50 DPI up to 10000, 100 up to 20000, then 200. "
                              "Values round down. Click the stage label to select it, then Apply."));
    setFrame(false);
    setButtonSymbols(QAbstractSpinBox::NoButtons);
    setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    setAccelerated(true);
    setKeyboardTracking(false);
    UiTheme::setResponsiveHeight(this, 34);
    setFocusPolicy(Qt::StrongFocus);
    UiTheme::setFontSpec(this, 16, QFont::Normal);
}

void DpiSpinBox::setValue(int value)
{
    QSpinBox::setValue(r1::core::snapDpiToSupportedGrid(value));
}

int DpiSpinBox::valueFromText(const QString &text) const
{
    QString digits;
    for (const QChar ch : text) {
        if (ch.isDigit())
            digits.append(ch);
        else if (!digits.isEmpty())
            break;
    }
    bool ok = false;
    const int parsed = digits.toInt(&ok);
    return ok ? r1::core::snapDpiToSupportedGrid(parsed) : minimum();
}

QValidator::State DpiSpinBox::validate(QString &text, int &) const
{
    QString digits = text;
    if (digits.endsWith(suffix()))
        digits.chop(suffix().size());
    digits = digits.trimmed();
    if (digits.isEmpty())
        return QValidator::Intermediate;
    for (const auto ch : digits) {
        if (ch < QLatin1Char('0') || ch > QLatin1Char('9'))
            return QValidator::Invalid;
    }
    bool ok = false;
    const int parsed = digits.toInt(&ok);
    if (!ok || parsed > maximum())
        return QValidator::Invalid;
    return parsed < minimum() ? QValidator::Intermediate : QValidator::Acceptable;
}

void DpiSpinBox::stepBy(int steps)
{
    // Downward steps use the interval below the current boundary.
    int current = r1::core::snapDpiToSupportedGrid(value());
    for (int i = 0; i < qAbs(steps); ++i) {
        if (steps > 0) {
            current += r1::core::dpiStepAbove(current);
        } else {
            current -= r1::core::dpiStepAbove(current - 1);
        }
    }
    setValue(current);
}

DpiStageRow::DpiStageRow(int index, QWidget *parent)
    : QWidget(parent)
    , m_index(index)
{
    UiTheme::setResponsiveHeight(this, 38);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setCursor(Qt::PointingHandCursor);

    auto *layout = new QHBoxLayout(this);
    UiTheme::setResponsiveMargins(layout, 40, 0, 8, 0);
    layout->setSpacing(0);

    m_label = new QLabel(QStringLiteral("Stage %1:").arg(index + 1), this);
    UiTheme::setFontSpec(m_label, 16, QFont::Normal);
    m_label->setAttribute(Qt::WA_TransparentForMouseEvents, true);

    m_spin = new DpiSpinBox(this);
    m_arrows = new StepArrows(this);

    layout->addWidget(m_label, 0, Qt::AlignVCenter);
    UiTheme::addGap(layout, 6, true, this);
    layout->addWidget(m_spin, 1, Qt::AlignVCenter);
    UiTheme::addGap(layout, 2, true, this);
    layout->addWidget(m_arrows, 0, Qt::AlignVCenter);

    connect(m_spin, QOverload<int>::of(&QSpinBox::valueChanged),
            this, [this](int value) { emit dpiChanged(m_index, value); });
    connect(m_arrows, &StepArrows::stepUp, this, [this]() { m_spin->stepUp(); });
    connect(m_arrows, &StepArrows::stepDown, this, [this]() { m_spin->stepDown(); });

    updateColors();
}

int DpiStageRow::value() const
{
    return m_spin->value();
}

void DpiStageRow::setValue(int value)
{
    m_spin->setValue(value);
}

void DpiStageRow::setSelected(bool selected)
{
    if (m_selected == selected)
        return;
    m_selected = selected;
    updateColors();
    update();
}

void DpiStageRow::updateColors()
{
    // Unselected stage labels used #7f868c, which is below 4.5:1 on the card
    // background (#1e2022); secondaryTextColor() reaches 5.64:1 there.
    const QString labelColor = m_selected ? QStringLiteral("#b8bfc5") : UiTheme::secondaryTextColor();
    const QString valueColor = m_selected ? QStringLiteral("#f3f4f5") : QStringLiteral("#c5cbd0");
    m_label->setStyleSheet(QStringLiteral("color: %1; background: transparent;").arg(labelColor));
    m_spin->setStyleSheet(QStringLiteral(
        "QSpinBox { background: transparent; border: none; color: %1; "
        "font-family: '%2'; font-size: %3px; padding: 0px %4px 0px 0px; margin: 0px; "
        "selection-background-color: #3b6ea5; selection-color: #ffffff; }")
            .arg(valueColor)
            .arg(UiTheme::interfaceFontFamily())
            .arg(UiTheme::px(16))
            .arg(UiTheme::px(2)));
    m_arrows->setSelectedStyle(m_selected);
}

bool DpiStageRow::event(QEvent *event)
{
    if (event && event->type() == UiScaleChangeEvent) {
        updateColors();
        update();
        return true;
    }
    return QWidget::event(event);
}

void DpiStageRow::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    const qreal s = UiTheme::scale();
    const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    p.setBrush(m_selected ? QColor("#212426") : QColor("#1e2022"));
    p.setPen(QPen(m_selected ? QColor("#dadddf") : QColor("#303336"),
                  m_selected ? 1.2 : 1.0));
    p.drawRoundedRect(r, 8.0 * s, 8.0 * s);

    // Radio indicator.
    const QPointF center(21.0 * s, height() / 2.0);
    const qreal outerR = 6.4 * s;
    const qreal innerR = 3.2 * s;
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(m_selected ? QColor("#f0f2f3") : QColor("#6d747a"),
                  m_selected ? 1.8 : 1.6));
    p.drawEllipse(center, outerR, outerR);
    if (m_selected) {
        p.setPen(Qt::NoPen);
        p.setBrush(QColor("#f0f2f3"));
        p.drawEllipse(center, innerR, innerR);
    }
}

void DpiStageRow::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton) {
        emit selected(m_index);
        event->accept();
        return;
    }
    QWidget::mousePressEvent(event);
}

// ---------------------------------------------------------------------------
// SidebarWidget and PageWidget
// ---------------------------------------------------------------------------

SidebarWidget::SidebarWidget(QWidget *parent)
    : QWidget(parent)
{
    UiTheme::setResponsiveWidth(this, 268);
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding);
}

void SidebarWidget::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    const qreal radius = UiTheme::pxF(8.0);
    QPainterPath path;
    const qreal w = width();
    const qreal h = height();
    path.moveTo(0.0, 0.0);
    path.lineTo(w, 0.0);
    path.lineTo(w, h);
    path.lineTo(radius, h);
    path.quadTo(0.0, h, 0.0, h - radius);
    path.closeSubpath();

    p.setPen(Qt::NoPen);
    p.setBrush(Color::SidebarBg);
    p.drawPath(path);

    p.setPen(QPen(Color::Divider, 1.0));
    p.drawLine(QPointF(w - 0.5, 0.0), QPointF(w - 0.5, h));
}

PageWidget::PageWidget(QWidget *parent)
    : QWidget(parent)
{
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
}

void PageWidget::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    const qreal radius = UiTheme::pxF(8.0);
    QPainterPath path;
    const qreal w = width();
    const qreal h = height();
    path.moveTo(0.0, 0.0);
    path.lineTo(w, 0.0);
    path.lineTo(w, h - radius);
    path.quadTo(w, h, w - radius, h);
    path.lineTo(0.0, h);
    path.closeSubpath();

    p.setPen(Qt::NoPen);
    p.setBrush(Color::WindowBg);
    p.drawPath(path);
}

// ---------------------------------------------------------------------------
// ResizeGrip
// ---------------------------------------------------------------------------

ResizeGrip::ResizeGrip(Qt::Edges edges, Qt::CursorShape cursor, QWidget *parent)
    : QWidget(parent)
    , m_edges(edges)
{
    setCursor(cursor);
    setAttribute(Qt::WA_TranslucentBackground, true);
    setStyleSheet(QStringLiteral("background: transparent;"));
}

void ResizeGrip::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton) {
        if (QWindow *handle = window()->windowHandle())
            handle->startSystemResize(m_edges);
        event->accept();
        return;
    }
    QWidget::mousePressEvent(event);
}
