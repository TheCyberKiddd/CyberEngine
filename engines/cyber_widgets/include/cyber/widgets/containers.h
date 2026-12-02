#pragma once

#include <cyber/memory/dynamic_array.h>
#include <cyber/memory/string.h>
#include <cyber/widgets/callback.h>
#include <cyber/widgets/controls.h>
#include <cyber/widgets/icons.h>
#include <cyber/widgets/widget.h>

namespace cyber::widgets
{

// A collapsible panel with a header (Blender's properties panels). Expanding
// and collapsing is animated; content is clipped while the panel moves.
class Panel final : public Widget
{
public:
    Panel(Context& context, memory::StringView title, bool open = true) noexcept;

    // The panel's content column. Add rows to it.
    [[nodiscard]] Stack& Content() noexcept
    {
        return *m_content;
    }

    void SetOpen(bool open, bool animate = true) noexcept;
    [[nodiscard]] bool IsOpen() const noexcept
    {
        return m_open;
    }

    [[nodiscard]] f32 PreferredHeight(f32 width) noexcept override;
    void Paint(DrawList& list) noexcept override;
    bool OnEvent(const Event& event) noexcept override;
    bool Tick(f64 deltaSeconds) noexcept override;
    [[nodiscard]] Widget* HitTest(Vec2 point) noexcept override;

protected:
    void OnArrange() noexcept override;

private:
    [[nodiscard]] Rect HeaderRect() const noexcept;
    [[nodiscard]] f32 OpenFraction() const noexcept;

    memory::String m_title;
    Stack* m_content = nullptr;
    bool m_open;
    bool m_pressedHeader = false;
    f32 m_openAmount;
    Smoothed m_headerHover;
};

// A vertically scrolling viewport for one content widget, with smooth wheel
// scrolling and an overlay scrollbar that can be dragged.
class ScrollView final : public Widget
{
public:
    explicit ScrollView(Context& context) noexcept;

    // Takes ownership of `content`, destroying any previous content.
    void SetContent(Widget* content) noexcept;
    [[nodiscard]] Widget* Content() const noexcept
    {
        return m_content;
    }

    void SetBackground(Color color) noexcept
    {
        m_background = color;
    }

    [[nodiscard]] f32 ScrollOffset() const noexcept
    {
        return m_scroll;
    }

    void ScrollTo(f32 offset, bool animate) noexcept;

    void Paint(DrawList& list) noexcept override;
    bool OnEvent(const Event& event) noexcept override;
    bool Tick(f64 deltaSeconds) noexcept override;
    [[nodiscard]] Widget* HitTest(Vec2 point) noexcept override;

protected:
    void OnArrange() noexcept override;

private:
    [[nodiscard]] f32 MaxScroll() const noexcept;
    [[nodiscard]] Rect ThumbRect() const noexcept;
    [[nodiscard]] Rect TrackRect() const noexcept;

    void ShowScrollbar(bool show) noexcept;

    Widget* m_content = nullptr;
    Color m_background{0, 0, 0, 0};
    f32 m_scroll = 0.0f;
    f32 m_target = 0.0f;
    f32 m_contentHeight = 0.0f;
    bool m_draggingThumb = false;
    f32 m_dragOffset = 0.0f;
    // Overlay scrollbar fades in while the pointer is over the view.
    Smoothed m_barOpacity;
};

struct TreeNode
{
    memory::String label;
    Icon icon = Icon::None;
    Color iconColor{};
    u64 id = 0;
    i32 depth = 0;
    bool hasChildren = false;
    bool selected = false;
    bool active = false;

    explicit TreeNode(memory::Allocator& allocator) noexcept : label(allocator) {}
};

// A hierarchical list (Blender's outliner rows): disclosure triangles,
// icons, alternating rows, hover and selection highlights. Nodes are added in
// depth-first order; expansion state survives rebuilds because it is keyed by id.
class TreeView final : public Widget
{
public:
    explicit TreeView(Context& context) noexcept;
    ~TreeView() override;

    void ClearNodes() noexcept;
    void AddNode(memory::StringView label, Icon icon, Color iconColor, i32 depth, u64 id, bool selected,
                 bool active) noexcept;

    // Called with the node id and the modifiers held when a row is clicked.
    void SetOnSelect(Callback<u64, Modifiers> callback) noexcept
    {
        m_onSelect = callback;
    }

