#include <cyber/engine_test/test.h>
#include <cyber/memory/heap_allocator.h>
#include <cyber/widgets/draw_list.h>
#include <cyber/widgets/font.h>
#include <cyber/widgets/rasterizer.h>
#include <cyber/widgets/surface.h>
#include <cyber/widgets/text_edit.h>

using namespace cyber;
using namespace cyber::widgets;

namespace
{

constexpr Color kBlack{0, 0, 0, 255};
constexpr Color kWhite{255, 255, 255, 255};

Color PixelColor(const Surface& surface, i32 x, i32 y)
{
    return UnpackColor(surface.PixelAt(x, y));
}

}  // namespace

CE_TEST(RasterizerFillRectCoversExactPixels)
{
    memory::HeapAllocator allocator;
    Surface surface(allocator);
    CE_REQUIRE(surface.Resize(16, 16));
    surface.Clear(kBlack);
    DrawList list(allocator);
    list.FillRect(Rect{2.0f, 3.0f, 4.0f, 5.0f}, kWhite);
    Rasterize(list, surface);

    CE_EXPECT_TRUE(PixelColor(surface, 2, 3) == kWhite);
    CE_EXPECT_TRUE(PixelColor(surface, 5, 7) == kWhite);
    CE_EXPECT_TRUE(PixelColor(surface, 6, 7) == kBlack);
    CE_EXPECT_TRUE(PixelColor(surface, 5, 8) == kBlack);
    CE_EXPECT_TRUE(PixelColor(surface, 1, 3) == kBlack);
}

CE_TEST(RasterizerClipLimitsDrawing)
{
    memory::HeapAllocator allocator;
    Surface surface(allocator);
    CE_REQUIRE(surface.Resize(16, 16));
    surface.Clear(kBlack);
    DrawList list(allocator);
    list.PushClip(Rect{0.0f, 0.0f, 8.0f, 8.0f});
    list.FillRect(Rect{0.0f, 0.0f, 16.0f, 16.0f}, kWhite);
    list.PopClip();
    Rasterize(list, surface);
    CE_EXPECT_TRUE(PixelColor(surface, 7, 7) == kWhite);
    CE_EXPECT_TRUE(PixelColor(surface, 8, 7) == kBlack);
    CE_EXPECT_TRUE(PixelColor(surface, 7, 8) == kBlack);
}

CE_TEST(RasterizerRoundRectAntialiasesOnlyCorners)
{
    memory::HeapAllocator allocator;
    Surface surface(allocator);
    CE_REQUIRE(surface.Resize(32, 32));
    surface.Clear(kBlack);
    DrawList list(allocator);
    list.FillRoundRect(Rect{4.0f, 4.0f, 20.0f, 20.0f}, CornerRadii::All(6.0f), kWhite);
    Rasterize(list, surface);

    // Corner pixel lies outside the arc; edge midpoints and centre are solid.
    CE_EXPECT_TRUE(PixelColor(surface, 4, 4) == kBlack);
    CE_EXPECT_TRUE(PixelColor(surface, 14, 4) == kWhite);
    CE_EXPECT_TRUE(PixelColor(surface, 4, 14) == kWhite);
    CE_EXPECT_TRUE(PixelColor(surface, 14, 14) == kWhite);
    // A pixel on the arc is partially covered.
    const Color arc = PixelColor(surface, 5, 6);
    CE_EXPECT_TRUE(arc.r > 0 && arc.r < 255);
}

CE_TEST(RasterizerStrokeLeavesInteriorUntouched)
{
    memory::HeapAllocator allocator;
    Surface surface(allocator);
    CE_REQUIRE(surface.Resize(32, 32));
    surface.Clear(kBlack);
    DrawList list(allocator);
    list.StrokeRoundRect(Rect{4.0f, 4.0f, 20.0f, 20.0f}, CornerRadii::All(4.0f), 1.0f, kWhite);
    Rasterize(list, surface);
    CE_EXPECT_TRUE(PixelColor(surface, 14, 4) == kWhite);
    CE_EXPECT_TRUE(PixelColor(surface, 23, 14) == kWhite);
    CE_EXPECT_TRUE(PixelColor(surface, 14, 14) == kBlack);
    CE_EXPECT_TRUE(PixelColor(surface, 14, 5) == kBlack);
}

