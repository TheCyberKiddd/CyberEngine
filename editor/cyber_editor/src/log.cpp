#include <cyber/editor/log.h>

#include <cstdio>
#include <ctime>
#include <new>

namespace cyber::editor
{

const char* LogSeverityName(LogSeverity severity) noexcept
{
    switch (severity)
    {
    case LogSeverity::Info:
        return "Info";
    case LogSeverity::Warning:
        return "Warning";
    case LogSeverity::Error:
        return "Error";
    }
    return "Info";
}

EditorLog::EditorLog(memory::Allocator& allocator) noexcept
    : m_allocator(&allocator), m_ring(allocator), m_listeners(allocator)
{
}

EditorLog::~EditorLog()
{
    for (usize i = 0; i < m_ring.Size(); ++i)
    {
        m_ring[i]->~LogEntry();
        m_allocator->Deallocate(m_ring[i]);
    }
}

void EditorLog::Add(LogSeverity severity, memory::StringView text) noexcept
{
    LogEntry* entry = nullptr;
    if (m_ring.Size() < kCapacity)
    {
        void* memory = m_allocator->Allocate(sizeof(LogEntry), alignof(LogEntry));
        if (memory == nullptr)
        {
            return;
        }
        entry = new (memory) LogEntry(*m_allocator);
        if (!m_ring.TryPushBack(entry))
        {
            entry->~LogEntry();
            m_allocator->Deallocate(entry);
            return;
        }
        m_count = m_ring.Size();
    }
    else
    {
        // Full: overwrite the oldest entry.
        entry = m_ring[m_first];
        m_first = (m_first + 1) % kCapacity;
    }
    entry->severity = severity;
    entry->serial = ++m_serial;
    if (!entry->text.TryAssign(text))
    {
        entry->text.Clear();
    }
    const std::time_t now = std::time(nullptr);
    std::tm local{};
    if (localtime_s(&local, &now) == 0)
    {
        std::snprintf(entry->time, sizeof(entry->time), "%02d:%02d:%02d", local.tm_hour, local.tm_min, local.tm_sec);
    }
    else
    {
        entry->time[0] = '\0';
    }
    Notify();
}

void EditorLog::AddFormatted(LogSeverity severity, const char* format, va_list args) noexcept
{
    char buffer[2048];
    const int written = std::vsnprintf(buffer, sizeof(buffer), format, args);
    if (written < 0)
    {
        return;
    }
    const usize length = static_cast<usize>(written) < sizeof(buffer) ? static_cast<usize>(written) : sizeof(buffer) - 1;
    Add(severity, memory::StringView(buffer, length));
}

void EditorLog::Info(const char* format, ...) noexcept
{
    va_list args;
    va_start(args, format);
    AddFormatted(LogSeverity::Info, format, args);
    va_end(args);
}

void EditorLog::Warning(const char* format, ...) noexcept
{
    va_list args;
    va_start(args, format);
    AddFormatted(LogSeverity::Warning, format, args);
    va_end(args);
}

void EditorLog::Error(const char* format, ...) noexcept
{
    va_list args;
    va_start(args, format);
    AddFormatted(LogSeverity::Error, format, args);
    va_end(args);
}

const LogEntry& EditorLog::At(usize index) const noexcept
{
    return *m_ring[(m_first + index) % m_ring.Size()];
}

usize EditorLog::CountOf(LogSeverity severity) const noexcept
{
    usize count = 0;
    for (usize i = 0; i < m_count; ++i)
    {
        if (At(i).severity == severity)
        {
            ++count;
        }
    }
    return count;
}

void EditorLog::Clear() noexcept
{
    for (usize i = 0; i < m_ring.Size(); ++i)
    {
        m_ring[i]->~LogEntry();
        m_allocator->Deallocate(m_ring[i]);
    }
    m_ring.Clear();
    m_first = 0;
    m_count = 0;
    Notify();
}

void EditorLog::Notify() noexcept
{
    // By index: listeners may remove themselves.
    for (usize i = 0; i < m_listeners.Size(); ++i)
    {
        const widgets::Callback<> listener = m_listeners[i];
        listener();
    }
}

void EditorLog::AddListener(widgets::Callback<> listener) noexcept
{
    (void)m_listeners.TryPushBack(listener);
}

void EditorLog::RemoveListener(void* user) noexcept
{
    for (usize i = 0; i < m_listeners.Size(); ++i)
    {
        if (m_listeners[i].User() == user)
        {
            for (usize j = i + 1; j < m_listeners.Size(); ++j)
            {
                m_listeners[j - 1] = m_listeners[j];
            }
            m_listeners.PopBack();
            return;
        }
    }
}

}  // namespace cyber::editor
