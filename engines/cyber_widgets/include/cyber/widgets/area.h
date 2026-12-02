#pragma once

#include <cyber/widgets/controls.h>
#include <cyber/widgets/widget.h>

namespace cyber::widgets
{

// Splits its space between exactly two children, separated by a gap the user
// drags to resize (Blender's area edges). Horizontal places the children side
// by side; Vertical stacks them.
class AreaSplit final : public Widget
{
public:
    AreaSplit(Context& context, Orientation orientation, f32 ratio) noexcept;

    // Takes ownership. The first call sets the first child, the second call the
    // second child.
    void SetChildren(Widget* first, Widget* second) noexcept;

    [[nodiscard]] f32 Ratio() const noexcept
    {
        return m_ratio;
    }

    void SetRatio(f32 ratio) noexcept;
    void SetMinimumSize(f32 logicalFirst, f32 logicalSecond) noexcept;

    [[nodiscard]] Widget* HitTest(Vec2 point) noexcept override;
    bool OnEvent(const Event& event) noexcept override;
    [[nodiscard]] CursorShape CursorAt(Vec2 point) const noexcept override;
    void Paint(DrawList& list) noexcept override;

protected:
    void OnArrange() noexcept override;

private:
    [[nodiscard]] Rect GapRect() const noexcept;
    // The gap widened by a few pixels each side: where a press grabs the split.
    [[nodiscard]] Rect GrabRect() const noexcept;

    Orientation m_orientation;
    f32 m_ratio;
    f32 m_minFirst = 60.0f;
    f32 m_minSecond = 60.0f;
    bool m_dragging = false;
};

// One screen area: a header strip on top and an editor below, with rounded
// corners against the window gap.
class Area final : public Widget
{
public:
    explicit Area(Context& context) noexcept;

    // The header row; add buttons and labels to it.
    [[nodiscard]] Row& Header() noexcept
    {
        return *m_header;
    }

    // Replaces the header contents with an empty row.
    void ResetHeader() noexcept;

    // Takes ownership of the editor content, destroying the previous one.
    void SetContent(Widget* content) noexcept;
    [[nodiscard]] Widget* Content() const noexcept
    {
        return m_content;
    }

    void Paint(DrawList& list) noexcept override;

protected:
    void OnArrange() noexcept override;

private:
    Row* m_header = nullptr;
    Widget* m_content = nullptr;
};

}  // namespace cyber::widgets
