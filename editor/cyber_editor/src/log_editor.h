#pragma once

#include <cyber/editor/editor_shell.h>
#include <cyber/editor/log.h>

namespace cyber::editor
{

// The Log editor (Blender's Info editor): the editor's messages, newest at
// the bottom, with an icon per severity. It follows new messages unless the
// user has scrolled up to read older ones.
class LogEditor final : public EditorContent
{
public:
    LogEditor(widgets::Context& context, Scene& scene, EditorResources& resources) noexcept;
    ~LogEditor() override;

    void BuildHeader(widgets::Row& header) noexcept override;
    void Paint(widgets::DrawList& list) noexcept override;
    bool OnEvent(const widgets::Event& event) noexcept override;

private:
    void OnLogChanged() noexcept;
    void ClearLog() noexcept;
    [[nodiscard]] f32 RowHeight() const noexcept;
    [[nodiscard]] usize VisibleRows() const noexcept;
    [[nodiscard]] usize MaxScroll() const noexcept;

    // Rows scrolled up from the newest message (0 = following).
    usize m_scrollRows = 0;
    u64 m_lastSerial = 0;
};

}  // namespace cyber::editor
