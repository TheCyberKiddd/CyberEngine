#include <cyber/widgets/context.h>
#include <cyber/widgets/menu.h>

#include <algorithm>
#include <cmath>
#include <new>

namespace cyber::widgets
{

// ---------------------------------------------------------------------------
// PopupMenu
// ---------------------------------------------------------------------------

PopupMenu::PopupMenu(Context& context) noexcept : Widget(context), m_items(context.Allocator()) {}

PopupMenu::~PopupMenu()
{
    ClearItems();
}

void PopupMenu::AddItem(memory::StringView label, Callback<> action, memory::StringView shortcut, Icon icon,
                        bool enabled) noexcept
{
    void* memory = m_context.Allocator().Allocate(sizeof(Item), alignof(Item));
    if (memory == nullptr)
    {
        return;
    }
    auto* item = new (memory) Item(m_context.Allocator());
    (void)item->label.TryAssign(label);
    (void)item->shortcut.TryAssign(shortcut);
    item->action = action;
    item->icon = icon;
    item->enabled = enabled;
    if (!m_items.TryPushBack(item))
    {
        item->~Item();
        m_context.Allocator().Deallocate(item);
    }
}

void PopupMenu::AddSeparator() noexcept
{
    void* memory = m_context.Allocator().Allocate(sizeof(Item), alignof(Item));
    if (memory == nullptr)
    {
        return;
    }
    auto* item = new (memory) Item(m_context.Allocator());
    item->separator = true;
    item->enabled = false;
    if (!m_items.TryPushBack(item))
    {
        item->~Item();
        m_context.Allocator().Deallocate(item);
    }
}

void PopupMenu::ClearItems() noexcept
{
    for (usize i = 0; i < m_items.Size(); ++i)
    {
        m_items[i]->~Item();
        m_context.Allocator().Deallocate(m_items[i]);
    }
    m_items.Clear();
    m_highlight = -1;
}

f32 PopupMenu::ItemHeight(usize index) const noexcept
{
    return m_items[index]->separator ? m_context.Px(7.0f) : m_context.Px(m_context.Metrics().menuItemHeight);
}

Rect PopupMenu::ItemRect(usize index) const noexcept
{
    const f32 padding = m_context.Px(m_context.Metrics().menuPadding);
    f32 y = m_bounds.y + padding;
    for (usize i = 0; i < index; ++i)
    {
        y += ItemHeight(i);
    }
    return Rect{m_bounds.x + padding, y, m_bounds.w - padding * 2.0f, ItemHeight(index)};
}

i32 PopupMenu::ItemAt(Vec2 point) const noexcept
{
    if (!m_bounds.Contains(point))
    {
        return -1;
    }
    for (usize i = 0; i < m_items.Size(); ++i)
    {
        if (ItemRect(i).Contains(point))
        {
            return (m_items[i]->separator || !m_items[i]->enabled) ? -1 : static_cast<i32>(i);
        }
    }
    return -1;
}

void PopupMenu::OpenBelow(const Rect& anchor, Widget* owner) noexcept
{
    Font& font = m_context.UiFont();
    const f32 padding = m_context.Px(m_context.Metrics().menuPadding);
    const f32 iconColumn = m_context.Px(m_context.Metrics().iconSize + 8.0f);
    f32 width = 0.0f;
    f32 height = padding * 2.0f;
    for (usize i = 0; i < m_items.Size(); ++i)
    {
        const Item& item = *m_items[i];
        height += ItemHeight(i);
        if (!item.separator)
        {
            f32 itemWidth = iconColumn + font.MeasureText(item.label.View()) + m_context.Px(16.0f);
            if (!item.shortcut.Empty())
            {
                itemWidth += font.MeasureText(item.shortcut.View()) + m_context.Px(24.0f);
            }
            width = std::max(width, itemWidth);
        }
    }
    width = std::ceil(std::max(width + padding * 2.0f, std::max(anchor.w, m_context.Px(140.0f))));

    Rect bounds{anchor.x, anchor.Bottom() + m_context.Px(2.0f), width, height};
    if (bounds.Bottom() > static_cast<f32>(m_context.ViewportHeight()))
    {
        bounds.y = anchor.y - height - m_context.Px(2.0f);
    }
    m_bounds = bounds;
    m_highlight = -1;
    m_highlightPlaced = false;
    m_highlightAlpha.Snap(0.0f);
    m_opening.Start(0.17f);
    m_context.OpenPopup(this, owner);
    m_context.StartAnimation(this);
}

void PopupMenu::Close() noexcept
{
    m_context.ClosePopup(this);
}

bool PopupMenu::IsOpen() const noexcept
{
    return m_context.IsPopupOpen(this);
}

void PopupMenu::Activate(usize index) noexcept
{
    if (index >= m_items.Size() || m_items[index]->separator || !m_items[index]->enabled)
    {
        return;
    }
    const Callback<> action = m_items[index]->action;
    m_context.CloseAllPopups();
    m_context.Defer(nullptr, action);
}

void PopupMenu::MoveHighlight(i32 direction) noexcept
{
    const i32 count = static_cast<i32>(m_items.Size());
    if (count == 0)
    {
        return;
    }
    i32 index = m_highlight;
    for (i32 step = 0; step < count; ++step)
    {
        index = index < 0 ? (direction > 0 ? 0 : count - 1) : (index + direction + count) % count;
        if (!m_items[static_cast<usize>(index)]->separator && m_items[static_cast<usize>(index)]->enabled)
        {
            m_highlight = index;
            m_context.StartAnimation(this);
            return;
        }
    }
}

Widget* PopupMenu::HitTest(Vec2 point) noexcept
{
    return m_bounds.Contains(point) ? this : nullptr;
}

bool PopupMenu::Tick(f64 deltaSeconds) noexcept
{
    const bool opening = m_opening.Tick(deltaSeconds);
    if (m_highlight >= 0)
    {
        const f32 y = ItemRect(static_cast<usize>(m_highlight)).y - m_bounds.y;
        if (!m_highlightPlaced)
        {
            m_highlightY.Snap(y);
            m_highlightPlaced = true;
        }
        m_highlightY.target = y;
    }
    m_highlightAlpha.target = m_highlight >= 0 ? 1.0f : 0.0f;
    const bool sliding = m_highlightY.Tick(deltaSeconds, 26.0f);
    const bool fading = m_highlightAlpha.Tick(deltaSeconds, 22.0f);
    RequestRedraw();
    return opening || sliding || fading;
}

bool PopupMenu::OnEvent(const Event& event) noexcept
{
    switch (event.type)
    {
    case EventType::MouseEnter:
    case EventType::MouseMove:
    {
        const i32 index = ItemAt(event.position);
        if (index != m_highlight)
        {
            m_highlight = index;
            m_context.StartAnimation(this);
        }
        return true;
    }
    case EventType::MouseLeave:
        if (m_highlight != -1)
        {
            m_highlight = -1;
            m_context.StartAnimation(this);
        }
        return true;
    case EventType::MouseDown:
        return true;
    case EventType::MouseUp:
    {
        const i32 index = ItemAt(event.position);
        if (index >= 0)
        {
            Activate(static_cast<usize>(index));
        }
        return true;
    }
    case EventType::KeyDown:
        switch (event.key)
        {
        case Key::Down:
            MoveHighlight(1);
            return true;
        case Key::Up:
            MoveHighlight(-1);
            return true;
        case Key::Enter:
        case Key::NumpadEnter:
        case Key::Space:
            if (m_highlight >= 0)
            {
                Activate(static_cast<usize>(m_highlight));
            }
            return true;
        case Key::Escape:
            Close();
            return true;
        default:
            return true;
        }
    default:
        return false;
    }
}

void PopupMenu::Paint(DrawList& list) noexcept
{
    const ThemeColors& colors = m_context.Colors();
    const ThemeMetrics& metrics = m_context.Metrics();
    const f32 open = EaseOutCubic(m_opening.progress);
    const f32 radius = m_context.Px(metrics.menuRadius);
    // Opening: fade in while sliding down from the opener.
    const f32 offset = std::round((1.0f - open) * -m_context.Px(8.0f));
    const Rect box{m_bounds.x, m_bounds.y + offset, m_bounds.w, m_bounds.h};

    list.PushOpacity(open);
    list.FillShadow(Rect{box.x, box.y + m_context.Px(4.0f), box.w, box.h}, radius,
                    m_context.Px(std::max(metrics.shadowSize, 6.0f)), colors.shadow);
    list.FillRoundRect(box, CornerRadii::All(radius), colors.menuBackground);
    list.StrokeRoundRect(box, CornerRadii::All(radius), 1.0f, colors.menuOutline);

    Font& font = m_context.UiFont();
    const f32 iconSize = m_context.Px(metrics.iconSize);
    const f32 iconColumn = m_context.Px(metrics.iconSize + 8.0f);
    const f32 textPadding = m_context.Px(8.0f);
    const f32 itemRadius = std::max(2.0f, radius - m_context.Px(metrics.menuPadding));

    if (m_highlightAlpha.value > 0.0f && !m_items.Empty())
    {
        const Rect first = ItemRect(0);
        const Rect pill{first.x, box.y + m_highlightY.value, first.w, m_context.Px(metrics.menuItemHeight)};
        list.FillRoundRect(pill, CornerRadii::All(itemRadius),
                           colors.menuItemHover.WithAlpha(static_cast<u8>(static_cast<f32>(colors.menuItemHover.a) *
                                                                          m_highlightAlpha.value)));
    }

    for (usize i = 0; i < m_items.Size(); ++i)
    {
        const Item& item = *m_items[i];
        Rect row = ItemRect(i);
        row.y += offset;
        if (item.separator)
        {
            list.FillRect(Rect{row.x + textPadding, std::round(row.y + row.h * 0.5f), row.w - textPadding * 2.0f, 1.0f},
                          colors.menuSeparator);
            continue;
        }
        const bool highlighted = static_cast<i32>(i) == m_highlight;
        const Color textColor = !item.enabled ? colors.textDisabled : (highlighted ? colors.textOnAccent : colors.text);
        if (item.icon != Icon::None)
        {
            DrawIcon(list, item.icon, Rect{row.x + textPadding, row.y + (row.h - iconSize) * 0.5f, iconSize, iconSize},
                     textColor);
        }
        const Rect labelRect = row.Inset(textPadding + iconColumn, 0.0f, textPadding, 0.0f);
        font.DrawTextInRect(list, labelRect, item.label.View(), textColor);
        if (!item.shortcut.Empty())
        {
            font.DrawTextInRect(list, labelRect, item.shortcut.View(),
                                highlighted ? colors.textOnAccent.WithAlpha(200) : colors.textDim, TextAlign::Right);
        }
    }
    list.PopOpacity();
}

// ---------------------------------------------------------------------------
// MenuBar
// ---------------------------------------------------------------------------

MenuBar::MenuBar(Context& context) noexcept : Widget(context), m_entries(context.Allocator()) {}

MenuBar::~MenuBar()
{
    for (usize i = 0; i < m_entries.Size(); ++i)
    {
        Entry* entry = m_entries[i];
        m_context.Destroy(entry->menu);
        entry->~Entry();
        m_context.Allocator().Deallocate(entry);
    }
}

PopupMenu* MenuBar::AddMenu(memory::StringView title) noexcept
{
    void* memory = m_context.Allocator().Allocate(sizeof(Entry), alignof(Entry));
    if (memory == nullptr)
    {
        return nullptr;
    }
    auto* entry = new (memory) Entry(m_context.Allocator());
    (void)entry->title.TryAssign(title);
    entry->menu = m_context.Create<PopupMenu>();
    if (entry->menu == nullptr || !m_entries.TryPushBack(entry))
    {
        m_context.Destroy(entry->menu);
        entry->~Entry();
        m_context.Allocator().Deallocate(entry);
        return nullptr;
    }
    RequestRedraw();
    return entry->menu;
}

Rect MenuBar::TitleRect(usize index) noexcept
{
    Font& font = m_context.UiFont();
    const f32 padding = m_context.Px(10.0f);
    const f32 height = m_context.Px(m_context.Metrics().widgetHeight + 4.0f);
    f32 x = m_bounds.x;
    for (usize i = 0; i < index; ++i)
    {
        x += std::ceil(font.MeasureText(m_entries[i]->title.View())) + padding * 2.0f;
    }
    const f32 width = std::ceil(font.MeasureText(m_entries[index]->title.View())) + padding * 2.0f;
    return Rect{x, std::round(m_bounds.y + (m_bounds.h - height) * 0.5f), width, height};
}

bool MenuBar::Tick(f64 deltaSeconds) noexcept
{
    const i32 open = OpenIndex();
    const i32 target = open >= 0 ? open : m_hover;
    if (target >= 0)
    {
        const Rect rect = TitleRect(static_cast<usize>(target));
        if (!m_pillPlaced || m_pillAlpha.value <= 0.01f)
        {
            m_pillX.Snap(rect.x - m_bounds.x);
            m_pillW.Snap(rect.w);
            m_pillPlaced = true;
        }
        m_pillX.target = rect.x - m_bounds.x;
        m_pillW.target = rect.w;
    }
    m_pillAlpha.target = target >= 0 ? 1.0f : 0.0f;
    const bool x = m_pillX.Tick(deltaSeconds, 22.0f);
    const bool w = m_pillW.Tick(deltaSeconds, 22.0f);
    const bool a = m_pillAlpha.Tick(deltaSeconds, 18.0f);
    RequestRedraw();
    return x || w || a;
}

f32 MenuBar::PreferredWidth() noexcept
{
    if (m_entries.Empty())
    {
        return 1.0f;
    }
    const Rect last = TitleRect(m_entries.Size() - 1);
    return last.Right() - m_bounds.x;
}

i32 MenuBar::TitleAt(Vec2 point) noexcept
{
    for (usize i = 0; i < m_entries.Size(); ++i)
    {
        const Rect rect = TitleRect(i);
        if (point.x >= rect.x && point.x < rect.Right() && m_bounds.Contains(point))
        {
            return static_cast<i32>(i);
        }
    }
    return -1;
}

i32 MenuBar::OpenIndex() const noexcept
{
    for (usize i = 0; i < m_entries.Size(); ++i)
    {
        if (m_entries[i]->menu->IsOpen())
        {
            return static_cast<i32>(i);
        }
    }
    return -1;
}

void MenuBar::OpenMenu(usize index) noexcept
{
    m_context.CloseAllPopups();
    m_entries[index]->menu->OpenBelow(TitleRect(index), this);
    m_context.StartAnimation(this);
}

bool MenuBar::OnEvent(const Event& event) noexcept
{
    switch (event.type)
    {
    case EventType::MouseEnter:
    case EventType::MouseMove:
    {
        const i32 title = TitleAt(event.position);
        if (title != m_hover)
        {
            m_hover = title;
            m_context.StartAnimation(this);
        }
        const i32 open = OpenIndex();
        if (open >= 0 && title >= 0 && title != open)
        {
            OpenMenu(static_cast<usize>(title));
        }
        return true;
    }
    case EventType::MouseLeave:
        m_hover = -1;
        m_context.StartAnimation(this);
        return false;
    case EventType::MouseDown:
    {
        const i32 title = TitleAt(event.position);
        if (title >= 0 && event.button == MouseButton::Left)
        {
            OpenMenu(static_cast<usize>(title));
            m_context.StartAnimation(this);
            return true;
        }
        return false;
    }
    default:
        return false;
    }
}

void MenuBar::Paint(DrawList& list) noexcept
{
    const ThemeColors& colors = m_context.Colors();
    const i32 open = OpenIndex();
    if (m_pillAlpha.value > 0.0f && !m_entries.Empty())
    {
        const Rect first = TitleRect(0);
        const Rect pill{m_bounds.x + m_pillX.value, first.y, m_pillW.value, first.h};
        const Color base = open >= 0 ? colors.headerButtonHover.Shade(14) : colors.headerButtonHover;
        list.FillRoundRect(pill, CornerRadii::All(m_context.Px(m_context.Metrics().widgetRadius + 1.0f)),
                           base.WithAlpha(static_cast<u8>(static_cast<f32>(base.a) * m_pillAlpha.value)));
    }
    for (usize i = 0; i < m_entries.Size(); ++i)
    {
        const Rect rect = TitleRect(i);
        const bool hot = static_cast<i32>(i) == open || static_cast<i32>(i) == m_hover;
        m_context.UiFont().DrawTextInRect(list, rect, m_entries[i]->title.View(), hot ? colors.text : colors.text.Shade(-25),
                                          TextAlign::Center);
    }
}

}  // namespace cyber::widgets