    void SetExpanded(u64 id, bool expanded) noexcept;
    [[nodiscard]] bool IsExpanded(u64 id) const noexcept;
    [[nodiscard]] usize VisibleRowCount() const noexcept
    {
        return m_visible.Size();
    }

    [[nodiscard]] f32 PreferredHeight(f32 width) noexcept override;
    void Paint(DrawList& list) noexcept override;
    bool OnEvent(const Event& event) noexcept override;
    bool Tick(f64 deltaSeconds) noexcept override;

protected:
    void OnArrange() noexcept override;

private:
    void RebuildVisible() noexcept;
    [[nodiscard]] i32 ActiveRow() const noexcept;
    [[nodiscard]] i32 RowAt(Vec2 point) const noexcept;
    [[nodiscard]] f32 RowHeight() const noexcept;
    [[nodiscard]] Rect DisclosureRect(usize row) const noexcept;

    memory::DynamicArray<TreeNode*> m_nodes;
    memory::DynamicArray<u32> m_visible;
    memory::DynamicArray<u64> m_collapsed;
    Callback<u64, Modifiers> m_onSelect;
    i32 m_hoverRow = -1;
    // The selection pill glides between rows; hover fades in per row.
    Smoothed m_highlightY;
    Smoothed m_highlightAlpha;
    Smoothed m_hoverAlpha;
    bool m_highlightPlaced = false;
};

// Workspace tabs with rounded top corners (top bar).
class TabBar final : public Widget
{
public:
    explicit TabBar(Context& context) noexcept;
    ~TabBar() override;

    void AddTab(memory::StringView title) noexcept;
    void SetActive(usize index) noexcept;
    [[nodiscard]] usize Active() const noexcept
    {
        return m_active;
    }

    void SetOnChanged(Callback<usize> callback) noexcept
    {
        m_onChanged = callback;
    }

    [[nodiscard]] f32 PreferredWidth() noexcept override;
    void Paint(DrawList& list) noexcept override;
    bool OnEvent(const Event& event) noexcept override;
    bool Tick(f64 deltaSeconds) noexcept override;

protected:
    void OnArrange() noexcept override;

private:
    [[nodiscard]] Rect TabRect(usize index) noexcept;
    [[nodiscard]] i32 TabAt(Vec2 point) noexcept;

    memory::DynamicArray<memory::String*> m_titles;
    usize m_active = 0;
    i32 m_hover = -1;
    Callback<usize> m_onChanged;
    // The active pill slides between tabs.
    Smoothed m_pillX;
    Smoothed m_pillW;
    bool m_pillPlaced = false;
};

// A vertical strip of icon tabs (the Properties editor's context tabs).
class VerticalTabs final : public Widget
{
public:
    explicit VerticalTabs(Context& context) noexcept;
    ~VerticalTabs() override;

    void AddTab(Icon icon, Color color, memory::StringView tooltip) noexcept;
    void SetActive(usize index) noexcept;
    [[nodiscard]] usize Active() const noexcept
    {
        return m_active;
    }

    void SetOnChanged(Callback<usize> callback) noexcept
    {
        m_onChanged = callback;
    }

    void Paint(DrawList& list) noexcept override;
    bool OnEvent(const Event& event) noexcept override;
    [[nodiscard]] memory::StringView TooltipText() const noexcept override;
    bool Tick(f64 deltaSeconds) noexcept override;

protected:
    void OnArrange() noexcept override;

private:
    struct Tab
    {
        Icon icon;
        Color color;
        memory::String tooltip;

        Tab(Icon tabIcon, Color tabColor, memory::Allocator& allocator, memory::StringView text) noexcept
            : icon(tabIcon), color(tabColor), tooltip(allocator, text)
        {
        }
    };

    [[nodiscard]] Rect TabRect(usize index) const noexcept;
    [[nodiscard]] i32 TabAt(Vec2 point) const noexcept;

    memory::DynamicArray<Tab*> m_tabs;
    usize m_active = 0;
    i32 m_hover = -1;
    Callback<usize> m_onChanged;
    Smoothed m_pillY;
    Smoothed m_hoverAlpha;
    bool m_pillPlaced = false;
};

}  // namespace cyber::widgets
