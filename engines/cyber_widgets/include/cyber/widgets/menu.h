#pragma once

#include <cyber/memory/dynamic_array.h>
#include <cyber/memory/string.h>
#include <cyber/widgets/animation.h>
#include <cyber/widgets/callback.h>
#include <cyber/widgets/icons.h>
#include <cyber/widgets/widget.h>

namespace cyber::widgets
{

class Button;

// A floating menu. Opened by its owner through the context's popup layer.
// Choosing an item closes every popup and runs the item's action at the start
// of the next frame (outside event dispatch), so actions may restructure the
// UI freely.
class PopupMenu final : public Widget
{
public:
    explicit PopupMenu(Context& context) noexcept;
    ~PopupMenu() override;

    void AddItem(memory::StringView label, Callback<> action, memory::StringView shortcut = {},
                 Icon icon = Icon::None, bool enabled = true) noexcept;
    void AddSeparator() noexcept;
    void ClearItems() noexcept;
    [[nodiscard]] usize ItemCount() const noexcept
    {
        return m_items.Size();
    }

    // Opens below `anchor` (or above when there is no room), at least as wide
    // as the anchor.
    void OpenBelow(const Rect& anchor, Widget* owner) noexcept;
    void Close() noexcept;
    [[nodiscard]] bool IsOpen() const noexcept;

    // Activates item `index` as if it had been clicked.
    void Activate(usize index) noexcept;

    void Paint(DrawList& list) noexcept override;
    bool OnEvent(const Event& event) noexcept override;
    [[nodiscard]] Widget* HitTest(Vec2 point) noexcept override;
    bool Tick(f64 deltaSeconds) noexcept override;

private:
    struct Item
    {
        memory::String label;
        memory::String shortcut;
        Callback<> action;
        Icon icon = Icon::None;
        bool enabled = true;
        bool separator = false;

        explicit Item(memory::Allocator& allocator) noexcept : label(allocator), shortcut(allocator) {}
    };

    [[nodiscard]] i32 ItemAt(Vec2 point) const noexcept;
    [[nodiscard]] Rect ItemRect(usize index) const noexcept;
    [[nodiscard]] f32 ItemHeight(usize index) const noexcept;
    void MoveHighlight(i32 direction) noexcept;

    memory::DynamicArray<Item*> m_items;
    i32 m_highlight = -1;
    // Opening fades and slides the menu in; the highlight glides between items.
    Timeline m_opening;
    Smoothed m_highlightY;
    Smoothed m_highlightAlpha;
    bool m_highlightPlaced = false;
};

// The top-bar menu strip: titles that open popup menus. While one menu is
// open, moving across the other titles switches menus.
class MenuBar final : public Widget
{
public:
    explicit MenuBar(Context& context) noexcept;
    ~MenuBar() override;

    // Returns the menu to fill; owned by the bar.
    PopupMenu* AddMenu(memory::StringView title) noexcept;

    [[nodiscard]] f32 PreferredWidth() noexcept override;
    void Paint(DrawList& list) noexcept override;
    bool OnEvent(const Event& event) noexcept override;
    bool Tick(f64 deltaSeconds) noexcept override;

private:
    struct Entry
    {
        memory::String title;
        PopupMenu* menu = nullptr;

        explicit Entry(memory::Allocator& allocator) noexcept : title(allocator) {}
    };

    void OpenMenu(usize index) noexcept;
    [[nodiscard]] i32 OpenIndex() const noexcept;
    [[nodiscard]] i32 TitleAt(Vec2 point) noexcept;
    [[nodiscard]] Rect TitleRect(usize index) noexcept;

    memory::DynamicArray<Entry*> m_entries;
    i32 m_hover = -1;
    // The hover pill slides between titles and fades in and out.
    Smoothed m_pillX;
    Smoothed m_pillW;
    Smoothed m_pillAlpha;
    bool m_pillPlaced = false;
};

}  // namespace cyber::widgets
