#include <cyber/engine_test/test.h>
#include <cyber/memory/heap_allocator.h>
#include <cyber/serialization/cyber_text.h>

#include <cmath>
#include <cstring>
#include <limits>

using namespace cyber;
using namespace cyber::serialization;

namespace
{

bool Same(memory::StringView a, const char* b)
{
    return a.Equals(memory::StringView(b));
}

// Parses `text`, expecting failure, and returns the error.
TextError ParseError(const char* text)
{
    memory::HeapAllocator heap;
    TextDocument document(heap);
    TextError error;
    const bool ok = document.Parse(text, error);
    CE_EXPECT_FALSE(ok);
    CE_EXPECT_TRUE(error.message[0] != '\0');
    return error;
}

}  // namespace

CE_TEST(HeaderReadsVersionKindAndFields)
{
    memory::HeapAllocator heap;
    TextDocument document(heap);
    TextError error;
    const char* text = "#cyber 1 object\n#id 8f3c2d1a5e7b4a90\n#engine 0.1.0\n\nname = \"Crate\"\n";
    CE_REQUIRE(document.Parse(text, error));
    CE_EXPECT_EQ(document.FormatVersion(), 1u);
    CE_EXPECT_TRUE(Same(document.Kind(), "object"));
    memory::StringView id;
    CE_REQUIRE(document.HeaderField("id", id));
    CE_EXPECT_TRUE(Same(id, "8f3c2d1a5e7b4a90"));
    CE_EXPECT_EQ(document.HeaderFieldCount(), static_cast<usize>(2));
    memory::StringView name;
    CE_REQUIRE(document.GetString(0, "name", name));
    CE_EXPECT_TRUE(Same(name, "Crate"));
}

CE_TEST(HeaderOnlyParseFindsTheBody)
{
    // A flow file: the body is Python and must not be read as TOML.
    const char* text = "\xEF\xBB\xBF#cyber 1 flow\r\nimport cyber\n";
    CyberHeader header;
    TextError error;
    CE_REQUIRE(ParseCyberHeader(text, header, error));
    CE_EXPECT_TRUE(Same(header.kind, "flow"));
    CE_EXPECT_TRUE(std::strncmp(text + header.bodyOffset, "import cyber", 12) == 0);
}

