// SpeedBreaker runtime. GPL-3.0-or-later (see COPYING).
//
// Visible text of the F1 settings menu and its dialogs. The Chinese GOD
// edition (SB_GAME_CARBON_ZH) shows Simplified Chinese; the other builds keep
// the original English. UI_TR(en, zh) expands to a string literal so it works
// in constexpr option tables (user/settings.cpp) as well as at ImGui call sites.
#pragma once

#if defined(SB_GAME_CARBON_ZH)
#define SB_UI_CHINESE 1
#else
#define SB_UI_CHINESE 0
#endif

// No outer parentheses: UI_TR(...) may be adjacent to another string literal
// (e.g. UI_TR(...) SB_GAME_GAMMA_OFF), which C++ concatenates only when both
// sides are raw string literals.
#if SB_UI_CHINESE
#define UI_TR(en, zh) zh
#else
#define UI_TR(en, zh) en
#endif
