#include <cyber/application/file_system.h>
#include <cyber/engine_test/test.h>
#include <cyber/memory/heap_allocator.h>
#include <cyber/platform/filesystem.h>

#include <cstdio>
#include <cstring>

using namespace cyber;
using namespace cyber::application;

#if CE_PLATFORM_WINDOWS

#include <windows.h>
// <windows.h> maps these names to its own functions.
#undef DeleteFile

namespace
{

// A fresh folder under %TEMP% with a non-ASCII name, removed by the test.
struct TempFolder
{
    char path[1024] = {};

    TempFolder()
    {
        wchar_t temp[MAX_PATH];
        GetTempPathW(MAX_PATH, temp);
        char base[MAX_PATH * 3];
        WideCharToMultiByte(CP_UTF8, 0, temp, -1, base, sizeof(base), nullptr, nullptr);
        std::snprintf(path, sizeof(path), "%scyber_fs_test_%lu_\xC3\xA9", base, GetCurrentProcessId());
        (void)platform::CreateDirectories(path);
    }
};

bool WriteText(const char* path, const char* text)
{
    const auto* bytes = reinterpret_cast<const memory::Byte*>(text);
    return platform::WriteFile(path, memory::Span<const memory::Byte>(bytes, std::strlen(text))).IsOk();
}

struct Listing
{
    int files = 0;
    int folders = 0;
    bool sawUnicode = false;
};

bool Visit(void* user, const DirectoryEntry& entry)
{
    auto* listing = static_cast<Listing*>(user);
    if (entry.isDirectory)
    {
        ++listing->folders;
    }
    else
    {
        ++listing->files;
    }
    if (entry.name.Equals("\xE2\x98\x85.cyber"))
    {
        listing->sawUnicode = true;
    }
    return true;
}

}  // namespace

CE_TEST(HomeDirectoryExists)
{
    memory::HeapAllocator heap;
    memory::String home(heap);
    CE_REQUIRE(UserHomeDirectory(home));
    CE_EXPECT_TRUE(platform::IsDirectory(home.CStr()));
}

CE_TEST(ListReplaceMoveAndRemove)
{
    TempFolder folder;
    char a[1200];
    char b[1200];
    char star[1200];
    char sub[1200];
    char moved[1200];
    std::snprintf(a, sizeof(a), "%s/a.cyber", folder.path);
    std::snprintf(b, sizeof(b), "%s/a.cyber.tmp", folder.path);
    std::snprintf(star, sizeof(star), "%s/\xE2\x98\x85.cyber", folder.path);
    std::snprintf(sub, sizeof(sub), "%s/Sub", folder.path);
    std::snprintf(moved, sizeof(moved), "%s/Moved", folder.path);

    CE_REQUIRE(WriteText(a, "old"));
    CE_REQUIRE(WriteText(b, "new"));
    CE_REQUIRE(WriteText(star, "x"));
    CE_REQUIRE(platform::CreateDirectories(sub).IsOk());

    Listing listing;
    CE_REQUIRE(ListDirectory(folder.path, Visit, &listing));
    CE_EXPECT_EQ(listing.files, 3);
    CE_EXPECT_EQ(listing.folders, 1);
    CE_EXPECT_TRUE(listing.sawUnicode);

    // Replace: the temporary file takes the old one's place.
    CE_REQUIRE(AtomicReplace(b, a));
    CE_EXPECT_FALSE(platform::Exists(b));
    memory::HeapAllocator heap;
    auto read = platform::ReadFile(a, heap);
    CE_REQUIRE(read.IsOk());
    CE_EXPECT_EQ(read.Value().Size(), static_cast<usize>(3));
    CE_EXPECT_TRUE(std::memcmp(read.Value().Data(), "new", 3) == 0);

    // Move refuses to overwrite.
    CE_EXPECT_FALSE(MovePath(star, a));
    CE_REQUIRE(MovePath(sub, moved));
    CE_EXPECT_TRUE(platform::IsDirectory(moved));

    u64 time = 0;
    CE_EXPECT_TRUE(PathLastWriteTime(a, time));
    CE_EXPECT_TRUE(time != 0);

    // A folder with a file in it is never removed.
    CE_EXPECT_FALSE(RemoveEmptyDirectory(folder.path));
    CE_EXPECT_TRUE(RemoveEmptyDirectory(moved));
    CE_EXPECT_TRUE(platform::DeleteFile(a).IsOk());
    CE_EXPECT_TRUE(platform::DeleteFile(star).IsOk());
    CE_EXPECT_TRUE(RemoveEmptyDirectory(folder.path));
    CE_EXPECT_FALSE(ListDirectory(folder.path, Visit, &listing) && platform::Exists(folder.path));
}

CE_TEST(CommandLineIsUtf8)
{
    memory::HeapAllocator heap;
    memory::DynamicArray<memory::String> arguments(heap);
    CE_REQUIRE(CommandLineArguments(heap, arguments));
    CE_REQUIRE(arguments.Size() >= 1);
    CE_EXPECT_TRUE(arguments[0].Size() > 0);
}

#endif
