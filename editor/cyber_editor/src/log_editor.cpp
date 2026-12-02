#include "log_editor.h"

#include <cyber/widgets/context.h>
#include <cyber/widgets/font.h>
#include <cyber/widgets/icons.h>

#include <algorithm>
#include <cmath>

namespace cyber::editor
{
namespace
{

widgets::Color SeverityColor(LogSeverity severity, const widgets::ThemeColors& colors) noexcept
{
    switch (severity)
    {
    case LogSeverity::Info:
        return colors.textDim;
    case LogSeverity::Warning:
        return widgets::Color::Hex(0xE8B04A);
    case LogSeverity::Error:
        return widgets::Color::Hex(0xEF5A50);
    }
    return colors.textDim;
}

widgets::Icon SeverityIcon(LogSeverity severity) noexcept
{
    switch (severity)
    {
    case LogSeverity::Info:
        return widgets::Icon::Info;
    case LogSeverity::Warning:
        return widgets::Icon::Warning;
    case LogSeverity::Error:
        return widgets::Icon::Error;
    }
    return widgets::Icon::Info;
}

}  // namespace

LogEditor::LogEditor(widgets::Context& context, Scene& scene, EditorResources& resources) noexcept
    : EditorContent(context, scene, resources)
{
    if (m_resources.log != nullptr)
    {
        m_resources.log->AddListener(widgets::Callback<>::Bind<&LogEditor::OnLogChanged>(this));
    }
}

LogEditor::~LogEditor()
{
    if (m_resources.log != nullptr)
    {
        m_resources.log->RemoveListener(this);
    }
}

void LogEditor::BuildHeader(widgets::Row& header) noexcept
{
    auto* clear = m_context.Create<widgets::Button>("Clear", widgets::Icon::None, widgets::ButtonStyle::Flat);
    if (clear != nullptr)
    {
        clear->SetOnClick(widgets::Callback<>::Bind<&LogEditor::ClearLog>(this));
        clear->SetTooltip("Remove every message from the log");
        header.AddChild(clear);
    }
}

f32 LogEditor::RowHeight() const noexcept
{
    return std::round(m_context.Px(22.0f));
}

usize LogEditor::VisibleRows() const noexcept
{
    const f32 row = RowHeight();
    return row > 0.0f ? static_cast<usize>(std::max(0.0f, m_bounds.h) / row) : 0;
}

usize LogEditor::MaxScroll() const noexcept
{
    const usize count = m_resources.log != nullptr ? m_resources.log->Count() : 0;
    const usize visible = VisibleRows();
    return count > visible ? count - visible : 0;
}

void LogEditor::OnLogChanged() noexcept
{
    const EditorLog* log = m_resources.log;
    if (log == nullptr)
    {
        return;
    }
    // Reading older messages: keep them in place as new ones arrive.
    const u64 serial = log->Count() > 0 ? log->At(log->Count() - 1).serial : 0;
    if (m_scrollRows > 0 && serial > m_lastSerial)
    {
        m_scrollRows = std::min(m_scrollRows + static_cast<usize>(serial - m_lastSerial), MaxScroll());
    }
    m_lastSerial = serial;
    if (m_scrollRows > MaxScroll())
    {
        m_scrollRows = MaxScroll();
    }
    RequestRedraw();
}

void LogEditor::ClearLog() noexcept
{
    if (m_resources.log != nullptr)
    {
        m_resources.log->Clear();
    }
    m_scrollRows = 0;
}

bool LogEditor::OnEvent(const widgets::Event& event) noexcept
{
    if (event.type != widgets::EventType::MouseWheel)
    {
        return false;
    }
    const f32 steps = std::round(event.wheelY * 3.0f);
    if (steps > 0.0f)
    {
        m_scrollRows = std::min(m_scrollRows + static_cast<usize>(steps), MaxScroll());
    }
    else if (steps < 0.0f)
    {
        const usize down = static_cast<usize>(-steps);
        m_scrollRows = m_scrollRows > down ? m_scrollRows - down : 0;
    }
    RequestRedraw();
    return true;
}

void LogEditor::Paint(widgets::DrawList& list) noexcept
{
    const widgets::ThemeColors& colors = m_context.Colors();
    list.FillRect(m_bounds, colors.outlinerBackground);
    const EditorLog* log = m_resources.log;
    if (log == nullptr || log->Count() == 0)
    {
        m_context.SmallFont().DrawTextInRect(list, m_bounds, "No messages", colors.textDim, widgets::TextAlign::Center);
        return;
    }
    list.PushClip(m_bounds);
    const f32 row = RowHeight();
    const f32 pad = m_context.Px(8.0f);
    const f32 icon = m_context.Px(14.0f);
    const f32 timeWidth = m_context.Px(64.0f);
    const usize count = log->Count();
    const usize last = count - 1 - std::min(m_scrollRows, count - 1);
    // Newest at the bottom.
    f32 y = m_bounds.Bottom() - row;
    for (usize i = last + 1; i-- > 0 && y + row > m_bounds.y;)
    {
        const LogEntry& entry = log->At(i);
        const widgets::Rect rect{m_bounds.x, y, m_bounds.w, row};
        if ((entry.serial & 1u) == 0)
        {
            list.FillRect(rect, colors.outlinerRowAlternate);
        }
        const widgets::Color tint = SeverityColor(entry.severity, colors);
        widgets::DrawIcon(list, SeverityIcon(entry.severity),
                          widgets::Rect{rect.x + pad, rect.y + (row - icon) * 0.5f, icon, icon}, tint);
        const f32 timeX = rect.x + pad * 2.0f + icon;
        m_context.SmallFont().DrawTextInRect(list, widgets::Rect{timeX, rect.y, timeWidth, row}, entry.time,
                                             colors.textDim);
        const f32 textX = timeX + timeWidth;
        m_context.UiFont().DrawTextInRect(list, widgets::Rect{textX, rect.y, std::max(0.0f, rect.Right() - textX - pad), row},
                                          entry.text.View(),
                                          entry.severity == LogSeverity::Info ? colors.text : tint);
        y -= row;
    }
    list.PopClip();
}

}  // namespace cyber::editor
