#pragma once

#include <cyber/widgets/types.h>

namespace cyber::widgets
{

// Theme palette. Every field is a Color so the context can cross-fade between
// themes field by field; keep it that way.
struct ThemeColors
{
    // Screen
    Color windowGap;
    Color topBar;
    Color statusBar;
    Color areaHeader;
    Color areaOutline;

    // Text
    Color text;
    Color textDim;
    Color textDisabled;
    Color textOnAccent;

    // Accent and selection
    Color accent;
    Color accentHover;
    Color accentSoft;
    Color rowSelected;
    Color rowActive;
    Color rowHover;
    Color textSelection;
    Color caret;
    Color focusRing;

    // Editor backgrounds
    Color viewportTop;
    Color viewportBottom;
    Color outlinerBackground;
    Color outlinerRowAlternate;
    Color propertiesBackground;
    Color propertiesTabStrip;

    // Panels (cards)
    Color panelBackground;
    Color panelHeader;
    Color panelHeaderHover;
    Color panelHighlight;
    Color shadow;

    // Controls
    Color fieldBackground;
    Color fieldHover;
    Color fieldEditing;
    Color fieldOutline;
    Color fieldLabel;
    Color textFieldBackground;
    Color textFieldHover;
    Color buttonBackground;
    Color buttonHover;
    Color buttonPressed;
    Color headerButtonHover;
    Color checkboxBackground;
    Color checkboxHover;
    Color checkMark;

    // Popups
    Color menuBackground;
    Color menuOutline;
    Color menuItemHover;
    Color menuSeparator;
    Color tooltipBackground;
    Color tooltipOutline;

    // Tabs
    Color tabInactive;
    Color tabHover;
    Color tabActive;
    Color tabText;
    Color tabTextActive;
    Color tabIndicator;

    // Scrollbars and splitters
    Color scrollbar;
    Color scrollbarHover;
    Color splitterHover;

    // Icons
    Color iconObject;
    Color iconCamera;
    Color iconLight;
    Color iconCollection;
    Color iconScene;
    Color iconHitbox;
};

// Metrics in logical pixels at UI scale 1.0. Every field is an f32 so themes
// can morph; the context multiplies them by the current UI scale.
struct ThemeMetrics
{
    f32 fontSize;
    f32 smallFontSize;
    f32 topBarHeight;
    f32 statusBarHeight;
    f32 headerHeight;
    f32 areaGap;
    f32 areaRadius;
    f32 widgetHeight;
    f32 widgetRadius;
    f32 widgetSpacing;
    f32 rowSpacing;
    f32 panelRadius;
    f32 panelHeaderHeight;
    f32 panelPadding;
    f32 panelSpacing;
    f32 labelColumn;
    f32 treeRowHeight;
    f32 treeIndent;
    f32 propertiesTabWidth;
    f32 menuItemHeight;
    f32 menuPadding;
    f32 menuRadius;
    f32 tabRadius;
    f32 scrollbarWidth;
    f32 iconSize;
    f32 iconStroke;
    f32 dragThreshold;
    f32 shadowSize;
};

struct Theme
{
    ThemeColors colors;
    ThemeMetrics metrics;

    // "Ember": the Cyber Engine look. Soft charcoal with a cool tint (the cube
    // in the logo), the logo's orange as the single accent, generous radii and
    // spacing, and soft shadows.
    [[nodiscard]] static Theme Ember() noexcept;

    // "Classic": Blender's default dark theme, flat and dense.
    [[nodiscard]] static Theme Classic() noexcept;

    [[nodiscard]] static Theme Default() noexcept
    {
        return Ember();
    }

    // Field-by-field interpolation, used for animated theme changes.
    [[nodiscard]] static Theme Lerp(const Theme& from, const Theme& to, f32 t) noexcept;
};

}  // namespace cyber::widgets
