// Tests for the Chinese F1 settings menu's text: every non-ASCII character
// used in the translated UI sources is present in ui/ui_glyphs.inc, which
// ui.cpp feeds to ImFontGlyphRangesBuilder so the system CJK font's atlas
// cannot be missing a glyph for a translated label or description.
// Pass the runtime/ directory as argv[1].
#include <filesystem>
#include <fstream>
#include <iostream>
#include <set>
#include <sstream>
#include <string>
#include <vector>

static int g_failures = 0;
#define CHECK(cond, ...) do { if (!(cond)) { g_failures++; std::printf("  FAIL %s:%d: %s: ", __FILE__, __LINE__, #cond); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

namespace fs = std::filesystem;

static std::string Read(const fs::path& p)
{
    std::ifstream in(p, std::ios::binary);
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

static std::set<uint32_t> Codepoints(const std::string& utf8)
{
    std::set<uint32_t> out;
    size_t i = 0;
    while (i < utf8.size())
    {
        unsigned char c = static_cast<unsigned char>(utf8[i]);
        size_t n = c < 0x80 ? 1 : (c & 0xE0) == 0xC0 ? 2 : (c & 0xF0) == 0xE0 ? 3 : 4;
        if (i + n > utf8.size())
            break;
        uint32_t cp = c < 0x80 ? c : c & (0x7F >> n);
        for (size_t k = 1; k < n; k++)
            cp = (cp << 6) | (static_cast<unsigned char>(utf8[i + k]) & 0x3F);
        if (cp > 0x7F)
            out.insert(cp);
        i += n;
    }
    return out;
}

int main(int argc, char** argv)
{
    if (argc < 2)
    {
        std::fprintf(stderr, "usage: ui_localization_test <runtime dir>\n");
        return 2;
    }
    const fs::path rt = argv[1];
    const std::string i18n = Read(rt / "ui" / "i18n.h");
    CHECK(i18n.find("#if defined(SB_GAME_CARBON_ZH)") != std::string::npos
            && i18n.find("#define UI_TR(en, zh) zh") != std::string::npos,
        "i18n.h maps UI_TR to Chinese for SB_GAME_CARBON_ZH");

    std::vector<fs::path> sources = { rt / "user" / "settings.cpp", rt / "game" / "game_info.h",
                                      rt / "game" / "carbon" / "controller_layout.h" };
    for (const auto& e : fs::directory_iterator(rt / "ui"))
    {
        if (e.is_regular_file() && (e.path().extension() == ".cpp" || e.path().extension() == ".h")
            && e.path().filename() != "ui_glyphs.inc")
            sources.push_back(e.path());
    }
    std::set<uint32_t> used;
    for (const auto& p : sources)
        for (uint32_t cp : Codepoints(Read(p)))
            used.insert(cp);

    // The generated file holds one UTF-8 literal: constexpr const char kUiGlyphChars[] = "...";
    const std::string inc = Read(rt / "ui" / "ui_glyphs.inc");
    const size_t q1 = inc.find('"');
    const size_t q2 = inc.rfind('"');
    CHECK(q1 != std::string::npos && q2 > q1, "ui_glyphs.inc has a glyph literal");
    const std::set<uint32_t> covered = q2 > q1 ? Codepoints(inc.substr(q1 + 1, q2 - q1 - 1)) : std::set<uint32_t>{};

    size_t missing = 0;
    for (uint32_t cp : used)
        if (!covered.count(cp))
        {
            if (missing < 8)
                std::printf("  U+%04X not in ui_glyphs.inc\n", cp);
            missing++;
        }
    CHECK(missing == 0, "%zu of %zu non-ASCII characters missing from ui_glyphs.inc", missing, used.size());
    std::printf("ui_glyphs.inc covers %zu non-ASCII characters from %zu translated sources\n", covered.size(), sources.size());
    return g_failures ? 1 : 0;
}