CE_TEST(RasterizerInverseMasksOnlyCorners)
{
    memory::HeapAllocator allocator;
    Surface surface(allocator);
    CE_REQUIRE(surface.Resize(32, 32));
    surface.Clear(kWhite);
    DrawList list(allocator);
    list.FillRoundRectInverse(Rect{0.0f, 0.0f, 32.0f, 32.0f}, CornerRadii::All(8.0f), kBlack);
    Rasterize(list, surface);
    CE_EXPECT_TRUE(PixelColor(surface, 0, 0) == kBlack);
    CE_EXPECT_TRUE(PixelColor(surface, 31, 31) == kBlack);
    CE_EXPECT_TRUE(PixelColor(surface, 16, 0) == kWhite);
    CE_EXPECT_TRUE(PixelColor(surface, 16, 16) == kWhite);
}

CE_TEST(RasterizerConvexPolygonFillsInsideOnly)
{
    memory::HeapAllocator allocator;
    Surface surface(allocator);
    CE_REQUIRE(surface.Resize(32, 32));
    surface.Clear(kBlack);
    DrawList list(allocator);
    const Vec2 triangle[3] = {Vec2{4.0f, 28.0f}, Vec2{16.0f, 4.0f}, Vec2{28.0f, 28.0f}};
    list.FillConvex(triangle, 3, kWhite);
    Rasterize(list, surface);
    CE_EXPECT_TRUE(PixelColor(surface, 16, 20) == kWhite);
    CE_EXPECT_TRUE(PixelColor(surface, 2, 2) == kBlack);
    CE_EXPECT_TRUE(PixelColor(surface, 29, 10) == kBlack);
}

CE_TEST(RasterizerBlendsTranslucentColors)
{
    memory::HeapAllocator allocator;
    Surface surface(allocator);
    CE_REQUIRE(surface.Resize(4, 4));
    surface.Clear(kBlack);
    DrawList list(allocator);
    list.FillRect(Rect{0.0f, 0.0f, 4.0f, 4.0f}, Color{255, 255, 255, 128});
    Rasterize(list, surface);
    const Color result = PixelColor(surface, 1, 1);
    CE_EXPECT_NEAR(result.r, 128.0, 1.0);
    CE_EXPECT_EQ(result.a, u8{255});
}

CE_TEST(ExpressionEvaluatorHandlesArithmetic)
{
    f64 value = 0.0;
    CE_EXPECT_TRUE(EvaluateExpression("2*3+1", value));
    CE_EXPECT_NEAR(value, 7.0, 1e-12);
    CE_EXPECT_TRUE(EvaluateExpression(" -(1.5 + 0.5) / 4 ", value));
    CE_EXPECT_NEAR(value, -0.5, 1e-12);
    CE_EXPECT_TRUE(EvaluateExpression("1e2", value));
    CE_EXPECT_NEAR(value, 100.0, 1e-12);
    CE_EXPECT_FALSE(EvaluateExpression("1/0", value));
    CE_EXPECT_FALSE(EvaluateExpression("2*", value));
    CE_EXPECT_FALSE(EvaluateExpression("abc", value));
    CE_EXPECT_FALSE(EvaluateExpression("(1", value));
}

#if CE_PLATFORM_WINDOWS

CE_TEST(FontMeasuresAndDrawsText)
{
    memory::HeapAllocator allocator;
    Font font(allocator);
    application::FontDesc desc;
    desc.pixelHeight = 14.0f;
    CE_REQUIRE(font.Initialize(desc).IsOk());

    const f32 short_ = font.MeasureText("Cube");
    const f32 long_ = font.MeasureText("Cube Collection");
    CE_EXPECT_TRUE(short_ > 0.0f);
    CE_EXPECT_TRUE(long_ > short_);
    CE_EXPECT_EQ(font.CaretIndexAt("Cube", -5.0f), usize{0});
    CE_EXPECT_EQ(font.CaretIndexAt("Cube", 1000.0f), usize{4});

    Surface surface(allocator);
    CE_REQUIRE(surface.Resize(200, 40));
    surface.Clear(kBlack);
    DrawList list(allocator);
    const f32 drawn = font.DrawText(list, 4.0f, 24.0f, "Transform Location", kWhite, 60.0f);
    CE_EXPECT_TRUE(drawn <= 61.0f);
    Rasterize(list, surface);
    u32 lit = 0;
    for (i32 y = 0; y < 40; ++y)
    {
        for (i32 x = 0; x < 200; ++x)
        {
            lit += PixelColor(surface, x, y).r > 128 ? 1u : 0u;
        }
    }
    CE_EXPECT_TRUE(lit > 20u);
    // Truncated text never draws past its width.
    for (i32 y = 0; y < 40; ++y)
    {
        CE_EXPECT_TRUE(PixelColor(surface, 70, y) == kBlack);
    }
}

#endif
