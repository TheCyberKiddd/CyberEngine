#pragma once

#include <cyber/core/types.h>
#include <cyber/memory/allocator.h>
#include <cyber/memory/dynamic_array.h>
#include <cyber/memory/string.h>
#include <cyber/memory/string_view.h>
#include <cyber/widgets/callback.h>

#include <cstdarg>

namespace cyber::editor
{

using cyber::core::u32;
using cyber::core::u64;
using cyber::core::u8;
using cyber::core::usize;

enum class LogSeverity : u8
{
    Info = 0,
    Warning,
    Error,
};

[[nodiscard]] const char* LogSeverityName(LogSeverity severity) noexcept;

struct LogEntry
{
    LogSeverity severity = LogSeverity::Info;
    // Local wall-clock time the entry was added, "HH:MM:SS".
    char time[9]{};
    memory::String text;
    // Increases by one per entry over the log's lifetime.
    u64 serial = 0;

    explicit LogEntry(memory::Allocator& allocator) noexcept : text(allocator) {}
};

// The editor's message log, shown by the Log editor (Blender's Info editor):
// saves, loads and their problems, and later the game's output. Keeps the
// newest kCapacity entries.
class EditorLog
{
public:
    static constexpr usize kCapacity = 4096;

    explicit EditorLog(memory::Allocator& allocator) noexcept;
    ~EditorLog();

    EditorLog(const EditorLog&) = delete;
    EditorLog& operator=(const EditorLog&) = delete;

    void Add(LogSeverity severity, memory::StringView text) noexcept;
    // printf-style convenience.
    void Info(const char* format, ...) noexcept;
    void Warning(const char* format, ...) noexcept;
    void Error(const char* format, ...) noexcept;

    // Oldest first.
    [[nodiscard]] usize Count() const noexcept
    {
        return m_count;
    }
    [[nodiscard]] const LogEntry& At(usize index) const noexcept;
    [[nodiscard]] usize CountOf(LogSeverity severity) const noexcept;
    void Clear() noexcept;

    // Called after every Add and Clear. Listeners are identified by their
    // context pointer, which must be unique.
    void AddListener(widgets::Callback<> listener) noexcept;
    void RemoveListener(void* user) noexcept;

private:
    void AddFormatted(LogSeverity severity, const char* format, va_list args) noexcept;
    void Notify() noexcept;

    memory::Allocator* m_allocator;
    memory::DynamicArray<LogEntry*> m_ring;
    usize m_first = 0;
    usize m_count = 0;
    u64 m_serial = 0;
    memory::DynamicArray<widgets::Callback<>> m_listeners;
};

}  // namespace cyber::editor
