#pragma once

// The only way the engine includes Python's headers (ADR 0022).
//
// pyconfig.h turns _DEBUG into Py_DEBUG (a debug interpreter, python314_d)
// and links the import library by #pragma. The engine always embeds the
// release python314.dll and links it explicitly, so _DEBUG is hidden while
// Python's headers are read. The C runtime headers are included first, with
// _DEBUG still set, so they keep their debug configuration.

#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwchar>

#define PY_SSIZE_T_CLEAN
#define Py_NO_LINK_LIB

#if defined(_DEBUG)
#define CYBER_SCRIPTING_RESTORE_DEBUG
#undef _DEBUG
#endif

#if defined(_MSC_VER)
#pragma warning(push, 0)
#endif

#include <Python.h>

#if defined(_MSC_VER)
#pragma warning(pop)
#endif

#if defined(CYBER_SCRIPTING_RESTORE_DEBUG)
#define _DEBUG 1
#undef CYBER_SCRIPTING_RESTORE_DEBUG
#endif
