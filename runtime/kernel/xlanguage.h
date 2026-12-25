// SpeedBreaker runtime. GPL-3.0-or-later (see COPYING).
//
// Xbox 360 XLanguage values (Xenia's xbox.h enum XLanguage), reported by
// XGetLanguage and ExGetXConfigSetting(XCONFIG_USER_LANGUAGE).
//
// The Chinese (Traditional) GOD edition's boot checks that setting for
// kTChinese (8) to select its CHINESE_TRAD language table:
// LANGUAGES\CHINESE_TRAD_{GLOBAL,FRONTEND,INGAME}.BIN and SUBTITLES\*.sub,
// with _CHINESE_TRAD_ntsc.wmv falling back to the disc's English movies.
// The other builds report kEnglish (1), matching their USA/PAL executables.
#pragma once
#include <cstdint>

namespace kernel
{
#ifdef SB_GAME_CARBON_ZH
    constexpr uint32_t kXLanguage = 8; // kTChinese
#else
    constexpr uint32_t kXLanguage = 1; // kEnglish
#endif
}
