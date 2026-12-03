#include "appearance.hpp"

#include "ui_colors.hpp"

#include <QApplication>
#include <QColor>
#include <QGuiApplication>
#include <QPainter>
#include <QPen>
#include <QProxyStyle>
#include <QSettings>
#include <QStyle>
#include <QStyleHints>
#include <QStyleOption>
#include <QStyleOptionViewItem>

#include <algorithm>

namespace openvlsi {
namespace {

// Closes the tab with the same restrained X that the lucide icon set uses,
// tinted from the active palette instead of the style's stock cross.
class OpenVLSIStyle : public QProxyStyle {
  public:
    explicit OpenVLSIStyle(const QString &baseKey) : QProxyStyle(baseKey) {}

    void drawPrimitive(PrimitiveElement element, const QStyleOption *option, QPainter *painter,
                       const QWidget *widget) const override {
        if (element == PE_PanelItemViewItem) {
            if (const auto *viewItem = qstyleoption_cast<const QStyleOptionViewItem *>(option);
                viewItem && (viewItem->state & State_Selected)) {
                auto selected = *viewItem;
                const auto selection = mutedSelectionColor();
                selected.palette.setColor(QPalette::Active, QPalette::Highlight, selection);
                selected.palette.setColor(QPalette::Inactive, QPalette::Highlight, selection);
                QProxyStyle::drawPrimitive(element, &selected, painter, widget);
                return;
            }
        }
        if (element != PE_IndicatorTabClose) {
            QProxyStyle::drawPrimitive(element, option, painter, widget);
            return;
        }
        if (!option || !painter)
            return;
        const auto color = uiColor((option->state & State_MouseOver) ? UiColor::Text1 : UiColor::Text2);
        const auto side = std::min(option->rect.width(), option->rect.height());
        const auto inset = std::max(3, side / 4);
        const auto rect = option->rect.adjusted(inset, inset, -inset, -inset);
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing, true);
        QPen pen(color);
        pen.setWidthF(1.3);
        pen.setCapStyle(Qt::RoundCap);
        painter->setPen(pen);
        painter->drawLine(rect.topLeft(), rect.bottomRight());
        painter->drawLine(rect.topRight(), rect.bottomLeft());
        painter->restore();
    }
};

constexpr auto kAppearanceKey = "appearance/mode";

QPalette lightPalette() { return QApplication::style()->standardPalette(); }

QPalette darkPalette() {
    // OpenVLSI brand palette taken from the logo: accent red, neutral gray,
    // and near-black ink. The ink anchors the window and canvas background,
    // the gray marks borders, hover states, and selected tabs, and the red
    // marks selection and links. Fusion derives its chrome (toolbars, tab
    // bars, buttons) from QPalette::Button and lightens it, so the button
    // surface is a shade of the ink rather than the gray itself; otherwise
    // those areas read as light gray instead of the brand's dark chrome.
    auto palette = lightPalette();
    const QColor accent(QStringLiteral("#ff002b"));
    const QColor gray(QStringLiteral("#4d4d4d"));
    const QColor ink(QStringLiteral("#1a1a1a"));
    const QColor surface(QStringLiteral("#262626"));
    const QColor text(QStringLiteral("#f2f2f2"));
    const QColor disabled(QStringLiteral("#8a8a8a"));

    palette.setColor(QPalette::Window, ink);
    palette.setColor(QPalette::WindowText, text);
    palette.setColor(QPalette::Base, ink);
    palette.setColor(QPalette::AlternateBase, QColor(QStringLiteral("#242424")));
    palette.setColor(QPalette::ToolTipBase, ink);
    palette.setColor(QPalette::ToolTipText, text);
    palette.setColor(QPalette::PlaceholderText, QColor(QStringLiteral("#9a9a9a")));
    palette.setColor(QPalette::Text, text);
    palette.setColor(QPalette::Button, surface);
    palette.setColor(QPalette::ButtonText, text);
    palette.setColor(QPalette::BrightText, QColor(QStringLiteral("#ffffff")));
    palette.setColor(QPalette::Light, gray);
    palette.setColor(QPalette::Midlight, gray);
    palette.setColor(QPalette::Mid, gray);
    palette.setColor(QPalette::Dark, QColor(QStringLiteral("#0f0f0f")));
    palette.setColor(QPalette::Shadow, QColor(QStringLiteral("#0b0b0b")));
    palette.setColor(QPalette::Highlight, accent);
    palette.setColor(QPalette::HighlightedText, QColor(QStringLiteral("#ffffff")));
    palette.setColor(QPalette::Link, accent);
    palette.setColor(QPalette::LinkVisited, QColor(QStringLiteral("#ff6680")));
#if QT_VERSION >= QT_VERSION_CHECK(6, 6, 0)
    palette.setColor(QPalette::Accent, accent);
#endif
    palette.setColor(QPalette::Disabled, QPalette::WindowText, disabled);
    palette.setColor(QPalette::Disabled, QPalette::Text, disabled);
    palette.setColor(QPalette::Disabled, QPalette::ButtonText, disabled);
    palette.setColor(QPalette::Disabled, QPalette::HighlightedText, disabled);
    palette.setColor(QPalette::Disabled, QPalette::Highlight, QColor(QStringLiteral("#5c5c5c")));
    return palette;
}

QPalette systemPalette() {
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    return QGuiApplication::styleHints()->colorScheme() == Qt::ColorScheme::Dark ? darkPalette() : lightPalette();
#else
    const auto current = QGuiApplication::palette();
    return current.color(QPalette::Window).lightness() < 128 ? darkPalette() : lightPalette();
#endif
}

} // namespace

QStyle *createAppStyle() { return new OpenVLSIStyle(QStringLiteral("Fusion")); }

AppearanceMode loadAppearanceMode() {
    QSettings settings;
    const auto value = settings.value(QString::fromLatin1(kAppearanceKey), QStringLiteral("system")).toString();
    if (value.compare(QStringLiteral("light"), Qt::CaseInsensitive) == 0)
        return AppearanceMode::Light;
    if (value.compare(QStringLiteral("dark"), Qt::CaseInsensitive) == 0)
        return AppearanceMode::Dark;
    return AppearanceMode::System;
}

void saveAppearanceMode(AppearanceMode mode) {
    QSettings settings;
    settings.setValue(QString::fromLatin1(kAppearanceKey), appearanceModeName(mode));
}

QString appearanceModeName(AppearanceMode mode) {
    switch (mode) {
    case AppearanceMode::Light:
        return QStringLiteral("light");
    case AppearanceMode::Dark:
        return QStringLiteral("dark");
    case AppearanceMode::System:
        break;
    }
    return QStringLiteral("system");
}

QPalette appearancePalette(AppearanceMode mode) {
    switch (mode) {
    case AppearanceMode::Light:
        return lightPalette();
    case AppearanceMode::Dark:
        return darkPalette();
    case AppearanceMode::System:
        return systemPalette();
    }
    return lightPalette();
}

void applyAppearance(AppearanceMode mode) {
    if (!qApp)
        return;
    qApp->setPalette(appearancePalette(mode));
}

} // namespace openvlsi
