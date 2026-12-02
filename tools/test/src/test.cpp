#include <cyber/engine_test/test.h>

#include <chrono>
#include <cstring>
#include <vector>

namespace cyber::engine_test
{
namespace
{

struct TestCase
{
    const char* name;
    const char* file;
    int line;
    TestFunction function;
};

struct RequireAbort
{
};

std::vector<TestCase>& Registry()
{
    static std::vector<TestCase> tests;
    return tests;
}

int g_failures = 0;

void ReportFailure(const char* file, int line, const std::string& text)
{
    ++g_failures;
    std::fprintf(stderr, "    %s(%d): %s\n", file, line, text.c_str());
}

}  // namespace

void RegisterTest(const char* name, const char* file, int line, TestFunction function)
{
    Registry().push_back({name, file, line, function});
}

void Expect(bool condition, std::string_view expression, const char* file, int line)
{
    if (!condition)
    {
        ReportFailure(file, line, "expected " + std::string(expression));
    }
}

void ExpectFailedWithValues(std::string_view expression, const std::string& actual,
                            const std::string& expected, const char* file, int line)
{
    ReportFailure(file, line,
                  "expected " + std::string(expression) + " (actual " + actual + ", expected " +
                      expected + ")");
}

void Fail(std::string_view message, const char* file, int line)
{
    ReportFailure(file, line, std::string(message));
}

void RequireFailed(std::string_view expression, const char* file, int line)
{
    ReportFailure(file, line, "required " + std::string(expression));
    throw RequireAbort{};
}

int RunAll(const Options& options)
{
    int run = 0;
    int failedTests = 0;
    for (const TestCase& test : Registry())
    {
        if (options.filter && std::strstr(test.name, options.filter) == nullptr)
        {
            continue;
        }
        if (options.list)
        {
            std::printf("%s\n", test.name);
            continue;
        }

        const int failuresBefore = g_failures;
        const auto start = std::chrono::steady_clock::now();
        try
        {
            test.function();
        }
        catch (const RequireAbort&)
        {
        }
        catch (...)
        {
            ReportFailure(test.file, test.line, "unexpected exception");
        }
        const auto elapsed = std::chrono::duration<double, std::milli>(
                                 std::chrono::steady_clock::now() - start)
                                 .count();
        ++run;
        const bool passed = g_failures == failuresBefore;
        if (!passed)
        {
            ++failedTests;
        }
        std::printf("[%s] %s (%.2f ms)\n", passed ? " ok " : "FAIL", test.name, elapsed);
    }

    if (!options.list)
    {
        std::printf("%d test(s), %d failed\n", run, failedTests);
        if (run == 0)
        {
            std::fprintf(stderr, "no tests matched\n");
            return 1;
        }
    }
    return failedTests == 0 ? 0 : 1;
}

}  // namespace cyber::engine_test

int main(int argc, char** argv)
{
    cyber::engine_test::Options options;
    for (int i = 1; i < argc; ++i)
    {
        const char* arg = argv[i];
        if (std::strcmp(arg, "--list") == 0)
        {
            options.list = true;
        }
        else if (std::strncmp(arg, "--filter=", 9) == 0)
        {
            options.filter = arg + 9;
        }
        else if (std::strcmp(arg, "--help") == 0)
        {
            std::printf("usage: %s [--list] [--filter=<substring>]\n", argv[0]);
            return 0;
        }
        else
        {
            std::fprintf(stderr, "unknown argument: %s\n", arg);
            return 2;
        }
    }
    return cyber::engine_test::RunAll(options);
}
