#include <cyber/application/application.h>
#include <cyber/application/icon.h>
#include <cyber/application/input.h>
#include <cyber/application/paths.h>
#include <cyber/application/system_font.h>
#include <cyber/application/window.h>
#include <cyber/engine_test/test.h>
#include <cyber/memory/heap_allocator.h>

#include <cstring>

using namespace cyber;
using namespace cyber::application;

CE_TEST(KeyNamesCoverEveryKey)
{
    CE_EXPECT_EQ(std::strcmp(KeyName(Key::A), "A"), 0);
    CE_EXPECT_EQ(std::strcmp(KeyName(Key::Escape), "Esc"), 0);
    CE_EXPECT_EQ(std::strcmp(KeyName(Key::NumpadEnter), "Numpad Enter"), 0);
    CE_EXPECT_EQ(std::strcmp(KeyName(Key::Count), "Unknown"), 0);
}

CE_TEST(ModifiersCombineAndQuery)
{
    const Modifiers held = Modifiers::Shift | Modifiers::Control;
    CE_EXPECT_TRUE(HasModifiers(held, Modifiers::Shift));
    CE_EXPECT_TRUE(HasModifiers(held, Modifiers::Shift | Modifiers::Control));
    CE_EXPECT_FALSE(HasModifiers(held, Modifiers::Alt));
    CE_EXPECT_FALSE(HasModifiers(held, Modifiers::None));
}

#if CE_PLATFORM_WINDOWS

#include <windows.h>

CE_TEST(SecondApplicationIsRejected)
{
    memory::HeapAllocator allocator;
    auto first = Application::Create({}, allocator);
    CE_REQUIRE(first.IsOk());
    auto second = Application::Create({}, allocator);
    CE_EXPECT_TRUE(second.IsError());
    CE_EXPECT_TRUE(second.Error().code == core::ErrorCode::AlreadyExists);
}

namespace
{

struct RecordingHandler final : WindowEventHandler
{
    int closeRequests = 0;
    int resizes = 0;

    void OnWindowEvent(NativeWindow&, const WindowEvent& event) noexcept override
    {
        if (event.type == WindowEventType::CloseRequested)
        {
            ++closeRequests;
        }
        if (event.type == WindowEventType::Resized)
        {
            ++resizes;
        }
    }
};

}  // namespace

CE_TEST(HiddenWindowDeliversEventsAndPresents)
{
    memory::HeapAllocator allocator;
    auto application = Application::Create({}, allocator);
    CE_REQUIRE(application.IsOk());

    WindowDesc desc;
    desc.visible = false;
    desc.width = 320;
    desc.height = 200;
    auto window = NativeWindow::Create(application.Value(), desc, allocator);
    CE_REQUIRE(window.IsOk());
    NativeWindow& native = window.Value();
    CE_EXPECT_TRUE(native.IsOpen());
    CE_EXPECT_TRUE(native.ClientWidth() > 0);

    RecordingHandler handler;
    native.SetEventHandler(&handler);
    PostMessageW(static_cast<HWND>(native.NativeHandle()), WM_CLOSE, 0, 0);
    application.Value().PumpMessages();
    CE_EXPECT_EQ(handler.closeRequests, 1);
    CE_EXPECT_TRUE(native.IsOpen());

    u32 pixels[16 * 8] = {};
    SurfaceView surface{pixels, 16, 8, 16};
    CE_EXPECT_TRUE(native.Present(surface).IsOk());
    SurfaceView invalid{pixels, 16, 8, 4};
    CE_EXPECT_TRUE(native.Present(invalid).IsError());

    native.Close();
    CE_EXPECT_FALSE(native.IsOpen());
}

CE_TEST(ExecutableDirectoryIsAnExistingFolder)
{
    char directory[512];
    CE_REQUIRE(ExecutableDirectory(directory, sizeof(directory)));
    CE_EXPECT_TRUE(std::strlen(directory) > 2);
    const char last = directory[std::strlen(directory) - 1];
    CE_EXPECT_TRUE(last != '\\' && last != '/');
    const DWORD attributes = GetFileAttributesA(directory);
    CE_EXPECT_TRUE(attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0);
    char tiny[2];
    CE_EXPECT_FALSE(ExecutableDirectory(tiny, sizeof(tiny)));
}

CE_TEST(MissingApplicationIconFailsCleanly)
{
    memory::HeapAllocator allocator;
    memory::DynamicArray<u32> pixels(allocator);
    // Test executables embed no icon resource.
    CE_EXPECT_FALSE(LoadApplicationIcon(32, pixels));
    CE_EXPECT_FALSE(LoadApplicationIcon(0, pixels));
}

CE_TEST(SystemFontRasterizesGlyphsWithMetrics)
{
    memory::HeapAllocator allocator;
    FontDesc desc;
    desc.pixelHeight = 16.0f;
    auto font = SystemFont::Create(desc, allocator);
    CE_REQUIRE(font.IsOk());
    const FontMetrics& metrics = font.Value().Metrics();
    CE_EXPECT_TRUE(metrics.ascent > 8.0f);
    CE_EXPECT_TRUE(metrics.lineHeight >= metrics.ascent + metrics.descent);

    memory::DynamicArray<u8> coverage(allocator);
    GlyphBitmap glyph;
    CE_REQUIRE(font.Value().Rasterize('H', glyph, coverage));
    CE_EXPECT_TRUE(glyph.width > 0 && glyph.height > 0);
    CE_EXPECT_TRUE(glyph.advance > 0.0f);
    CE_EXPECT_EQ(coverage.Size(), static_cast<usize>(glyph.width * glyph.height));
    u32 maxCoverage = 0;
    for (usize i = 0; i < coverage.Size(); ++i)
    {
        maxCoverage = coverage[i] > maxCoverage ? coverage[i] : maxCoverage;
    }
    CE_EXPECT_EQ(maxCoverage, 255u);

    CE_REQUIRE(font.Value().Rasterize(' ', glyph, coverage));
    CE_EXPECT_EQ(glyph.width, 0);
    CE_EXPECT_TRUE(glyph.advance > 0.0f);
}

#endif
