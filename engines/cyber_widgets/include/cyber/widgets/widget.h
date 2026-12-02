#pragma once

#include <cyber/memory/dynamic_array.h>
#include <cyber/memory/string_view.h>
#include <cyber/widgets/animation.h>
#include <cyber/widgets/draw_list.h>
#include <cyber/widgets/event.h>
#include <cyber/widgets/types.h>

namespace cyber::widgets
{

class Context;

// Base class of every element in the retained widget tree.
//
// Ownership: a widget owns its children and destroys them with itself. Widgets
// are created and destroyed through Context::Create / Context::Destroy.
//
// Frame: the context arranges the tree (Arrange), records it into a draw list
// (Paint), and routes events to it (OnEvent). Widgets never touch the OS; they
// ask the context for focus, capture, cursors, redraws, and timers.
//
// Re-entrancy: a widget must not destroy itself or its ancestors from inside
// OnEvent. Structural changes triggered by events go through Context::Defer.
class Widget
{
public:
    explicit Widget(Context& context) noexcept;
    virtual ~Widget();

    Widget(const Widget&) = delete;
    Widget& operator=(const Widget&) = delete;

    // ---- Tree -------------------------------------------------------------
    // Takes ownership of `child`. Returns false (and destroys the child) when
    // the child cannot be stored.
    bool AddChild(Widget* child) noexcept;
    void DestroyChildren() noexcept;
    void DestroyChild(Widget* child) noexcept;

    [[nodiscard]] Widget* Parent() const noexcept
    {
        return m_parent;
    }

    [[nodiscard]] usize ChildCount() const noexcept
    {
        return m_children.Size();
    }

    [[nodiscard]] Widget* ChildAt(usize index) const noexcept
    {
        return index < m_children.Size() ? m_children[index] : nullptr;
    }

    [[nodiscard]] bool IsAncestorOf(const Widget* widget) const noexcept;

    // ---- Layout -----------------------------------------------------------
    [[nodiscard]] const Rect& Bounds() const noexcept
    {
        return m_bounds;
    }

    void Arrange(const Rect& bounds) noexcept;

    // Height wanted at `width`, for stacking containers. Zero means "fill".
    [[nodiscard]] virtual f32 PreferredHeight(f32 width) noexcept;
    // Width wanted in a horizontal row. Zero means "fill".
    [[nodiscard]] virtual f32 PreferredWidth() noexcept;

    // ---- Rendering --------------------------------------------------------
    virtual void Paint(DrawList& list) noexcept;

    // ---- Input ------------------------------------------------------------
    [[nodiscard]] virtual Widget* HitTest(Vec2 point) noexcept;
    // Returns true when the event was handled; unhandled events bubble to the
    // parent. Handling MouseDown captures the mouse until all buttons are up.
    virtual bool OnEvent(const Event& event) noexcept;
    [[nodiscard]] virtual CursorShape CursorAt(Vec2 point) const noexcept;
    [[nodiscard]] virtual memory::StringView TooltipText() const noexcept;
    // True while the widget shows a blinking caret (text editing).
    [[nodiscard]] virtual bool WantsCaret() const noexcept;

    // Advances animations. Return true to keep receiving ticks.
    virtual bool Tick(f64 deltaSeconds) noexcept;

    // ---- State ------------------------------------------------------------
    void SetVisible(bool visible) noexcept;
    [[nodiscard]] bool IsVisible() const noexcept
    {
        return m_visible;
    }

    void SetEnabled(bool enabled) noexcept;
    [[nodiscard]] bool IsEnabled() const noexcept
    {
        return m_enabled;
    }

    [[nodiscard]] bool IsHovered() const noexcept;
    [[nodiscard]] bool IsFocused() const noexcept;
    [[nodiscard]] bool IsCaptured() const noexcept;

    [[nodiscard]] Context& Ctx() const noexcept
    {
        return m_context;
    }

    // Called by the context when the pointer enters or leaves this widget.
    void NotifyHoverChanged() noexcept;

protected:
    // Positions children inside m_bounds. The default gives every child the
    // full bounds.
    virtual void OnArrange() noexcept;
    void PaintChildren(DrawList& list) noexcept;
    void RequestRedraw() const noexcept;
    // Asks for a frame that only redraws `rect` (physical pixels).
    void RequestRedrawRect(const Rect& rect) const noexcept;

    // Eased hover amount in 0..1 (hovered or captured). Maintained by
    // Widget::Tick when m_animateHover is set; overrides of Tick must call the
    // base implementation.
    [[nodiscard]] f32 HoverAmount() const noexcept
    {
        return m_hover.value;
    }

    Context& m_context;
    Widget* m_parent = nullptr;
    memory::DynamicArray<Widget*> m_children;
    Rect m_bounds{};
    bool m_visible = true;
    bool m_enabled = true;
    // When false, HitTest returns only children, never this widget.
    bool m_hitTestSelf = true;
    // When true, children are clipped to m_bounds while painting.
    bool m_clipChildren = false;
    bool m_animateHover = false;
    Smoothed m_hover;
};

}  // namespace cyber::widgets
