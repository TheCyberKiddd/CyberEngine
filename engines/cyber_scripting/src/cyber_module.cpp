#include "cyber_module.h"

#include <cyber/core/log.h>

namespace cyber::scripting::detail
{
namespace
{

// The host of the Flow that is running (main thread only, ADR 0022).
FlowHost* g_host = nullptr;

PyObject* Vector3(const f32 value[3]) noexcept
{
    return Py_BuildValue("(ddd)", static_cast<double>(value[0]), static_cast<double>(value[1]),
                         static_cast<double>(value[2]));
}

// Every function below but has_host and log needs a host; without one it
// raises, and cyber._engine turns that into NotInGame before it gets here.
bool NeedHost() noexcept
{
    if (g_host != nullptr)
    {
        return true;
    }
    PyErr_SetString(PyExc_RuntimeError, "no game is running");
    return false;
}

PyObject* HasHost(PyObject*, PyObject*) noexcept
{
    return PyBool_FromLong(g_host != nullptr ? 1 : 0);
}

PyObject* Log(PyObject*, PyObject* arguments) noexcept
{
    int level = 0;
    const char* text = nullptr;
    Py_ssize_t size = 0;
    if (!PyArg_ParseTuple(arguments, "is#", &level, &text, &size))
    {
        return nullptr;
    }
    const FlowLogLevel severity = level >= 2 ? FlowLogLevel::Error : (level == 1 ? FlowLogLevel::Warning
                                                                                 : FlowLogLevel::Info);
    if (g_host != nullptr)
    {
        g_host->Log(severity, memory::StringView(text, static_cast<usize>(size)));
    }
    else
    {
        LogWithoutHost(severity, text, size);
    }
    Py_RETURN_NONE;
}

PyObject* Position(PyObject*, PyObject* arguments) noexcept
{
    unsigned long long object = 0;
    if (!PyArg_ParseTuple(arguments, "K", &object) || !NeedHost())
    {
        return nullptr;
    }
    f32 value[3];
    (void)g_host->Position(object, value);
    return Vector3(value);
}

PyObject* Rotation(PyObject*, PyObject* arguments) noexcept
{
    unsigned long long object = 0;
    if (!PyArg_ParseTuple(arguments, "K", &object) || !NeedHost())
    {
        return nullptr;
    }
    f32 value[3];
    (void)g_host->Rotation(object, value);
    return Vector3(value);
}

// Shared by set_position, set_rotation and move: (object, x, y, z).
template <void (FlowHost::*Method)(u64, const f32*) noexcept>
PyObject* ObjectVector(PyObject*, PyObject* arguments) noexcept
{
    unsigned long long object = 0;
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    if (!PyArg_ParseTuple(arguments, "Kfff", &object, &x, &y, &z) || !NeedHost())
    {
        return nullptr;
    }
    const f32 value[3] = {x, y, z};
    (g_host->*Method)(object, value);
    Py_RETURN_NONE;
}

// Shared by forward, right and look_direction: (object) -> (x, y, z).
template <void (FlowHost::*Method)(u64, f32*) noexcept>
PyObject* ObjectDirection(PyObject*, PyObject* arguments) noexcept
{
    unsigned long long object = 0;
    if (!PyArg_ParseTuple(arguments, "K", &object) || !NeedHost())
    {
        return nullptr;
    }
    f32 value[3];
    (g_host->*Method)(object, value);
    return Vector3(value);
}

PyObject* Jump(PyObject*, PyObject* arguments) noexcept
{
    unsigned long long object = 0;
    float height = 0.0f;
    if (!PyArg_ParseTuple(arguments, "Kf", &object, &height) || !NeedHost())
    {
        return nullptr;
    }
    g_host->Jump(object, height);
    Py_RETURN_NONE;
}

PyObject* OnGround(PyObject*, PyObject* arguments) noexcept
{
    unsigned long long object = 0;
    if (!PyArg_ParseTuple(arguments, "K", &object) || !NeedHost())
    {
        return nullptr;
    }
    return PyBool_FromLong(g_host->OnGround(object) ? 1 : 0);
}

PyObject* Look(PyObject*, PyObject* arguments) noexcept
{
    unsigned long long object = 0;
    float yaw = 0.0f;
    float pitch = 0.0f;
    if (!PyArg_ParseTuple(arguments, "Kff", &object, &yaw, &pitch) || !NeedHost())
    {
        return nullptr;
    }
    g_host->Look(object, yaw, pitch);
    Py_RETURN_NONE;
}

PyObject* KeyDown(PyObject*, PyObject* arguments) noexcept
{
    const char* key = nullptr;
    Py_ssize_t size = 0;
    if (!PyArg_ParseTuple(arguments, "s#", &key, &size) || !NeedHost())
    {
        return nullptr;
    }
    return PyBool_FromLong(g_host->KeyDown(memory::StringView(key, static_cast<usize>(size))) ? 1 : 0);
}

PyObject* MouseDelta(PyObject*, PyObject*) noexcept
{
    if (!NeedHost())
    {
        return nullptr;
    }
    f32 delta[2];
    g_host->MouseDelta(delta);
    return Py_BuildValue("(dd)", static_cast<double>(delta[0]), static_cast<double>(delta[1]));
}

PyObject* DeltaTime(PyObject*, PyObject*) noexcept
{
    if (!NeedHost())
    {
        return nullptr;
    }
    return PyFloat_FromDouble(g_host->DeltaTime());
}

PyObject* Time(PyObject*, PyObject*) noexcept
{
    if (!NeedHost())
    {
        return nullptr;
    }
    return PyFloat_FromDouble(g_host->Time());
}

PyMethodDef g_methods[] = {
    {"has_host", HasHost, METH_NOARGS, "True while a game runs a Flow."},
    {"log", Log, METH_VARARGS, "log(level, text): 0 info, 1 warning, 2 error."},
    {"position", Position, METH_VARARGS, "position(object) -> (x, y, z)"},
    {"set_position", ObjectVector<&FlowHost::SetPosition>, METH_VARARGS, "set_position(object, x, y, z)"},
    {"rotation", Rotation, METH_VARARGS, "rotation(object) -> degrees (x, y, z)"},
    {"set_rotation", ObjectVector<&FlowHost::SetRotation>, METH_VARARGS, "set_rotation(object, x, y, z)"},
    {"move", ObjectVector<&FlowHost::Move>, METH_VARARGS, "move(object, vx, vy, vz): metres per second"},
    {"jump", Jump, METH_VARARGS, "jump(object, height)"},
    {"on_ground", OnGround, METH_VARARGS, "on_ground(object) -> bool"},
    {"forward", ObjectDirection<&FlowHost::Forward>, METH_VARARGS, "forward(object) -> (x, y, z)"},
    {"right", ObjectDirection<&FlowHost::Right>, METH_VARARGS, "right(object) -> (x, y, z)"},
    {"look", Look, METH_VARARGS, "look(object, yaw, pitch)"},
    {"look_direction", ObjectDirection<&FlowHost::LookDirection>, METH_VARARGS,
     "look_direction(object) -> (x, y, z)"},
    {"key_down", KeyDown, METH_VARARGS, "key_down(name) -> bool"},
    {"mouse_delta", MouseDelta, METH_NOARGS, "mouse_delta() -> (dx, dy)"},
    {"delta_time", DeltaTime, METH_NOARGS, "delta_time() -> seconds"},
    {"time", Time, METH_NOARGS, "time() -> seconds"},
    {nullptr, nullptr, 0, nullptr},
};

PyModuleDef g_module = {
    PyModuleDef_HEAD_INIT, "_cyber", "Cyber Engine's bridge from Python to the game (ADR 0022).", -1, g_methods,
    nullptr, nullptr, nullptr, nullptr,
};

}  // namespace

PyObject* InitializeCyberModule() noexcept
{
    return PyModule_Create(&g_module);
}

HostScope::HostScope(FlowHost* host) noexcept : m_previous(g_host)
{
    g_host = host;
}

HostScope::~HostScope()
{
    g_host = m_previous;
}

void LogWithoutHost(FlowLogLevel level, const char* text, Py_ssize_t size) noexcept
{
    const int length = static_cast<int>(size);
    switch (level)
    {
    case FlowLogLevel::Info:
        CG_LOG(Info, Core, "python: %.*s", length, text);
        break;
    case FlowLogLevel::Warning:
        CG_LOG(Warning, Core, "python: %.*s", length, text);
        break;
    case FlowLogLevel::Error:
        CG_LOG(Error, Core, "python: %.*s", length, text);
        break;
    }
}

}  // namespace cyber::scripting::detail
