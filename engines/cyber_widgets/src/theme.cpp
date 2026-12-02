#include <cyber/widgets/theme.h>

namespace cyber::widgets
{
namespace
{

constexpr Color H(u32 rgb, u8 alpha = 255) noexcept
{
    return Color::Hex(rgb, alpha);
}

}  // namespace

Theme Theme::Ember() noexcept
{
    Theme theme{};
    ThemeColors& c = theme.colors;
    c.windowGap = H(0x111115);
    c.topBar = H(0x15151A);
    c.statusBar = H(0x15151A);
    c.areaHeader = H(0x1F1F26);
    c.areaOutline = H(0xFFFFFF, 10);

    c.text = H(0xEEEAE6);
    c.textDim = H(0x9B968F);
    c.textDisabled = H(0x5F5B57);
    c.textOnAccent = H(0xFFFFFF);

    c.accent = H(0xF26A1F);
    c.accentHover = H(0xFF7D36);
    c.accentSoft = H(0xF26A1F, 46);
    c.rowSelected = H(0xF26A1F, 40);
    c.rowActive = H(0xF26A1F, 64);
    c.rowHover = H(0xFFFFFF, 11);
    c.textSelection = H(0xF26A1F, 110);
    c.caret = H(0xFF8A45);
    c.focusRing = H(0xF26A1F, 170);

    c.viewportTop = H(0x121217);
    c.viewportBottom = H(0x0A0A0D);
    c.outlinerBackground = H(0x1A1A20);
    c.outlinerRowAlternate = H(0x1A1A20);
    c.propertiesBackground = H(0x1A1A20);
    c.propertiesTabStrip = H(0x16161B);

    c.panelBackground = H(0x23232B);
    c.panelHeader = H(0x23232B);
    c.panelHeaderHover = H(0x292932);
    c.panelHighlight = H(0xFFFFFF, 9);
    c.shadow = H(0x000000, 110);

    c.fieldBackground = H(0x2D2D36);
    c.fieldHover = H(0x373741);
    c.fieldEditing = H(0x131317);
    c.fieldOutline = H(0xFFFFFF, 12);
    c.fieldLabel = H(0xA59F98);
    c.textFieldBackground = H(0x141418);
    c.textFieldHover = H(0x18181E);
    c.buttonBackground = H(0x2D2D36);
    c.buttonHover = H(0x373741);
    c.buttonPressed = H(0xF26A1F);
    c.headerButtonHover = H(0xFFFFFF, 16);
    c.checkboxBackground = H(0x2D2D36);
    c.checkboxHover = H(0x373741);
    c.checkMark = H(0xFFFFFF);

    c.menuBackground = H(0x1C1C23, 250);
    c.menuOutline = H(0xFFFFFF, 18);
    c.menuItemHover = H(0xF26A1F);
    c.menuSeparator = H(0xFFFFFF, 14);
    c.tooltipBackground = H(0x1C1C23, 250);
    c.tooltipOutline = H(0xFFFFFF, 18);

    c.tabInactive = H(0x000000, 0);
    c.tabHover = H(0xFFFFFF, 12);
    c.tabActive = H(0x272730);
    c.tabText = H(0x9B968F);
    c.tabTextActive = H(0xFFFFFF);
    c.tabIndicator = H(0xF26A1F);

    c.scrollbar = H(0xFFFFFF, 40);
    c.scrollbarHover = H(0xFFFFFF, 90);
    c.splitterHover = H(0xF26A1F, 150);

    c.iconObject = H(0xF26A1F);
    c.iconCamera = H(0x9DB6DA);
    c.iconLight = H(0xF6C453);
    c.iconCollection = H(0xD8D2CC);
    c.iconScene = H(0xB9B3AD);
    c.iconHitbox = H(0x3FC8FF);

    ThemeMetrics& m = theme.metrics;
    m.fontSize = 13.0f;
    m.smallFontSize = 12.0f;
    m.topBarHeight = 38.0f;
    m.statusBarHeight = 26.0f;
    m.headerHeight = 32.0f;
    m.areaGap = 5.0f;
    m.areaRadius = 10.0f;
    m.widgetHeight = 22.0f;
    m.widgetRadius = 6.0f;
    m.widgetSpacing = 2.0f;
    m.rowSpacing = 7.0f;
    m.panelRadius = 9.0f;
    m.panelHeaderHeight = 32.0f;
    m.panelPadding = 10.0f;
    m.panelSpacing = 8.0f;
    m.labelColumn = 0.38f;
    m.treeRowHeight = 24.0f;
    m.treeIndent = 18.0f;
    m.propertiesTabWidth = 38.0f;
    m.menuItemHeight = 26.0f;
    m.menuPadding = 5.0f;
    m.menuRadius = 9.0f;
    m.tabRadius = 8.0f;
    m.scrollbarWidth = 5.0f;
    m.iconSize = 16.0f;
    m.iconStroke = 1.5f;
    m.dragThreshold = 3.0f;
    m.shadowSize = 14.0f;
    return theme;
}

Theme Theme::Classic() noexcept
{
    Theme theme{};
    ThemeColors& c = theme.colors;
    c.windowGap = H(0x161616);
    c.topBar = H(0x181818);
    c.statusBar = H(0x181818);
    c.areaHeader = H(0x303030);
    c.areaOutline = H(0x000000, 0);

    c.text = H(0xE6E6E6);
    c.textDim = H(0x9E9E9E);
    c.textDisabled = H(0x6B6B6B);
    c.textOnAccent = H(0xFFFFFF);

    c.accent = H(0x4772B3);
    c.accentHover = H(0x5680C2);
    c.accentSoft = H(0x4772B3, 70);
    c.rowSelected = H(0x334D80);
    c.rowActive = H(0x3F5F99);
    c.rowHover = H(0xFFFFFF, 12);
    c.textSelection = H(0x4772B3, 160);
    c.caret = H(0x71A8FF);
    c.focusRing = H(0x4772B3, 150);

    c.viewportTop = H(0x0B0B0B);
    c.viewportBottom = H(0x0B0B0B);
    c.outlinerBackground = H(0x282828);
    c.outlinerRowAlternate = H(0x2B2B2B);
    c.propertiesBackground = H(0x2B2B2B);
    c.propertiesTabStrip = H(0x1F1F1F);

    c.panelBackground = H(0x383838);
    c.panelHeader = H(0x383838);
    c.panelHeaderHover = H(0x3F3F3F);
    c.panelHighlight = H(0xFFFFFF, 0);
    c.shadow = H(0x000000, 0);

    c.fieldBackground = H(0x545454);
    c.fieldHover = H(0x656565);
    c.fieldEditing = H(0x1D1D1D);
    c.fieldOutline = H(0x000000, 40);
    c.fieldLabel = H(0xBDBDBD);
    c.textFieldBackground = H(0x1D1D1D);
    c.textFieldHover = H(0x242424);
    c.buttonBackground = H(0x545454);
    c.buttonHover = H(0x656565);
    c.buttonPressed = H(0x4772B3);
    c.headerButtonHover = H(0xFFFFFF, 22);
    c.checkboxBackground = H(0x545454);
    c.checkboxHover = H(0x656565);
    c.checkMark = H(0xFFFFFF);

    c.menuBackground = H(0x181818, 245);
    c.menuOutline = H(0x2E2E2E);
    c.menuItemHover = H(0x4772B3);
    c.menuSeparator = H(0x2E2E2E);
    c.tooltipBackground = H(0x181818, 245);
    c.tooltipOutline = H(0x2E2E2E);

    c.tabInactive = H(0x1D1D1D);
    c.tabHover = H(0x262626);
    c.tabActive = H(0x303030);
    c.tabText = H(0xA6A6A6);
    c.tabTextActive = H(0xFFFFFF);
    c.tabIndicator = H(0x4772B3, 0);

    c.scrollbar = H(0x808080, 90);
    c.scrollbarHover = H(0xA0A0A0, 150);
    c.splitterHover = H(0x000000, 0);

    c.iconObject = H(0xEDA35A);
    c.iconCamera = H(0xB5B5B5);
    c.iconLight = H(0xF2D16B);
    c.iconCollection = H(0xE6E6E6);
    c.iconScene = H(0xB5B5B5);
    c.iconHitbox = H(0x3FC8FF);

    ThemeMetrics& m = theme.metrics;
    m.fontSize = 13.0f;
    m.smallFontSize = 12.0f;
    m.topBarHeight = 28.0f;
    m.statusBarHeight = 24.0f;
    m.headerHeight = 28.0f;
    m.areaGap = 2.0f;
    m.areaRadius = 6.0f;
    m.widgetHeight = 20.0f;
    m.widgetRadius = 4.0f;
    m.widgetSpacing = 2.0f;
    m.rowSpacing = 6.0f;
    m.panelRadius = 5.0f;
    m.panelHeaderHeight = 26.0f;
    m.panelPadding = 8.0f;
    m.panelSpacing = 4.0f;
    m.labelColumn = 0.40f;
    m.treeRowHeight = 20.0f;
    m.treeIndent = 18.0f;
    m.propertiesTabWidth = 30.0f;
    m.menuItemHeight = 22.0f;
    m.menuPadding = 4.0f;
    m.menuRadius = 5.0f;
    m.tabRadius = 5.0f;
    m.scrollbarWidth = 5.0f;
    m.iconSize = 16.0f;
    m.iconStroke = 1.4f;
    m.dragThreshold = 3.0f;
    m.shadowSize = 0.0f;
    return theme;
}

Theme Theme::Lerp(const Theme& from, const Theme& to, f32 t) noexcept
{
    static_assert(sizeof(ThemeColors) % sizeof(Color) == 0, "ThemeColors must contain only Color fields");
    static_assert(sizeof(ThemeMetrics) % sizeof(f32) == 0, "ThemeMetrics must contain only f32 fields");

    Theme result{};
    const auto* fromColors = reinterpret_cast<const Color*>(&from.colors);
    const auto* toColors = reinterpret_cast<const Color*>(&to.colors);
    auto* outColors = reinterpret_cast<Color*>(&result.colors);
    for (usize i = 0; i < sizeof(ThemeColors) / sizeof(Color); ++i)
    {
        outColors[i] = Color::Lerp(fromColors[i], toColors[i], t);
    }
    const auto* fromMetrics = reinterpret_cast<const f32*>(&from.metrics);
    const auto* toMetrics = reinterpret_cast<const f32*>(&to.metrics);
    auto* outMetrics = reinterpret_cast<f32*>(&result.metrics);
    for (usize i = 0; i < sizeof(ThemeMetrics) / sizeof(f32); ++i)
    {
        outMetrics[i] = fromMetrics[i] + (toMetrics[i] - fromMetrics[i]) * t;
    }
    return result;
}

}  // namespace cyber::widgets