CE_TEST(AllValueTypesParse)
{
    memory::HeapAllocator heap;
    TextDocument document(heap);
    TextError error;
    const char* text = "#cyber 1 test\n"
                       "\n"
                       "# a comment\n"
                       "s = \"a\\\"b\\\\c\\n\\u00e9\\U0001F600\"  # trailing comment\n"
                       "i = -42\n"
                       "big = 9223372036854775807\n"
                       "f = 2.5e-3\n"
                       "whole = 3\n"
                       "yes = true\n"
                       "no = false\n"
                       "pinf = inf\n"
                       "ninf = -inf\n"
                       "n = nan\n"
                       "v = [1, 2.5, -3]\n"
                       "multi = [\n"
                       "  \"x\",  # first\n"
                       "  \"y\",\n"
                       "]\n"
                       "empty = []\n"
                       "\n"
                       "[material]\n"
                       "roughness = 0.5\n";
    CE_REQUIRE(document.Parse(text, error));
    memory::StringView s;
    CE_REQUIRE(document.GetString(0, "s", s));
    CE_EXPECT_TRUE(Same(s, "a\"b\\c\n\xC3\xA9\xF0\x9F\x98\x80"));
    i64 i = 0;
    CE_REQUIRE(document.GetInteger(0, "i", i));
    CE_EXPECT_EQ(i, static_cast<i64>(-42));
    CE_REQUIRE(document.GetInteger(0, "big", i));
    CE_EXPECT_EQ(i, std::numeric_limits<i64>::max());
    f64 f = 0.0;
    CE_REQUIRE(document.GetFloat(0, "f", f));
    CE_EXPECT_NEAR(f, 2.5e-3, 1e-15);
    CE_REQUIRE(document.GetFloat(0, "whole", f));
    CE_EXPECT_NEAR(f, 3.0, 0.0);
    bool b = false;
    CE_REQUIRE(document.GetBool(0, "yes", b));
    CE_EXPECT_TRUE(b);
    CE_REQUIRE(document.GetBool(0, "no", b));
    CE_EXPECT_FALSE(b);
    CE_REQUIRE(document.GetFloat(0, "pinf", f));
    CE_EXPECT_TRUE(std::isinf(f) && f > 0.0);
    CE_REQUIRE(document.GetFloat(0, "ninf", f));
    CE_EXPECT_TRUE(std::isinf(f) && f < 0.0);
    CE_REQUIRE(document.GetFloat(0, "n", f));
    CE_EXPECT_TRUE(std::isnan(f));
    f32 v[3] = {};
    CE_REQUIRE(document.GetFloats(0, "v", v, 3));
    CE_EXPECT_NEAR(v[1], 2.5, 0.0);
    CE_EXPECT_NEAR(v[2], -3.0, 0.0);
    CE_EXPECT_FALSE(document.GetFloats(0, "v", v, 2));
    const TextValue* multi = document.Find(0, "multi");
    CE_REQUIRE(multi != nullptr && multi->type == TextValueType::Array);
    CE_EXPECT_EQ(multi->count, 2u);
    CE_EXPECT_TRUE(Same(document.StringOf(document.Element(*multi, 1)), "y"));
    const TextValue* empty = document.Find(0, "empty");
    CE_REQUIRE(empty != nullptr);
    CE_EXPECT_EQ(empty->count, 0u);
    const u32 material = document.FindSection("material");
    CE_REQUIRE(material != kNoSection);
    f32 roughness = 0.0f;
    CE_REQUIRE(document.GetFloat(material, "roughness", roughness));
    CE_EXPECT_NEAR(roughness, 0.5, 0.0);
    // Root keys do not leak into sections and vice versa.
    CE_EXPECT_TRUE(document.Find(material, "i") == nullptr);
    CE_EXPECT_TRUE(document.Find(0, "roughness") == nullptr);
    // Wrong types leave the output untouched.
    i = 7;
    CE_EXPECT_FALSE(document.GetInteger(0, "s", i));
    CE_EXPECT_EQ(i, static_cast<i64>(7));
}

CE_TEST(ArraySectionsRepeat)
{
    memory::HeapAllocator heap;
    TextDocument document(heap);
    TextError error;
    const char* text = "#cyber 1 level\n\n[[collection]]\nname = \"A\"\n\n[[collection]]\nname = \"B\"\n";
    CE_REQUIRE(document.Parse(text, error));
    u32 found = 0;
    const char* names[] = {"A", "B"};
    for (u32 s = document.FindSection("collection"); s != kNoSection; s = document.FindSection("collection", s + 1))
    {
        CE_EXPECT_TRUE(document.IsArraySection(s));
        memory::StringView name;
        CE_REQUIRE(document.GetString(s, "name", name));
        CE_REQUIRE(found < 2);
        CE_EXPECT_TRUE(Same(name, names[found]));
        ++found;
    }
    CE_EXPECT_EQ(found, 2u);
}

CE_TEST(ErrorsCarryLineAndColumn)
{
    TextError error = ParseError("#cyber 1 object\n\nname = \"Crate\"\nname = \"Again\"\n");
    CE_EXPECT_EQ(error.line, 4u);
    CE_EXPECT_EQ(error.column, 1u);
    error = ParseError("#cyber 1 object\n\nvalue = 12abc\n");
    CE_EXPECT_EQ(error.line, 3u);
    CE_EXPECT_EQ(error.column, 9u);
    error = ParseError("#cyber 1 object\n\ns = \"open\n");
    CE_EXPECT_EQ(error.line, 3u);
}

