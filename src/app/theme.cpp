#include "app/theme.h"

#include "ui/widgets.h"

#include <QApplication>
#include <QColor>
#include <QFont>
#include <QPalette>
#include <QStyleFactory>

namespace r1::app {

namespace {

// The interface relies on the Fusion style plus a custom painting layer, so
// the palette intentionally stays close to neutral dark greys. Component
// widgets paint their own surfaces and only use this palette for fallbacks.
struct PaletteSpec {
    QColor window;
    QColor text;
    QColor input;
    QColor control;
    QColor muted;
    QColor selection;
};

const PaletteSpec &darkSpec()
{
    static const PaletteSpec spec{
        QColor(30, 32, 34),
        QColor(232, 234, 237),
        QColor(24, 26, 28),
        QColor(42, 45, 48),
        QColor(142, 149, 155),
        QColor(59, 110, 165),
    };
    return spec;
}

} // namespace

void applyApplicationTheme(QApplication &application)
{
    application.setStyle(QStyleFactory::create(QStringLiteral("Fusion")));

    QFont interfaceFont(UiTheme::interfaceFontFamily());
    interfaceFont.setPixelSize(14);
    application.setFont(interfaceFont);

    const PaletteSpec &spec = darkSpec();
    QPalette palette;
    palette.setColor(QPalette::Window, spec.window);
    palette.setColor(QPalette::WindowText, spec.text);
    palette.setColor(QPalette::Base, spec.input);
    palette.setColor(QPalette::AlternateBase, spec.control);
    palette.setColor(QPalette::ToolTipBase, spec.window);
    palette.setColor(QPalette::ToolTipText, spec.text);
    palette.setColor(QPalette::Text, spec.text);
    palette.setColor(QPalette::Button, spec.control);
    palette.setColor(QPalette::ButtonText, spec.text);
    palette.setColor(QPalette::BrightText, Qt::red);
    palette.setColor(QPalette::Link, spec.selection);
    palette.setColor(QPalette::Highlight, spec.selection);
    palette.setColor(QPalette::HighlightedText, Qt::white);
    palette.setColor(QPalette::Disabled, QPalette::Text, spec.muted);
    palette.setColor(QPalette::Disabled, QPalette::ButtonText, spec.muted);
    application.setPalette(palette);
}

} // namespace r1::app
