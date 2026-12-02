#include <cyber/application/paths.h>
#include <cyber/editor/preferences.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace cyber::editor
{
namespace
{

constexpr f32 kPresetScales[] = {0.75f, 0.85f, 1.0f, 1.25f};
constexpr const char* kFileName = "preferences.ini";

bool PreferencesPath(char* out, usize capacity) noexcept
{
    char directory[1024];
    if (!application::UserSettingsDirectory(directory, sizeof(directory)))
    {
        return false;
    }
    const int written = std::snprintf(out, capacity, "%s/%s", directory, kFileName);
    return written > 0 && static_cast<usize>(written) < capacity;
}

// Strips leading and trailing spaces and the line break in place.
char* Trim(char* text) noexcept
{
    while (*text == ' ' || *text == '\t')
    {
        ++text;
    }
    usize length = std::strlen(text);
    while (length > 0 && (text[length - 1] == ' ' || text[length - 1] == '\t' || text[length - 1] == '\r' ||
                          text[length - 1] == '\n'))
    {
        text[--length] = '\0';
    }
    return text;
}

const char* QualityKey(render_bridge::Quality quality) noexcept
{
    switch (quality)
    {
    case render_bridge::Quality::Low:
        return "low";
    case render_bridge::Quality::Medium:
        return "medium";
    case render_bridge::Quality::High:
        return "high";
    case render_bridge::Quality::Epic:
        return "epic";
    case render_bridge::Quality::Cinematic:
        return "cinematic";
    case render_bridge::Quality::Auto:
        return "auto";
    }
    return "auto";
}

bool ParseQuality(const char* text, render_bridge::Quality& out) noexcept
{
    const render_bridge::Quality all[] = {render_bridge::Quality::Low, render_bridge::Quality::Medium,
                                          render_bridge::Quality::High, render_bridge::Quality::Epic,
                                          render_bridge::Quality::Cinematic, render_bridge::Quality::Auto};
    for (render_bridge::Quality quality : all)
    {
        if (std::strcmp(text, QualityKey(quality)) == 0)
        {
            out = quality;
            return true;
        }
    }
    return false;
}

const char* FontKey(InterfaceFont font) noexcept
{
    switch (font)
    {
    case InterfaceFont::PtSans:
        return "pt_sans";
    case InterfaceFont::SegoeUi:
        return "segoe_ui";
    case InterfaceFont::Handwritten:
        return "handwritten";
    }
    return "pt_sans";
}

}  // namespace

f32 InterfaceSizeScale(InterfaceSize size) noexcept
{
    const auto index = static_cast<usize>(size);
    return index < 4 ? kPresetScales[index] : 1.0f;
}

InterfaceSize InterfaceSizeFor(f32 scale) noexcept
{
    for (usize i = 0; i < 4; ++i)
    {
        if (std::fabs(scale - kPresetScales[i]) < 0.005f)
        {
            return static_cast<InterfaceSize>(i);
        }
    }
    return InterfaceSize::Custom;
}

const char* InterfaceSizeName(InterfaceSize size) noexcept
{
    switch (size)
    {
    case InterfaceSize::Compact:
        return "Compact";
    case InterfaceSize::Small:
        return "Small";
    case InterfaceSize::Medium:
        return "Medium";
    case InterfaceSize::Large:
        return "Large";
    case InterfaceSize::Custom:
        break;
    }
    return "Custom";
}

const char* InterfaceFontName(InterfaceFont font) noexcept
{
    switch (font)
    {
    case InterfaceFont::PtSans:
        return "PT Sans";
    case InterfaceFont::SegoeUi:
        return "Segoe UI";
    case InterfaceFont::Handwritten:
        return "Handwritten";
    }
    return "PT Sans";
}

constexpr int kPreferencesVersion = 2;

bool LoadPreferences(Preferences& out) noexcept
{
    char path[1200];
    if (!PreferencesPath(path, sizeof(path)))
    {
        return false;
    }
    std::FILE* file = nullptr;
    if (fopen_s(&file, path, "rb") != 0 || file == nullptr)
    {
        return false;
    }
    // Format 2 (ADR 0015) adds `preferences.version`. Earlier files were
    // written when Cinematic was the default viewport quality and the menu had
    // no Auto, so their "cinematic" is the old default rather than a choice:
    // it loads as Auto, which holds the frame-rate target on every GPU.
    long version = 1;
    bool savedCinematic = false;
    char line[256];
    while (std::fgets(line, sizeof(line), file) != nullptr)
    {
        char* text = Trim(line);
        if (*text == '\0' || *text == '#' || *text == ';' || *text == '[')
        {
            continue;
        }
        char* equals = std::strchr(text, '=');
        if (equals == nullptr)
        {
            continue;
        }
        *equals = '\0';
        const char* key = Trim(text);
        const char* value = Trim(equals + 1);
        if (std::strcmp(key, "interface.scale") == 0)
        {
            const f32 scale = static_cast<f32>(std::strtod(value, nullptr));
            if (scale >= 0.5f && scale <= 2.0f)
            {
                out.interfaceScale = scale;
            }
        }
        else if (std::strcmp(key, "interface.theme") == 0)
        {
            out.classicTheme = std::strcmp(value, "classic") == 0;
        }
        else if (std::strcmp(key, "interface.font") == 0)
        {
            constexpr InterfaceFont kFonts[] = {InterfaceFont::PtSans, InterfaceFont::SegoeUi, InterfaceFont::Handwritten};
            for (InterfaceFont font : kFonts)
            {
                if (std::strcmp(value, FontKey(font)) == 0)
                {
                    out.font = font;
                }
            }
        }
        else if (std::strcmp(key, "viewport.frame_rate") == 0)
        {
            const long rate = std::strtol(value, nullptr, 10);
            if (rate == 0 || (rate >= 15 && rate <= 360))
            {
                out.viewportFrameRate = static_cast<u32>(rate);
            }
        }
        else if (std::strcmp(key, "viewport.gpu_share") == 0)
        {
            const f32 share = static_cast<f32>(std::strtod(value, nullptr));
            if (share >= 0.2f && share <= 1.0f)
            {
                out.refineGpuShare = share;
            }
        }
        else if (std::strcmp(key, "viewport.quality") == 0)
        {
            (void)ParseQuality(value, out.viewportQuality);
            savedCinematic = out.viewportQuality == render_bridge::Quality::Cinematic;
        }
        else if (std::strcmp(key, "save.auto_save") == 0)
        {
            out.autoSave = std::strcmp(value, "on") == 0;
        }
        else if (std::strcmp(key, "save.auto_save_minutes") == 0)
        {
            const long minutes = std::strtol(value, nullptr, 10);
            if (minutes >= 1 && minutes <= 120)
            {
                out.autoSaveMinutes = static_cast<u32>(minutes);
            }
        }
        else if (std::strcmp(key, "preferences.version") == 0)
        {
            version = std::strtol(value, nullptr, 10);
        }
    }
    std::fclose(file);
    if (version < kPreferencesVersion && savedCinematic)
    {
        out.viewportQuality = render_bridge::Quality::Auto;
    }
    return true;
}

bool SavePreferences(const Preferences& preferences) noexcept
{
    char path[1200];
    char temporary[1210];
    if (!PreferencesPath(path, sizeof(path)) ||
        std::snprintf(temporary, sizeof(temporary), "%s.tmp", path) >= static_cast<int>(sizeof(temporary)))
    {
        return false;
    }
    // Written to a temporary file first, so a crash mid-write never leaves a
    // truncated file behind.
    std::FILE* file = nullptr;
    if (fopen_s(&file, temporary, "wb") != 0 || file == nullptr)
    {
        return false;
    }
    const int written = std::fprintf(file,
                                     "# Cyber Engine editor preferences\n"
                                     "preferences.version = %d\n"
                                     "[interface]\n"
                                     "interface.scale = %.3f\n"
                                     "interface.theme = %s\n"
                                     "interface.font = %s\n"
                                     "[viewport]\n"
                                     "viewport.quality = %s\n"
                                     "viewport.frame_rate = %u\n"
                                     "viewport.gpu_share = %.3f\n"
                                     "[save]\n"
                                     "save.auto_save = %s\n"
                                     "save.auto_save_minutes = %u\n",
                                     kPreferencesVersion, static_cast<double>(preferences.interfaceScale),
                                     preferences.classicTheme ? "classic" : "ember",
                                     FontKey(preferences.font),
                                     QualityKey(preferences.viewportQuality),
                                     static_cast<unsigned>(preferences.viewportFrameRate),
                                     static_cast<double>(preferences.refineGpuShare),
                                     preferences.autoSave ? "on" : "off",
                                     static_cast<unsigned>(preferences.autoSaveMinutes));
    const bool closed = std::fclose(file) == 0;
    if (written <= 0 || !closed)
    {
        (void)std::remove(temporary);
        return false;
    }
    (void)std::remove(path);
    return std::rename(temporary, path) == 0;
}

}  // namespace cyber::editor