CE_TEST(MalformedInputIsRefused)
{
    ParseError("");
    ParseError("name = 1\n");
    ParseError("#cyber 0 object\n");
    ParseError("#cyber 1 Object\n");
    ParseError("#cyber 1\n");
    ParseError("#cyber 2 object\n");  // newer than this engine
    ParseError("#cyber 1 object extra\n");
    ParseError("#cyber 1 object\n#id 1\n#id 2\n");
    ParseError("#cyber 1 object\n\nkey\n");
    ParseError("#cyber 1 object\n\nkey = \n");
    ParseError("#cyber 1 object\n\nkey = 1 2\n");
    ParseError("#cyber 1 object\n\nkey = 01\n");
    ParseError("#cyber 1 object\n\nkey = 1.\n");
    ParseError("#cyber 1 object\n\nkey = .5\n");
    ParseError("#cyber 1 object\n\nkey = 99999999999999999999\n");
    ParseError("#cyber 1 object\n\nkey = [[1]]\n");
    ParseError("#cyber 1 object\n\nkey = [1, 2\n");
    ParseError("#cyber 1 object\n\nkey = 'x'\n");
    ParseError("#cyber 1 object\n\nkey = \"\"\"x\"\"\"\n");
    ParseError("#cyber 1 object\n\nkey = \"\\q\"\n");
    ParseError("#cyber 1 object\n\nkey = \"\\uD800\"\n");
    ParseError("#cyber 1 object\n\nkey = \"a\x01\"\n");
    ParseError("#cyber 1 object\n\n[a]\n[a]\n");
    ParseError("#cyber 1 object\n\n[a]\n[[a]]\n");
    ParseError("#cyber 1 object\n\n[a.b]\n");
    ParseError("#cyber 1 object\n\nkey = 1\rnext = 2\n");
    ParseError("#cyber 1 object\n\nkey = \"\xC0\xAF\"\n");  // overlong UTF-8
    ParseError("#cyber 1 object\n\nkey = \"\xED\xA0\x80\"\n");  // surrogate
}

CE_TEST(WriterRoundTripsBitExact)
{
    memory::HeapAllocator heap;
    memory::String text(heap);
    TextWriter writer(text);
    writer.Begin("object");
    writer.HeaderField("id", "00000000000000ff");
    const f32 floats[] = {0.1f, 1.0f, -0.0f, 3.4028235e38f, 1.17549435e-38f, 1.0e-45f, 0.8f, 123456.789f};
    writer.Floats("values", floats, sizeof(floats) / sizeof(floats[0]));
    writer.Float("third", 1.0 / 3.0);
    writer.Float("one", 1.0f);
    writer.Integer("min", std::numeric_limits<i64>::min());
    writer.String("name", "Quote \" back\\slash\nnew\ttab\x01 \xC3\xA9");
    writer.Bool("flag", true);
    const memory::StringView names[] = {"a", "b c"};
    writer.Strings("names", names, 2);
    writer.Section("material");
    writer.Float("inf", std::numeric_limits<f32>::infinity());
    writer.ArraySection("item");
    writer.Integer("index", 0);
    writer.ArraySection("item");
    writer.Integer("index", 1);
    CE_REQUIRE(writer.Ok());

    TextDocument document(heap);
    TextError error;
    CE_REQUIRE(document.Parse(text.View(), error));
    CE_EXPECT_TRUE(Same(document.Kind(), "object"));
    f32 values[8] = {};
    CE_REQUIRE(document.GetFloats(0, "values", values, 8));
    for (usize i = 0; i < 8; ++i)
    {
        CE_EXPECT_TRUE(std::memcmp(&values[i], &floats[i], sizeof(f32)) == 0);
    }
    f64 third = 0.0;
    CE_REQUIRE(document.GetFloat(0, "third", third));
    CE_EXPECT_TRUE(third == 1.0 / 3.0);
    const TextValue* one = document.Find(0, "one");
    CE_REQUIRE(one != nullptr);
    CE_EXPECT_TRUE(one->type == TextValueType::Float);
    i64 minimum = 0;
    CE_REQUIRE(document.GetInteger(0, "min", minimum));
    CE_EXPECT_EQ(minimum, std::numeric_limits<i64>::min());
    memory::StringView name;
    CE_REQUIRE(document.GetString(0, "name", name));
    CE_EXPECT_TRUE(Same(name, "Quote \" back\\slash\nnew\ttab\x01 \xC3\xA9"));
    const u32 material = document.FindSection("material");
    f32 inf = 0.0f;
    CE_REQUIRE(document.GetFloat(material, "inf", inf));
    CE_EXPECT_TRUE(std::isinf(inf));
    const u32 first = document.FindSection("item");
    const u32 second = document.FindSection("item", first + 1);
    CE_REQUIRE(first != kNoSection && second != kNoSection);
    i64 index = -1;
    CE_REQUIRE(document.GetInteger(second, "index", index));
    CE_EXPECT_EQ(index, static_cast<i64>(1));
}

