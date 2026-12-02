#include <cyber/widgets/containers.h>
#include <cyber/widgets/context.h>

#include <algorithm>
#include <cmath>
#include <new>

namespace cyber::widgets
{
// ---------------------------------------------------------------------------
// Panel
// ---------------------------------------------------------------------------

Panel::Panel(Context& context, memory::StringView title, bool open) noexcept
    : Widget(context), m_title(context.Allocator(), title), m_open(open), m_openAmount(open ? 1.0f : 0.0f)
{
    const ThemeMetrics& metrics = context.Metrics();
    m_content = context.Create<Stack>(metrics.rowSpacing, metrics.panelPadding);
    if (m_content != nullptr)
    {
        m_content->SetPadding(metrics.panelPadding, 2.0f, metrics.panelPadding + 2.0f, metrics.panelPadding);
        AddChild(m_content);
    }
}

Rect Panel::HeaderRect() const noexcept
{
    return Rect{m_bounds.x, m_bounds.y, m_bounds.w, m_context.Px(m_context.Metrics().panelHeaderHeight)};
}

f32 Panel::OpenFraction() const noexcept
{
    return EaseInOutCubic(m_openAmount);
}

void Panel::SetOpen(bool open, bool animate) noexcept
{
    m_open = open;
    if (animate)
    {
        m_context.StartAnimation(this);
    }
    else
    {
        m_openAmount = open ? 1.0f : 0.0f;
    }
    RequestRedraw();
}

f32 Panel::PreferredHeight(f32 width) noexcept
{
    const f32 header = m_context.Px(m_context.Metrics().panelHeaderHeight);
    const f32 fraction = OpenFraction();
    if (fraction <= 0.0f || m_content == nullptr)
    {
        return header;
    }
    return std::round(header + m_content->PreferredHeight(width) * fraction);
}

void Panel::OnArrange() noexcept
{
    if (m_content == nullptr)
    {
        return;
    }
    const Rect header = HeaderRect();
    m_content->Arrange(Rect{m_bounds.x, header.Bottom(), m_bounds.w, m_content->PreferredHeight(m_bounds.w)});
}

Widget* Panel::HitTest(Vec2 point) noexcept
{
    if (!m_visible || !m_bounds.Contains(point))
    {
        return nullptr;
    }
    if (HeaderRect().Contains(point))
    {
        return this;
    }
    if (OpenFraction() > 0.0f && m_content != nullptr)
    {
        if (Widget* hit = m_content->HitTest(point))
        {
            return hit;
        }
    }
    return this;
}

bool Panel::OnEvent(const Event& event) noexcept
{
    switch (event.type)
    {
    case EventType::MouseDown:
        if (event.button == MouseButton::Left && HeaderRect().Contains(event.position))
        {
            m_pressedHeader = true;
            return true;
        }
        return event.button == MouseButton::Left;
    case EventType::MouseUp:
        if (m_pressedHeader)
        {
            m_pressedHeader = false;
            if (HeaderRect().Contains(event.position))
            {
                SetOpen(!m_open);
            }
            return true;
        }
        return false;
    case EventType::MouseMove:
    case EventType::MouseEnter:
    case EventType::MouseLeave:
    {
        const bool overHeader = event.type != EventType::MouseLeave && HeaderRect().Contains(event.position);
        const f32 target = overHeader ? 1.0f : 0.0f;
        if (m_headerHover.target != target)
        {
            m_headerHover.target = target;
            m_context.StartAnimation(this);
        }
        return false;
    }
    default:
        return false;
    }
}

bool Panel::Tick(f64 deltaSeconds) noexcept
{
    const f32 target = m_open ? 1.0f : 0.0f;
    const f32 step = static_cast<f32>(deltaSeconds / 0.22);
    m_openAmount = m_openAmount < target ? std::min(target, m_openAmount + step) : std::max(target, m_openAmount - step);
    const bool hovering = m_headerHover.Tick(deltaSeconds, 18.0f);
    RequestRedraw();
    return m_openAmount != target || hovering;
}

void Panel::Paint(DrawList& list) noexcept
{
    const ThemeColors& colors = m_context.Colors();
    const ThemeMetrics& metrics = m_context.Metrics();
    const f32 radius = m_context.Px(metrics.panelRadius);
    const f32 fraction = OpenFraction();

    // Card: soft shadow, body, and a faint top highlight for depth.
    if (metrics.shadowSize > 0.0f)
    {
        list.FillShadow(Rect{m_bounds.x, m_bounds.y + m_context.Px(2.0f), m_bounds.w, m_bounds.h}, radius,
                        m_context.Px(metrics.shadowSize * 0.6f),
                        colors.shadow.WithAlpha(static_cast<u8>(colors.shadow.a / 2)));
    }
    list.FillRoundRect(m_bounds, CornerRadii::All(radius), colors.panelBackground);
    list.FillRect(Rect{m_bounds.x + radius, m_bounds.y, m_bounds.w - radius * 2.0f, 1.0f}, colors.panelHighlight);

    const Rect header = HeaderRect();
    const f32 hover = m_headerHover.value;
    if (hover > 0.0f)
    {
        const Color tint = colors.panelHeaderHover;
        list.FillRoundRect(header, fraction > 0.0f ? CornerRadii::Top(radius) : CornerRadii::All(radius),
                           Color::Lerp(colors.panelBackground, tint, hover));
    }

    // The chevron turns as the panel opens.
    const Vec2 chevron{header.x + m_context.Px(15.0f), header.y + header.h * 0.5f};
    DrawChevron(list, chevron, m_context.Px(10.0f), fraction * 1.5707963f, std::max(1.1f, m_context.Px(1.5f)),
                Color::Lerp(colors.textDim, colors.text, std::max(hover, fraction * 0.5f)));
    m_context.BoldFont().DrawTextInRect(list, header.Inset(m_context.Px(28.0f), 0.0f, m_context.Px(10.0f), 0.0f),
                                        m_title.View(), colors.text);

    if (fraction > 0.0f && m_content != nullptr)
    {
        list.PushClip(Rect{m_bounds.x, header.Bottom(), m_bounds.w, m_bounds.Bottom() - header.Bottom()});
        list.PushOpacity(Saturate01(fraction * 1.25f - 0.15f));
        m_content->Paint(list);
        list.PopOpacity();
        list.PopClip();
    }
}

// ---------------------------------------------------------------------------
// ScrollView
// ---------------------------------------------------------------------------

ScrollView::ScrollView(Context& context) noexcept : Widget(context) {}

void ScrollView::SetContent(Widget* content) noexcept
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

f32 ScrollView::MaxScroll() const noexcept
{
    return std::max(0.0f, m_contentHeight - m_bounds.h);
}

void ScrollView::ScrollTo(f32 offset, bool animate) noexcept
{
    m_target = std::clamp(offset, 0.0f, MaxScroll());
    if (animate)
    {
        m_context.StartAnimation(this);
    }
    else
    {
        m_scroll = m_target;
    }
    RequestRedraw();
}

void ScrollView::OnArrange() noexcept
{
    if (m_content == nullptr)
    {
        return;
    }
    m_contentHeight = m_content->PreferredHeight(m_bounds.w);
    m_target = std::clamp(m_target, 0.0f, MaxScroll());
    m_scroll = std::clamp(m_scroll, 0.0f, MaxScroll());
    m_content->Arrange(Rect{m_bounds.x, m_bounds.y - std::round(m_scroll), m_bounds.w,
                            std::max(m_contentHeight, m_bounds.h)});
}

Rect ScrollView::TrackRect() const noexcept
{
    const f32 width = m_context.Px(m_context.Metrics().scrollbarWidth);
    const f32 inset = m_context.Px(3.0f);
    return Rect{m_bounds.Right() - width - inset, m_bounds.y + inset, width, m_bounds.h - inset * 2.0f};
}

Rect ScrollView::ThumbRect() const noexcept
{
    const Rect track = TrackRect();
    const f32 maxScroll = MaxScroll();
    if (maxScroll <= 0.0f || m_contentHeight <= 0.0f)
    {
        return track;
    }
    const f32 height = std::max(m_context.Px(24.0f), track.h * (m_bounds.h / m_contentHeight));
    const f32 y = track.y + (track.h - height) * (m_scroll / maxScroll);
    return Rect{track.x, y, track.w, height};
}

Widget* ScrollView::HitTest(Vec2 point) noexcept
{
    if (!m_visible || !m_bounds.Contains(point))
    {
        return nullptr;
    }
    if (MaxScroll() > 0.0f && point.x >= TrackRect().x - m_context.Px(4.0f))
    {
        return this;
    }
    if (m_content != nullptr)
    {
        if (Widget* hit = m_content->HitTest(point))
        {
            return hit;
        }
    }
    return this;
}

void ScrollView::ShowScrollbar(bool show) noexcept
{
    const f32 target = show ? 1.0f : 0.0f;
    if (m_barOpacity.target != target)
    {
        m_barOpacity.target = target;
        m_context.StartAnimation(this);
    }
}

bool ScrollView::OnEvent(const Event& event) noexcept
{
    switch (event.type)
    {
    case EventType::MouseWheel:
        if (MaxScroll() <= 0.0f || event.wheelY == 0.0f)
        {
            return false;
        }
        m_target = std::clamp(m_target - event.wheelY * m_context.Px(72.0f), 0.0f, MaxScroll());
        ShowScrollbar(true);
        m_context.StartAnimation(this);
        return true;
    case EventType::MouseDown:
    {
        if (event.button != MouseButton::Left || MaxScroll() <= 0.0f ||
            event.position.x < TrackRect().x - m_context.Px(4.0f))
        {
            return false;
        }
        const Rect thumb = ThumbRect();
        if (event.position.y < thumb.y || event.position.y >= thumb.Bottom())
        {
            const Rect track = TrackRect();
            const f32 travel = std::max(1.0f, track.h - thumb.h);
            const f32 fraction = (event.position.y - thumb.h * 0.5f - track.y) / travel;
            ScrollTo(fraction * MaxScroll(), true);
        }
        m_draggingThumb = true;
        m_dragOffset = event.position.y - ThumbRect().y;
        RequestRedraw();
        return true;
    }
    case EventType::MouseMove:
    case EventType::MouseEnter:
        if (m_draggingThumb)
        {
            const Rect track = TrackRect();
            const f32 travel = std::max(1.0f, track.h - ThumbRect().h);
            const f32 fraction = (event.position.y - m_dragOffset - track.y) / travel;
            ScrollTo(fraction * MaxScroll(), false);
            return true;
        }
        if (MaxScroll() > 0.0f)
        {
            ShowScrollbar(true);
            RequestRedraw();
        }
        return false;
    case EventType::MouseUp:
        if (m_draggingThumb)
        {
            m_draggingThumb = false;
            RequestRedraw();
            return true;
        }
        return false;
    case EventType::MouseLeave:
        ShowScrollbar(false);
        return false;
    default:
        return false;
    }
}

bool ScrollView::Tick(f64 deltaSeconds) noexcept
{
    // Children report hover through the view's own bounds.
    if (!m_draggingThumb && !m_bounds.Contains(m_context.MousePosition()))
    {
        m_barOpacity.target = 0.0f;
    }
    const bool fading = m_barOpacity.Tick(deltaSeconds, 10.0f);
    const f32 difference = m_target - m_scroll;
    bool scrolling = false;
    if (std::fabs(difference) < 0.5f)
    {
        m_scroll = m_target;
    }
    else
    {
        m_scroll = Approach(m_scroll, m_target, deltaSeconds, 16.0f);
        scrolling = true;
    }
    RequestRedraw();
    return fading || scrolling;
}

void ScrollView::Paint(DrawList& list) noexcept
{
    if (m_background.a != 0)
    {
        list.FillRect(m_bounds, m_background);
    }
    list.PushClip(m_bounds);
    if (m_content != nullptr)
    {
        m_content->Paint(list);
    }
    const f32 opacity = m_draggingThumb ? 1.0f : m_barOpacity.value;
    if (MaxScroll() > 0.0f && opacity > 0.0f)
    {
        const ThemeColors& colors = m_context.Colors();
        const Vec2 mouse = m_context.MousePosition();
        const bool nearTrack =
            m_draggingThumb || (m_bounds.Contains(mouse) && mouse.x >= TrackRect().x - m_context.Px(10.0f));
        Rect thumb = ThumbRect();
        if (nearTrack)
        {
            thumb.x -= m_context.Px(1.0f);
            thumb.w += m_context.Px(2.0f);
        }
        const Color base = nearTrack ? colors.scrollbarHover : colors.scrollbar;
        list.FillRoundRect(thumb, CornerRadii::All(thumb.w * 0.5f),
                           base.WithAlpha(static_cast<u8>(static_cast<f32>(base.a) * opacity)));
    }
    list.PopClip();
}

// ---------------------------------------------------------------------------
// TreeView
// ---------------------------------------------------------------------------

TreeView::TreeView(Context& context) noexcept
    : Widget(context), m_nodes(context.Allocator()), m_visible(context.Allocator()), m_collapsed(context.Allocator())
{
}

TreeView::~TreeView()
{
    ClearNodes();
}

void TreeView::ClearNodes() noexcept
{
    for (usize i = 0; i < m_nodes.Size(); ++i)
    {
        m_nodes[i]->~TreeNode();
        m_context.Allocator().Deallocate(m_nodes[i]);
    }
    m_nodes.Clear();
    m_visible.Clear();
    m_hoverRow = -1;
    RequestRedraw();
}

void TreeView::AddNode(memory::StringView label, Icon icon, Color iconColor, i32 depth, u64 id, bool selected,
                       bool active) noexcept
{
    void* memory = m_context.Allocator().Allocate(sizeof(TreeNode), alignof(TreeNode));
    if (memory == nullptr)
    {
        return;
    }
    auto* node = new (memory) TreeNode(m_context.Allocator());
    (void)node->label.TryAssign(label);
    node->icon = icon;
    node->iconColor = iconColor;
    node->depth = depth;
    node->id = id;
    node->selected = selected;
    node->active = active;
    if (!m_nodes.Empty() && m_nodes.Back()->depth < depth)
    {
        m_nodes.Back()->hasChildren = true;
    }
    if (!m_nodes.TryPushBack(node))
    {
        node->~TreeNode();
        m_context.Allocator().Deallocate(node);
        return;
    }
    RebuildVisible();
    RequestRedraw();
}

void TreeView::SetExpanded(u64 id, bool expanded) noexcept
{
    for (usize i = 0; i < m_collapsed.Size(); ++i)
    {
        if (m_collapsed[i] == id)
        {
            if (expanded)
            {
                m_collapsed[i] = m_collapsed.Back();
                m_collapsed.PopBack();
                RebuildVisible();
                RequestRedraw();
            }
            return;
        }
    }
    if (!expanded)
    {
        (void)m_collapsed.TryPushBack(id);
        RebuildVisible();
        RequestRedraw();
    }
}

bool TreeView::IsExpanded(u64 id) const noexcept
{
    for (usize i = 0; i < m_collapsed.Size(); ++i)
    {
        if (m_collapsed[i] == id)
        {
            return false;
        }
    }
    return true;
}

void TreeView::RebuildVisible() noexcept
{
    m_visible.Clear();
    i32 hideDeeperThan = 0x7FFFFFFF;
    for (usize i = 0; i < m_nodes.Size(); ++i)
    {
        const TreeNode& node = *m_nodes[i];
        if (node.depth > hideDeeperThan)
        {
            continue;
        }
        hideDeeperThan = 0x7FFFFFFF;
        (void)m_visible.TryPushBack(static_cast<u32>(i));
        if (node.hasChildren && !IsExpanded(node.id))
        {
            hideDeeperThan = node.depth;
        }
    }
}

f32 TreeView::RowHeight() const noexcept
{
    return m_context.Px(m_context.Metrics().treeRowHeight);
}

i32 TreeView::ActiveRow() const noexcept
{
    for (usize row = 0; row < m_visible.Size(); ++row)
    {
        if (m_nodes[m_visible[row]]->active)
        {
            return static_cast<i32>(row);
        }
    }
    return -1;
}

f32 TreeView::PreferredHeight(f32 width) noexcept
{
    (void)width;
    return RowHeight() * static_cast<f32>(m_visible.Size()) + m_context.Px(4.0f);
}

void TreeView::OnArrange() noexcept
{
    RebuildVisible();
    const i32 active = ActiveRow();
    const f32 alpha = active >= 0 ? 1.0f : 0.0f;
    const f32 y = active >= 0 ? RowHeight() * static_cast<f32>(active) : m_highlightY.target;
    if (!m_highlightPlaced && active >= 0)
    {
        m_highlightY.Snap(y);
        m_highlightAlpha.Snap(0.0f);
        m_highlightPlaced = true;
    }
    if (m_highlightY.target != y || m_highlightAlpha.target != alpha)
    {
        m_highlightY.target = y;
        m_highlightAlpha.target = alpha;
        m_context.StartAnimation(this);
    }
}

bool TreeView::Tick(f64 deltaSeconds) noexcept
{
    const bool sliding = m_highlightY.Tick(deltaSeconds, 20.0f);
    const bool fading = m_highlightAlpha.Tick(deltaSeconds, 16.0f);
    const bool hovering = m_hoverAlpha.Tick(deltaSeconds, 20.0f);
    RequestRedraw();
    return sliding || fading || hovering;
}

i32 TreeView::RowAt(Vec2 point) const noexcept
{
    if (!m_bounds.Contains(point))
    {
        return -1;
    }
    const f32 local = point.y - m_bounds.y - m_context.Px(2.0f);
    if (local < 0.0f)
    {
        return -1;
    }
    const auto row = static_cast<usize>(local / RowHeight());
    return row < m_visible.Size() ? static_cast<i32>(row) : -1;
}

Rect TreeView::DisclosureRect(usize row) const noexcept
{
    const TreeNode& node = *m_nodes[m_visible[row]];
    const f32 height = RowHeight();
    const f32 indent = m_context.Px(m_context.Metrics().treeIndent);
    return Rect{m_bounds.x + m_context.Px(4.0f) + indent * static_cast<f32>(node.depth),
                m_bounds.y + m_context.Px(2.0f) + height * static_cast<f32>(row), height, height};
}

bool TreeView::OnEvent(const Event& event) noexcept
{
    switch (event.type)
    {
    case EventType::MouseEnter:
    case EventType::MouseMove:
    {
        const i32 row = RowAt(event.position);
        if (row != m_hoverRow)
        {
            m_hoverRow = row;
            m_hoverAlpha.value = 0.0f;
            m_hoverAlpha.target = row >= 0 ? 1.0f : 0.0f;
            m_context.StartAnimation(this);
        }
        return false;
    }
    case EventType::MouseLeave:
        if (m_hoverRow != -1)
        {
            m_hoverRow = -1;
            m_hoverAlpha.target = 0.0f;
            m_context.StartAnimation(this);
        }
        return false;
    case EventType::MouseDown:
    {
        if (event.button != MouseButton::Left)
        {
            return false;
        }
        const i32 row = RowAt(event.position);
        if (row < 0)
        {
            m_onSelect(0, event.modifiers);
            return true;
        }
        const TreeNode& node = *m_nodes[m_visible[static_cast<usize>(row)]];
        if (node.hasChildren && DisclosureRect(static_cast<usize>(row)).Contains(event.position))
        {
            SetExpanded(node.id, !IsExpanded(node.id));
            return true;
        }
        m_onSelect(node.id, event.modifiers);
        return true;
    }
    default:
        return false;
    }
}

void TreeView::Paint(DrawList& list) noexcept
{
    const ThemeColors& colors = m_context.Colors();
    Font& font = m_context.UiFont();
    const f32 height = RowHeight();
    const f32 top = m_bounds.y + m_context.Px(2.0f);
    const f32 indent = m_context.Px(m_context.Metrics().treeIndent);
    const f32 iconSize = m_context.Px(m_context.Metrics().iconSize);
    const f32 inset = m_context.Px(5.0f);
    const CornerRadii pill = CornerRadii::All(m_context.Px(6.0f));

    list.FillRect(m_bounds, colors.outlinerBackground);
    if (colors.outlinerRowAlternate != colors.outlinerBackground)
    {
        usize stripe = 0;
        for (f32 y = top; y < m_bounds.Bottom(); y += height, ++stripe)
        {
            if (stripe % 2 == 1)
            {
                list.FillRect(Rect{m_bounds.x, y, m_bounds.w, height}, colors.outlinerRowAlternate);
            }
        }
    }

    // Selected (non-active) rows get a soft pill; the active row's pill glides.
    for (usize row = 0; row < m_visible.Size(); ++row)
    {
        const TreeNode& node = *m_nodes[m_visible[row]];
        if (node.selected && !node.active)
        {
            list.FillRoundRect(Rect{m_bounds.x + inset, top + height * static_cast<f32>(row), m_bounds.w - inset * 2.0f,
                                    height},
                               pill, colors.rowSelected);
        }
    }
    if (m_hoverRow >= 0 && m_hoverAlpha.value > 0.0f)
    {
        const Rect hover{m_bounds.x + inset, top + height * static_cast<f32>(m_hoverRow), m_bounds.w - inset * 2.0f,
                         height};
        list.FillRoundRect(hover, pill,
                           colors.rowHover.WithAlpha(static_cast<u8>(static_cast<f32>(colors.rowHover.a) *
                                                                     m_hoverAlpha.value)));
    }
    if (m_highlightAlpha.value > 0.0f)
    {
        const Rect highlight{m_bounds.x + inset, top + m_highlightY.value, m_bounds.w - inset * 2.0f, height};
        const auto fade = [&](Color c) noexcept {
            return c.WithAlpha(static_cast<u8>(static_cast<f32>(c.a) * m_highlightAlpha.value));
        };
        list.FillRoundRect(highlight, pill, fade(colors.rowActive));
        const f32 bar = std::max(2.0f, m_context.Px(3.0f));
        list.FillRoundRect(Rect{highlight.x + m_context.Px(3.0f), highlight.y + m_context.Px(5.0f), bar,
                                highlight.h - m_context.Px(10.0f)},
                           CornerRadii::All(bar * 0.5f), fade(colors.accent));
    }

    for (usize row = 0; row < m_visible.Size(); ++row)
    {
        const TreeNode& node = *m_nodes[m_visible[row]];
        const Rect rowRect{m_bounds.x, top + height * static_cast<f32>(row), m_bounds.w, height};
        const f32 x = m_bounds.x + m_context.Px(4.0f) + indent * static_cast<f32>(node.depth);
        if (node.hasChildren)
        {
            DrawChevron(list, Vec2{x + height * 0.5f, rowRect.y + height * 0.5f}, m_context.Px(9.0f),
                        IsExpanded(node.id) ? 1.5707963f : 0.0f, std::max(1.1f, m_context.Px(1.4f)), colors.textDim);
        }
        f32 textX = x + height;
        if (node.icon != Icon::None)
        {
            DrawIcon(list, node.icon, Rect{textX, rowRect.y + (height - iconSize) * 0.5f, iconSize, iconSize},
                     node.iconColor);
            textX += iconSize + m_context.Px(6.0f);
        }
        Font& rowFont = node.active ? m_context.BoldFont() : font;
        rowFont.DrawTextInRect(list, Rect{textX, rowRect.y, m_bounds.Right() - textX - m_context.Px(6.0f), height},
                               node.label.View(), node.active || node.selected ? colors.tabTextActive : colors.text);
    }
}

// ---------------------------------------------------------------------------
// TabBar
// ---------------------------------------------------------------------------

TabBar::TabBar(Context& context) noexcept : Widget(context), m_titles(context.Allocator()) {}

TabBar::~TabBar()
{
    for (usize i = 0; i < m_titles.Size(); ++i)
    {
        m_titles[i]->~String();
        m_context.Allocator().Deallocate(m_titles[i]);
    }
}

void TabBar::AddTab(memory::StringView title) noexcept
{
    void* memory = m_context.Allocator().Allocate(sizeof(memory::String), alignof(memory::String));
    if (memory == nullptr)
    {
        return;
    }
    auto* text = new (memory) memory::String(m_context.Allocator(), title);
    if (!m_titles.TryPushBack(text))
    {
        text->~String();
        m_context.Allocator().Deallocate(text);
    }
    RequestRedraw();
}

void TabBar::SetActive(usize index) noexcept
{
    if (index < m_titles.Size() && index != m_active)
    {
        m_active = index;
        RequestRedraw();
    }
}

Rect TabBar::TabRect(usize index) noexcept
{
    Font& font = m_context.BoldFont();
    const f32 padding = m_context.Px(14.0f);
    const f32 spacing = m_context.Px(2.0f);
    const f32 inset = m_context.Px(3.0f);
    const f32 height = m_bounds.h - inset * 2.0f;
    f32 x = m_bounds.x + inset;
    for (usize i = 0; i < index; ++i)
    {
        x += std::ceil(font.MeasureText(m_titles[i]->View())) + padding * 2.0f + spacing;
    }
    const f32 width = std::ceil(font.MeasureText(m_titles[index]->View())) + padding * 2.0f;
    return Rect{x, m_bounds.y + inset, width, height};
}

void TabBar::OnArrange() noexcept
{
    if (m_titles.Empty())
    {
        return;
    }
    const Rect target = TabRect(m_active);
    if (!m_pillPlaced)
    {
        m_pillX.Snap(target.x - m_bounds.x);
        m_pillW.Snap(target.w);
        m_pillPlaced = true;
    }
    if (m_pillX.target != target.x - m_bounds.x || m_pillW.target != target.w)
    {
        m_pillX.target = target.x - m_bounds.x;
        m_pillW.target = target.w;
        m_context.StartAnimation(this);
    }
}

bool TabBar::Tick(f64 deltaSeconds) noexcept
{
    const bool x = m_pillX.Tick(deltaSeconds, 16.0f);
    const bool w = m_pillW.Tick(deltaSeconds, 16.0f);
    RequestRedraw();
    return x || w;
}

i32 TabBar::TabAt(Vec2 point) noexcept
{
    for (usize i = 0; i < m_titles.Size(); ++i)
    {
        if (TabRect(i).Contains(point))
        {
            return static_cast<i32>(i);
        }
    }
    return -1;
}

f32 TabBar::PreferredWidth() noexcept
{
    if (m_titles.Empty())
    {
        return 1.0f;
    }
    return TabRect(m_titles.Size() - 1).Right() - m_bounds.x + m_context.Px(3.0f);
}

bool TabBar::OnEvent(const Event& event) noexcept
{
    switch (event.type)
    {
    case EventType::MouseEnter:
    case EventType::MouseMove:
    {
        const i32 tab = TabAt(event.position);
        if (tab != m_hover)
        {
            m_hover = tab;
            RequestRedraw();
        }
        return false;
    }
    case EventType::MouseLeave:
        m_hover = -1;
        RequestRedraw();
        return false;
    case EventType::MouseDown:
    {
        const i32 tab = TabAt(event.position);
        if (tab >= 0 && event.button == MouseButton::Left)
        {
            if (static_cast<usize>(tab) != m_active)
            {
                SetActive(static_cast<usize>(tab));
                m_onChanged(m_active);
            }
            return true;
        }
        return false;
    }
    default:
        return false;
    }
}

void TabBar::Paint(DrawList& list) noexcept
{
    if (m_titles.Empty())
    {
        return;
    }
    const ThemeColors& colors = m_context.Colors();
    const f32 radius = m_context.Px(m_context.Metrics().tabRadius);

    // A recessed track holds the tabs; the active pill slides along it.
    list.FillRoundRect(m_bounds, CornerRadii::All(radius + m_context.Px(3.0f)), Color{0, 0, 0, 60});
    for (usize i = 0; i < m_titles.Size(); ++i)
    {
        if (static_cast<i32>(i) == m_hover && i != m_active)
        {
            list.FillRoundRect(TabRect(i), CornerRadii::All(radius), colors.tabHover);
        }
    }
    const Rect first = TabRect(0);
    const Rect pill{m_bounds.x + m_pillX.value, first.y, m_pillW.value, first.h};
    list.FillShadow(Rect{pill.x, pill.y + m_context.Px(1.0f), pill.w, pill.h}, radius, m_context.Px(5.0f),
                    colors.shadow.WithAlpha(static_cast<u8>(colors.shadow.a / 2)));
    list.FillRoundRect(pill, CornerRadii::All(radius), colors.tabActive);
    // The accent mark sits in the track under the pill, clear of the title's
    // descenders.
    const f32 dot = m_context.Px(14.0f);
    const f32 mark = std::max(1.0f, std::round(m_context.Px(2.0f)));
    const f32 markY = std::round(pill.Bottom() + (m_bounds.Bottom() - pill.Bottom() - mark) * 0.5f);
    list.FillRoundRect(Rect{std::round(pill.x + (pill.w - dot) * 0.5f), markY, dot, mark},
                       CornerRadii::All(mark * 0.5f), colors.tabIndicator);

    for (usize i = 0; i < m_titles.Size(); ++i)
    {
        const Rect rect = TabRect(i);
        // Text brightens as the pill arrives under it.
        const f32 distance = std::fabs((rect.x - m_bounds.x) - m_pillX.value);
        const f32 nearness = 1.0f - Saturate01(distance / std::max(1.0f, rect.w));
        m_context.BoldFont().DrawTextInRect(list, rect, m_titles[i]->View(),
                                            Color::Lerp(colors.tabText, colors.tabTextActive, nearness),
                                            TextAlign::Center);
    }
}

// ---------------------------------------------------------------------------
// VerticalTabs
// ---------------------------------------------------------------------------

VerticalTabs::VerticalTabs(Context& context) noexcept : Widget(context), m_tabs(context.Allocator()) {}

VerticalTabs::~VerticalTabs()
{
    for (usize i = 0; i < m_tabs.Size(); ++i)
    {
        m_tabs[i]->~Tab();
        m_context.Allocator().Deallocate(m_tabs[i]);
    }
}

void VerticalTabs::AddTab(Icon icon, Color color, memory::StringView tooltip) noexcept
{
    void* memory = m_context.Allocator().Allocate(sizeof(Tab), alignof(Tab));
    if (memory == nullptr)
    {
        return;
    }
    auto* tab = new (memory) Tab(icon, color, m_context.Allocator(), tooltip);
    if (!m_tabs.TryPushBack(tab))
    {
        tab->~Tab();
        m_context.Allocator().Deallocate(tab);
    }
    RequestRedraw();
}

void VerticalTabs::SetActive(usize index) noexcept
{
    if (index < m_tabs.Size() && index != m_active)
    {
        m_active = index;
        RequestRedraw();
    }
}

Rect VerticalTabs::TabRect(usize index) const noexcept
{
    const f32 inset = m_context.Px(5.0f);
    const f32 size = m_bounds.w - inset * 2.0f;
    const f32 spacing = m_context.Px(4.0f);
    return Rect{m_bounds.x + inset, m_bounds.y + m_context.Px(8.0f) + (size + spacing) * static_cast<f32>(index), size,
                size};
}

void VerticalTabs::OnArrange() noexcept
{
    if (m_tabs.Empty())
    {
        return;
    }
    const f32 target = TabRect(m_active).y - m_bounds.y;
    if (!m_pillPlaced)
    {
        m_pillY.Snap(target);
        m_pillPlaced = true;
    }
    if (m_pillY.target != target)
    {
        m_pillY.target = target;
        m_context.StartAnimation(this);
    }
}

bool VerticalTabs::Tick(f64 deltaSeconds) noexcept
{
    const bool sliding = m_pillY.Tick(deltaSeconds, 16.0f);
    const bool fading = m_hoverAlpha.Tick(deltaSeconds, 18.0f);
    RequestRedraw();
    return sliding || fading;
}

i32 VerticalTabs::TabAt(Vec2 point) const noexcept
{
    for (usize i = 0; i < m_tabs.Size(); ++i)
    {
        if (TabRect(i).Contains(point))
        {
            return static_cast<i32>(i);
        }
    }
    return -1;
}

memory::StringView VerticalTabs::TooltipText() const noexcept
{
    return m_hover >= 0 ? m_tabs[static_cast<usize>(m_hover)]->tooltip.View() : memory::StringView{};
}

bool VerticalTabs::OnEvent(const Event& event) noexcept
{
    switch (event.type)
    {
    case EventType::MouseEnter:
    case EventType::MouseMove:
    {
        const i32 tab = TabAt(event.position);
        if (tab != m_hover)
        {
            m_hover = tab;
            m_hoverAlpha.value = 0.0f;
            m_hoverAlpha.target = tab >= 0 ? 1.0f : 0.0f;
            m_context.StartAnimation(this);
        }
        return false;
    }
    case EventType::MouseLeave:
        m_hover = -1;
        RequestRedraw();
        return false;
    case EventType::MouseDown:
    {
        const i32 tab = TabAt(event.position);
        if (tab >= 0 && event.button == MouseButton::Left)
        {
            if (static_cast<usize>(tab) != m_active)
            {
                SetActive(static_cast<usize>(tab));
                m_onChanged(m_active);
            }
            return true;
        }
        return event.button == MouseButton::Left;
    }
    default:
        return false;
    }
}

void VerticalTabs::Paint(DrawList& list) noexcept
{
    const ThemeColors& colors = m_context.Colors();
    list.FillRect(m_bounds, colors.propertiesTabStrip);
    if (m_tabs.Empty())
    {
        return;
    }
    const f32 radius = m_context.Px(7.0f);
    const f32 iconSize = m_context.Px(m_context.Metrics().iconSize);
    const Rect first = TabRect(0);

    if (m_hover >= 0 && static_cast<usize>(m_hover) != m_active)
    {
        const Color hover = colors.tabHover;
        list.FillRoundRect(TabRect(static_cast<usize>(m_hover)), CornerRadii::All(radius),
                           hover.WithAlpha(static_cast<u8>(static_cast<f32>(hover.a) * m_hoverAlpha.value)));
    }

    // The active pill and its accent bar slide between tabs.
    const Rect pill{first.x, m_bounds.y + m_pillY.value, first.w, first.h};
    list.FillShadow(Rect{pill.x, pill.y + m_context.Px(1.0f), pill.w, pill.h}, radius, m_context.Px(5.0f),
                    colors.shadow.WithAlpha(static_cast<u8>(colors.shadow.a / 2)));
    list.FillRoundRect(pill, CornerRadii::All(radius), colors.tabActive);
    const f32 bar = std::max(2.0f, m_context.Px(3.0f));
    list.FillRoundRect(Rect{m_bounds.x + m_context.Px(1.0f), pill.y + m_context.Px(7.0f), bar,
                            pill.h - m_context.Px(14.0f)},
                       CornerRadii::All(bar * 0.5f), colors.tabIndicator);

    for (usize i = 0; i < m_tabs.Size(); ++i)
    {
        const Rect rect = TabRect(i);
        const Tab& tab = *m_tabs[i];
        const f32 distance = std::fabs((rect.y - m_bounds.y) - m_pillY.value);
        const f32 nearness = 1.0f - Saturate01(distance / std::max(1.0f, rect.h));
        const Rect iconRect{rect.x + (rect.w - iconSize) * 0.5f, rect.y + (rect.h - iconSize) * 0.5f, iconSize,
                            iconSize};
        DrawIcon(list, tab.icon, iconRect, Color::Lerp(tab.color.Shade(-70), tab.color, 0.35f + 0.65f * nearness));
    }
}

}  // namespace cyber::widgets
