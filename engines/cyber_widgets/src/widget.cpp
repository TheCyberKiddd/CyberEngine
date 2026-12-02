#include <cyber/widgets/context.h>
#include <cyber/widgets/widget.h>

namespace cyber::widgets
{

Widget::Widget(Context& context) noexcept : m_context(context), m_children(context.Allocator()) {}

Widget::~Widget()
{
    m_context.NotifyDestroyed(this);
    DestroyChildren();
}

bool Widget::AddChild(Widget* child) noexcept
{
    if (child == nullptr)
    {
        return false;
    }
    if (!m_children.TryPushBack(child))
    {
        m_context.Destroy(child);
        return false;
    }
    child->m_parent = this;
    RequestRedraw();
    return true;
}

void Widget::DestroyChildren() noexcept
{
    while (!m_children.Empty())
    {
        Widget* child = m_children.Back();
        m_children.PopBack();
        m_context.Destroy(child);
    }
    RequestRedraw();
}

void Widget::DestroyChild(Widget* child) noexcept
{
    for (usize i = 0; i < m_children.Size(); ++i)
    {
        if (m_children[i] == child)
        {
            for (usize j = i + 1; j < m_children.Size(); ++j)
            {
                m_children[j - 1] = m_children[j];
            }
            m_children.PopBack();
            m_context.Destroy(child);
            RequestRedraw();
            return;
        }
    }
}

bool Widget::IsAncestorOf(const Widget* widget) const noexcept
{
    for (const Widget* current = widget; current != nullptr; current = current->m_parent)
    {
        if (current == this)
        {
            return true;
        }
    }
    return false;
}

void Widget::Arrange(const Rect& bounds) noexcept
{
    m_bounds = bounds;
    OnArrange();
}

f32 Widget::PreferredHeight(f32 width) noexcept
{
    (void)width;
    return 0.0f;
}

f32 Widget::PreferredWidth() noexcept
{
    return 0.0f;
}

void Widget::OnArrange() noexcept
{
    for (usize i = 0; i < m_children.Size(); ++i)
    {
        m_children[i]->Arrange(m_bounds);
    }
}

void Widget::Paint(DrawList& list) noexcept
{
    PaintChildren(list);
}

void Widget::PaintChildren(DrawList& list) noexcept
{
    if (m_clipChildren)
    {
        list.PushClip(m_bounds);
    }
    for (usize i = 0; i < m_children.Size(); ++i)
    {
        Widget* child = m_children[i];
        if (child->m_visible && !child->m_bounds.IsEmpty())
        {
            child->Paint(list);
        }
    }
    if (m_clipChildren)
    {
        list.PopClip();
    }
}

Widget* Widget::HitTest(Vec2 point) noexcept
{
    if (!m_visible || !m_bounds.Contains(point))
    {
        return nullptr;
    }
    for (usize i = m_children.Size(); i > 0; --i)
    {
        if (Widget* hit = m_children[i - 1]->HitTest(point))
        {
            return hit;
        }
    }
    return m_hitTestSelf ? this : nullptr;
}

bool Widget::OnEvent(const Event& event) noexcept
{
    (void)event;
    return false;
}

CursorShape Widget::CursorAt(Vec2 point) const noexcept
{
    (void)point;
    return CursorShape::Arrow;
}

memory::StringView Widget::TooltipText() const noexcept
{
    return {};
}

bool Widget::WantsCaret() const noexcept
{
    return false;
}

bool Widget::Tick(f64 deltaSeconds) noexcept
{
    if (!m_animateHover)
    {
        return false;
    }
    m_hover.target = (IsHovered() || IsCaptured()) && m_enabled ? 1.0f : 0.0f;
    const bool moving = m_hover.Tick(deltaSeconds, 18.0f);
    RequestRedraw();
    return moving;
}

void Widget::NotifyHoverChanged() noexcept
{
    if (m_animateHover)
    {
        m_context.StartAnimation(this);
    }
}

void Widget::SetVisible(bool visible) noexcept
{
    if (m_visible != visible)
    {
        m_visible = visible;
        RequestRedraw();
    }
}

void Widget::SetEnabled(bool enabled) noexcept
{
    if (m_enabled != enabled)
    {
        m_enabled = enabled;
        RequestRedraw();
    }
}

bool Widget::IsHovered() const noexcept
{
    return m_context.Hovered() == this;
}

bool Widget::IsFocused() const noexcept
{
    return m_context.Focused() == this;
}

bool Widget::IsCaptured() const noexcept
{
    return m_context.Captured() == this;
}

void Widget::RequestRedrawRect(const Rect& rect) const noexcept
{
    m_context.RequestRedrawRect(rect);
}

void Widget::RequestRedraw() const noexcept
{
    m_context.RequestRedraw();
}

}  // namespace cyber::widgets