CE_TEST(WriterOutputIsStableAndReadable)
{
    memory::HeapAllocator heap;
    memory::String text(heap);
    TextWriter writer(text);
    writer.Begin("object");
    writer.HeaderField("id", "1");
    writer.String("name", "Crate");
    const f32 location[] = {2.5f, -1.0f, 0.5f};
    writer.Floats("location", location, 3);
    writer.Section("material");
    writer.Float("roughness", 0.5f);
    CE_REQUIRE(writer.Ok());
    const char* expected = "#cyber 1 object\n"
                           "#id 1\n"
                           "\n"
                           "name = \"Crate\"\n"
                           "location = [2.5, -1.0, 0.5]\n"
                           "\n"
                           "[material]\n"
                           "roughness = 0.5\n";
    CE_EXPECT_TRUE(Same(text.View(), expected));
}

CE_TEST(WriterRejectsInvalidInput)
{
    memory::HeapAllocator heap;
    memory::String text(heap);
    {
        TextWriter writer(text);
        writer.String("name", "x");  // before Begin
        CE_EXPECT_FALSE(writer.Ok());
    }
    {
        TextWriter writer(text);
        writer.Begin("object");
        writer.String("bad key", "x");
        CE_EXPECT_FALSE(writer.Ok());
    }
    {
        TextWriter writer(text);
        writer.Begin("object");
        writer.String("a", "x");
        writer.HeaderField("late", "x");  // header is closed
        CE_EXPECT_FALSE(writer.Ok());
    }
    {
        TextWriter writer(text);
        writer.Begin("object");
        writer.HeaderField("id", "two\nlines");
        CE_EXPECT_FALSE(writer.Ok());
    }
}

CE_TEST(CorruptInputNeverCrashes)
{
    // Every prefix and every single-byte corruption of a valid file either
    // parses or fails cleanly.
    memory::HeapAllocator heap;
    const char* valid = "#cyber 1 level\n#id abc\n\nname = \"Main\"\nv = [1.5, \"x\", true]\n[[collection]]\nname = "
                        "\"A\\u00e9\"\n[settings]\nunit = 1.0\n";
    const usize size = std::strlen(valid);
    char buffer[256];
    CE_REQUIRE(size < sizeof(buffer));
    const char replacements[] = {'\0', '"', '[', ']', '=', '\n', '\r', '#', '\\', ',', 'x', '\xFF', '\xC3'};
    TextDocument document(heap);
    TextError error;
    for (usize cut = 0; cut <= size; ++cut)
    {
        (void)document.Parse(memory::StringView(valid, cut), error);
    }
    for (usize at = 0; at < size; ++at)
    {
        for (char replacement : replacements)
        {
            std::memcpy(buffer, valid, size);
            buffer[at] = replacement;
            (void)document.Parse(memory::StringView(buffer, size), error);
        }
    }
    CE_EXPECT_TRUE(document.Parse(valid, error));
}
