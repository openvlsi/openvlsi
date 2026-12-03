#pragma once

#include <QApplication>
#include <QColor>
#include <QPalette>

namespace openvlsi {

// Semantic colors derived from the active Qt palette. The application uses the
// standard Fusion style, so custom-painted canvases follow the same colors as
// the surrounding widgets without a separate theme configuration.
enum class UiColor {
    Accent1 = 0,
    Accent2,
    Accent3,
    Accent4,
    Accent5,
    Accent6,
    Background1,
    Background2,
    Surface1,
    Border1,
    Text1,
    Text2,
    TextOnAccent,
    Grid1,
    Grid2,
    Axis1,
    GridAxis,
};

inline QColor uiColor(UiColor role) {
    const auto palette = QApplication::palette();
    const auto highlight = palette.color(QPalette::Highlight);
    const bool dark = palette.color(QPalette::Window).lightness() < 128;
    const auto highlightVariant = [&](int hueOffset) {
        const int hue = highlight.hslHue();
        if (hue < 0)
            return highlight;
        return QColor::fromHsl((hue + hueOffset) % 360, highlight.hslSaturation(), highlight.lightness());
    };
    const auto blend = [](const QColor &foreground, const QColor &background, qreal amount) {
        return QColor::fromRgbF(foreground.redF() * amount + background.redF() * (1.0 - amount),
                                foreground.greenF() * amount + background.greenF() * (1.0 - amount),
                                foreground.blueF() * amount + background.blueF() * (1.0 - amount));
    };
    const auto grid1 = palette.color(QPalette::Midlight);
    // The 5-unit grid is intentionally close to the 1-unit grid; separation
    // comes primarily from line width rather than large contrast.
    const auto grid2 = blend(palette.color(dark ? QPalette::Light : QPalette::Dark), grid1, 0.25);
    // Canvas axes are nearly the same tone as the 5-unit grid and rely on
    // their slightly heavier stroke for separation.
    const auto gridAxis = blend(grid2, palette.color(QPalette::WindowText), 0.85);

    switch (role) {
    case UiColor::Accent1:
        return highlight;
    case UiColor::Accent2:
        return highlightVariant(120);
    case UiColor::Accent3:
        return highlightVariant(60);
    case UiColor::Accent4:
        return highlight;
    case UiColor::Accent5:
        return highlightVariant(180);
    case UiColor::Accent6:
        return highlightVariant(240);
    case UiColor::Background1:
    case UiColor::Background2:
        return palette.color(QPalette::Base);
    case UiColor::Surface1:
        return palette.color(QPalette::Base);
    case UiColor::Border1:
        return palette.color(QPalette::Mid);
    case UiColor::Text1:
        return palette.color(QPalette::WindowText);
    case UiColor::Text2:
        return blend(palette.color(QPalette::WindowText), palette.color(QPalette::Window), 0.55);
    case UiColor::TextOnAccent:
        return palette.color(QPalette::HighlightedText);
    case UiColor::Grid1:
        return grid1;
    case UiColor::Grid2:
        return grid2;
    case UiColor::Axis1:
        return palette.color(QPalette::WindowText);
    case UiColor::GridAxis:
        return gridAxis;
    }
    return palette.color(QPalette::WindowText);
}


// Selection fill for large rows and rails: the palette highlight with reduced
// saturation and lightness, so it reads as a tint rather than a saturated block.
inline QColor mutedSelectionColor() {
    const auto highlight = QApplication::palette().color(QPalette::Highlight);
    const int hue = highlight.hslHue();
    if (hue < 0)
        return highlight;
    return QColor::fromHsl(hue, static_cast<int>(highlight.hslSaturation() * 0.55),
                           static_cast<int>(highlight.lightness() * 0.8));
}

// Visual states shared by schematic symbols and nets. Hover stays in the same
// hue as selection so moving from hover to a click does not jump to a
// different color.
enum class ItemState {
    Inactive,
    Hover,
    Active,
    Pressed,
};

inline QColor itemStateColor(ItemState state, bool connection = false) {
    const auto accent = QApplication::palette().color(QPalette::Highlight);
    const auto inactive = connection ? uiColor(UiColor::Text2) : uiColor(UiColor::Axis1);
    const auto blend = [](const QColor &foreground, const QColor &background, qreal amount) {
        return QColor::fromRgbF(foreground.redF() * amount + background.redF() * (1.0 - amount),
                                foreground.greenF() * amount + background.greenF() * (1.0 - amount),
                                foreground.blueF() * amount + background.blueF() * (1.0 - amount));
    };
    switch (state) {
    case ItemState::Inactive:
        return inactive;
    case ItemState::Hover:
        return blend(accent, inactive, 0.8);
    case ItemState::Active:
        return accent;
    case ItemState::Pressed:
        return accent.darker(130);
    }
    return inactive;
}

// Net name labels read as annotations rather than wires or selection, so they
// get their own blue family that stays legible in both appearance modes.
inline QColor netLabelColor(ItemState state = ItemState::Inactive) {
    const bool dark = QApplication::palette().color(QPalette::Window).lightness() < 128;
    switch (state) {
    case ItemState::Inactive:
        return dark ? QColor(QStringLiteral("#6cb6ff")) : QColor(QStringLiteral("#1f6feb"));
    case ItemState::Hover:
        return dark ? QColor(QStringLiteral("#a7d4ff")) : QColor(QStringLiteral("#4a90ff"));
    case ItemState::Active:
        return dark ? QColor(QStringLiteral("#3b9cff")) : QColor(QStringLiteral("#0b5ed7"));
    case ItemState::Pressed:
        return dark ? QColor(QStringLiteral("#1f6fd0")) : QColor(QStringLiteral("#084298"));
    }
    return dark ? QColor(QStringLiteral("#6cb6ff")) : QColor(QStringLiteral("#1f6feb"));
}

} // namespace openvlsi
