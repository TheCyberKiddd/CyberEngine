#pragma once

// The engine test runner. A developer tool: never linked into a shipping
// module, and allowed to use the standard library normally.
//
//   CE_TEST(NumberFieldDragChangesValue)
//   {
//       CE_EXPECT_NEAR(value, 1.5, 1e-6);
//   }
//
// Command line: --list, --filter=<substring>, --help.

#include <cmath>
#include <cstdio>
#include <string>
#include <string_view>
#include <type_traits>

namespace cyber::engine_test
{

using TestFunction = void (*)();

struct Options
{
    const char* filter = nullptr;
    bool list = false;
};

void RegisterTest(const char* name, const char* file, int line, TestFunction function);

void Expect(bool condition, std::string_view expression, const char* file, int line);
void ExpectFailedWithValues(std::string_view expression, const std::string& actual,
                            const std::string& expected, const char* file, int line);
void Fail(std::string_view message, const char* file, int line);
// Records a failure and ends the current test.
[[noreturn]] void RequireFailed(std::string_view expression, const char* file, int line);

int RunAll(const Options& options);

template <typename T>
std::string ToString(const T& value)
{
    if constexpr (std::is_same_v<T, bool>)
    {
        return value ? "true" : "false";
    }
    else if constexpr (std::is_arithmetic_v<T>)
    {
        if constexpr (std::is_floating_point_v<T>)
        {
            char buffer[64];
            std::snprintf(buffer, sizeof(buffer), "%.9g", static_cast<double>(value));
            return buffer;
        }
        else
        {
            return std::to_string(value);
        }
    }
    else if constexpr (std::is_enum_v<T>)
    {
        return std::to_string(static_cast<long long>(value));
    }
    else if constexpr (std::is_convertible_v<T, std::string_view>)
    {
        return std::string(std::string_view(value));
    }
    else
    {
        return "<value>";
    }
}

struct Registrar
{
    Registrar(const char* name, const char* file, int line, TestFunction function)
    {
        RegisterTest(name, file, line, function);
    }
};

}  // namespace cyber::engine_test

#define CE_TEST(name)                                                                              \
    static void CeTest_##name();                                                                   \
    static ::cyber::engine_test::Registrar ceTestRegistrar_##name(#name, __FILE__, __LINE__,       \
                                                                  &CeTest_##name);                 \
    static void CeTest_##name()

#define CE_EXPECT_TRUE(expression)                                                                 \
    ::cyber::engine_test::Expect(static_cast<bool>(expression), #expression, __FILE__, __LINE__)

#define CE_EXPECT_FALSE(expression)                                                                \
    ::cyber::engine_test::Expect(!static_cast<bool>(expression), "!(" #expression ")", __FILE__,   \
                                 __LINE__)

#define CE_EXPECT_EQ(actual, expected)                                                             \
    do                                                                                             \
    {                                                                                              \
        const auto& ceActual = (actual);                                                           \
        const auto& ceExpected = (expected);                                                       \
        if (!(ceActual == ceExpected))                                                             \
        {                                                                                          \
            ::cyber::engine_test::ExpectFailedWithValues(                                          \
                #actual " == " #expected, ::cyber::engine_test::ToString(ceActual),                \
                ::cyber::engine_test::ToString(ceExpected), __FILE__, __LINE__);                   \
        }                                                                                          \
    } while (false)

#define CE_EXPECT_NEAR(actual, expected, tolerance)                                                \
    do                                                                                             \
    {                                                                                              \
        const double ceActual = static_cast<double>(actual);                                       \
        const double ceExpected = static_cast<double>(expected);                                   \
        if (!(std::fabs(ceActual - ceExpected) <= static_cast<double>(tolerance)))                 \
        {                                                                                          \
            ::cyber::engine_test::ExpectFailedWithValues(                                          \
                #actual " ~= " #expected, ::cyber::engine_test::ToString(ceActual),                \
                ::cyber::engine_test::ToString(ceExpected), __FILE__, __LINE__);                   \
        }                                                                                          \
    } while (false)

#define CE_REQUIRE(expression)                                                                     \
    do                                                                                             \
    {                                                                                              \
        if (!static_cast<bool>(expression))                                                        \
        {                                                                                          \
            ::cyber::engine_test::RequireFailed(#expression, __FILE__, __LINE__);                  \
        }                                                                                          \
    } while (false)

#define CE_FAIL(message) ::cyber::engine_test::Fail((message), __FILE__, __LINE__)
