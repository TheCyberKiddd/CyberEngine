#include <cyber/application/utf8.h>
#include <cyber/engine_test/test.h>

#include <cstring>

using namespace cyber::application;

CE_TEST(Utf8DecodesAsciiAndMultibyte)
{
    const char* text = "A\xC3\xA9\xE2\x82\xAC\xF0\x9F\x98\x80";  // A é € 😀
    const usize size = std::strlen(text);
    usize index = 0;
    CE_EXPECT_EQ(DecodeUtf8(text, size, index), 0x41u);
    CE_EXPECT_EQ(DecodeUtf8(text, size, index), 0xE9u);
    CE_EXPECT_EQ(DecodeUtf8(text, size, index), 0x20ACu);
    CE_EXPECT_EQ(DecodeUtf8(text, size, index), 0x1F600u);
    CE_EXPECT_EQ(index, size);
}

CE_TEST(Utf8MalformedInputYieldsReplacementAndProgresses)
{
    const char text[] = {'\xC3', 'A', '\xFF', '\0'};
    usize index = 0;
    CE_EXPECT_EQ(DecodeUtf8(text, 3, index), kReplacementCharacter);
    CE_EXPECT_EQ(index, usize{1});
    CE_EXPECT_EQ(DecodeUtf8(text, 3, index), 0x41u);
    CE_EXPECT_EQ(DecodeUtf8(text, 3, index), kReplacementCharacter);
    CE_EXPECT_EQ(index, usize{3});
}

CE_TEST(Utf8RejectsOverlongAndSurrogates)
{
    const char overlong[] = {'\xC0', '\xAF'};
    usize index = 0;
    CE_EXPECT_EQ(DecodeUtf8(overlong, 2, index), kReplacementCharacter);
    const char surrogate[] = {'\xED', '\xA0', '\x80'};
    index = 0;
    CE_EXPECT_EQ(DecodeUtf8(surrogate, 3, index), kReplacementCharacter);
}

CE_TEST(Utf8EncodeRoundTrips)
{
    const u32 codepoints[] = {0x24u, 0xA2u, 0x939u, 0x20ACu, 0xD55Cu, 0x10348u};
    for (const u32 codepoint : codepoints)
    {
        char buffer[4];
        const usize length = EncodeUtf8(codepoint, buffer);
        usize index = 0;
        CE_EXPECT_EQ(DecodeUtf8(buffer, length, index), codepoint);
        CE_EXPECT_EQ(index, length);
    }
}

CE_TEST(Utf8NavigationStepsWholeCodePoints)
{
    const char* text = "a\xE2\x82\xAC" "b";
    const usize size = std::strlen(text);
    CE_EXPECT_EQ(NextUtf8Index(text, size, 1), usize{4});
    CE_EXPECT_EQ(PreviousUtf8Index(text, 4), usize{1});
    CE_EXPECT_EQ(PreviousUtf8Index(text, 0), usize{0});
    CE_EXPECT_EQ(NextUtf8Index(text, size, size), size);
}
