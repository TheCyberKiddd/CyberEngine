#pragma once

#include <cyber/scripting/flow_host.h>

#include "python_include.h"

namespace cyber::scripting::detail
{

// The built-in module `_cyber`: the only bridge from Python to the engine.
// Its functions forward to the FlowHost whose Flow is running.
PyObject* InitializeCyberModule() noexcept;

// Makes `host` the one _cyber talks to for the lifetime of the scope.
class HostScope
{
public:
    explicit HostScope(FlowHost* host) noexcept;
    ~HostScope();

    HostScope(const HostScope&) = delete;
    HostScope& operator=(const HostScope&) = delete;

private:
    FlowHost* m_previous;
};

// Where _cyber.log goes when no Flow is running (start-up, tools).
void LogWithoutHost(FlowLogLevel level, const char* text, Py_ssize_t size) noexcept;

}  // namespace cyber::scripting::detail
