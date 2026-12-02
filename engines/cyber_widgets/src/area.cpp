#include <cyber/widgets/area.h>
#include <cyber/widgets/context.h>

#include <algorithm>
#include <cmath>

namespace cyber::widgets
{

// ---------------------------------------------------------------------------
// AreaSplit
// ---------------------------------------------------------------------------

AreaSplit::AreaSplit(Context& context, Orientation orientation, f32 ratio) noexcept
    : Widget(context), m_orientation(orientation), m_ratio(std::clamp(ratio, 0.0f, 1.0f))
{
    m_animateHover = true;
}

void AreaSplit::SetChildren(Widget* first, Widget* second) noexcept
{
    DestroyChildren();
    AddChild(first);
    AddChild(second);
}

void AreaSplit::SetRatio(f32 ratio) noexcept
{
    m_ratio = std::clamp(ratio, 0.0f, 1.0f);
    RequestRedraw();
}

void AreaSplit::SetMinimumSize(f32 logicalFirst, f32 logicalSecond) noexcept
{
    m_minFirst = logicalFirst;
    m_minSecond = logicalSecond;
}

void AreaSplit::OnArrange() noexcept
{
    if (m_children.Size() < 2)
    {
        Widget::OnArrange();
        return;
    }
    const f32 gap = m_context.Px(m_context.Metrics().areaGap);
    const bool horizontal = m_orientation == Orientation::Horizontal;
    const f32 extent = (horizontal ? m_bounds.w : m_bounds.h) - gap;
    f32 first = std::round(extent * m_ratio);
    const f32 minFirst = m_context.Px(m_minFirst);
    const f32 minSecond = m_context.Px(m_minSecond);
    if (extent > minFirst + minSecond)
    {
        first = std::clamp(first, minFirst, extent - minSecond);
    }
    const f32 second = std::max(0.0f, extent - first);
    if (horizontal)
    {
        m_children[0]->Arrange(Rect{m_bounds.x, m_bounds.y, first, m_bounds.h});
        m_children[1]->Arrange(Rect{m_bounds.x + first + gap, m_bounds.y, second, m_bounds.h});
    }
    else
    {
        m_children[0]->Arrange(Rect{m_bounds.x, m_bounds.y, m_bounds.w, first});
        m_children[1]->Arrange(Rect{m_bounds.x, m_bounds.y + first + gap, m_bounds.w, second});
    }
}

Rect AreaSplit::GapRect() const noexcept
{
    if (m_children.Size() < 2)
    {
        return Rect{};
    }
    const Rect& a = m_children[0]->Bounds();
    const Rect& b = m_children[1]->Bounds();
    if (m_orientation == Orientation::Horizontal)
    {
        return Rect{a.Right(), m_bounds.y, b.x - a.Right(), m_bounds.h};
    }
    return Rect{m_bounds.x, a.Bottom(), m_bounds.w, b.y - a.Bottom()};
}

Widget* AreaSplit::HitTest(Vec2 point) noexcept
{
    if (!m_visible || !m_bounds.Contains(point))
    {
        return nullptr;
    }
    if (GrabRect().Contains(point))
    {
        return this;
    }
    return Widget::HitTest(point);
}

Rect AreaSplit::GrabRect() const noexcept
{
    // The grab zone extends a few pixels into both areas so thin gaps stay easy
    // to catch at any DPI.
    const f32 grab = m_context.Px(3.0f);
    const Rect gap = GapRect();
    return m_orientation == Orientation::Horizontal ? gap.Inset(-grab, 0.0f, -grab, 0.0f)
                                                    : gap.Inset(0.0f, -grab, 0.0f, -grab);
}

CursorShape AreaSplit::CursorAt(Vec2 point) const noexcept
{
    (void)point;
    return m_orientation == Orientation::Horizontal ? CursorShape::ResizeHorizontal : CursorShape::ResizeVertical;
}

bool AreaSplit::OnEvent(const Event& event) noexcept
{
    switch (event.type)
    {
    case EventType::MouseDown:
        // Presses inside the areas that their content ignored bubble up here;
        // only a press on the gap itself starts a resize.
        if (event.button == MouseButton::Left && GrabRect().Contains(event.position))
        {
            m_dragging = true;
            return true;
        }
        return false;
    case EventType::MouseMove:
        if (m_dragging)
        {
            const f32 gap = m_context.Px(m_context.Metrics().areaGap);
            const bool horizontal = m_orientation == Orientation::Horizontal;
            const f32 extent = (horizontal ? m_bounds.w : m_bounds.h) - gap;
            if (extent > 0.0f)
            {
                const f32 position = horizontal ? event.position.x - m_bounds.x : event.position.y - m_bounds.y;
                SetRatio((position - gap * 0.5f) / extent);
            }
            return true;
        }
        return false;
    case EventType::MouseUp:
        if (m_dragging)
        {
            m_dragging = false;
            return true;
        }
        return false;
    default:
        return false;
    }
}

void AreaSplit::Paint(DrawList& list) noexcept
{
    const ThemeColors& colors = m_context.Colors();
    const Rect gap = GapRect();
    list.FillRect(gap, colors.windowGap);
    PaintChildren(list);
    const f32 glow = m_dragging ? 1.0f : HoverAmount();
    if (glow > 0.0f && colors.splitterHover.a > 0)
    {
        const f32 thickness = std::max(2.0f, m_context.Px(2.0f));
        const f32 margin = m_context.Px(14.0f);
        Rect seam = m_orientation == Orientation::Horizontal
                        ? Rect{gap.x + (gap.w - thickness) * 0.5f, gap.y + margin, thickness, gap.h - margin * 2.0f}
                        : Rect{gap.x + margin, gap.y + (gap.h - thickness) * 0.5f, gap.w - margin * 2.0f, thickness};
        list.FillRoundRect(seam, CornerRadii::All(thickness * 0.5f),
                           colors.splitterHover.WithAlpha(static_cast<u8>(static_cast<f32>(colors.splitterHover.a) * glow)));
    }
}

// ---------------------------------------------------------------------------
// Area
// ---------------------------------------------------------------------------

Area::Area(Context& context) noexcept : Widget(context)
{
    m_hitTestSelf = false;
    ResetHeader();
}

void Area::ResetHeader() noexcept
{
    if (m_header != nullptr)
    {
        DestroyChild(m_header);
        m_header = nullptr;
    }
    m_header = m_context.Create<Row>(2.0f, 6.0f);
    AddChild(m_header);
}

void Area::SetContent(Widget* content) noexcept
{
    if (m_content != nullptr)
    {
        DestroyChild(m_content);
    }
    m_content = content;
    if (m_content != nullptr)
    {
        AddChild(m_content);
    }
}

void Area::OnArrange() noexcept
{
    const f32 headerHeight = m_context.Px(m_context.Metrics().headerHeight);
    if (m_header != nullptr)
    {
        m_header->Arrange(Rect{m_bounds.x, m_bounds.y, m_bounds.w, headerHeight});
    }
    if (m_content != nullptr)
    {
        m_content->Arrange(Rect{m_bounds.x, m_bounds.y + headerHeight, m_bounds.w,
                                std::max(0.0f, m_bounds.h - headerHeight)});
    }
}

void Area::Paint(DrawList& list) noexcept
{
    const ThemeColors& colors = m_context.Colors();
    const f32 headerHeight = m_context.Px(m_context.Metrics().headerHeight);
    const CornerRadii radii = CornerRadii::All(m_context.Px(m_context.Metrics().areaRadius));
    list.PushClip(m_bounds);
    list.FillRect(Rect{m_bounds.x, m_bounds.y, m_bounds.w, headerHeight}, colors.areaHeader);
    if (m_content != nullptr)
    {
        list.PushClip(m_content->Bounds());
        m_content->Paint(list);
        list.PopClip();
    }
    list.FillRect(Rect{m_bounds.x, m_bounds.y + headerHeight - 1.0f, m_bounds.w, 1.0f}, colors.areaOutline);
    if (m_header != nullptr)
    {
        m_header->Paint(list);
    }
    list.FillRoundRectInverse(m_bounds, radii, colors.windowGap);
    list.StrokeRoundRect(m_bounds, radii, 1.0f, colors.areaOutline);
    list.PopClip();
}

}  // namespace cyber::widgets
