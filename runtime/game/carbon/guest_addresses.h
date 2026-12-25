// SpeedBreaker runtime. GPL-3.0-or-later (see COPYING).
//
// The Carbon runtime's guest addresses in the two editions it can run:
//   - the USA Collector's Edition (SB_GAME=carbon), whose addresses are the
//     canonical ones used in the source, comments and tests;
//   - the Chinese (Traditional) Games on Demand edition (SB_GAME=carbon_zh),
//     whose default.xex was recompiled separately with XenonRecomp.
//
// The two XEXs share most of their code but not every code offset, so a hook
// compiled for one edition would hit the wrong instruction, or read the wrong
// global, in the other. Forced into every runtime translation unit by
// runtime/CMakeLists.txt when SB_GAME=carbon_zh (never into the generated
// recompiler code, whose symbols are already the Chinese edition's).
//
// The code offsets come from aligning switch-table signatures between the two
// XEXs (config/carbon/switch_tables.toml and
// game-carbon-zh/survey/switch_tables.raw.toml) and were checked against the
// decrypted Chinese image and ppc-carbon-zh/. The data/.bss shift (-0x80) was
// checked against the generated code of the functions that use each global:
// sub_821F1F90/sub_821F24D0 (split flag), sub_82468080 (quantiser: ticks and
// seconds), sub_82452D30 (frame), sub_824F4E50 (front-end matrix cache),
// sub_826CD848 (EA mixer), sub_823B7F40 (controller layout). The rodata and
// import constants below 0x82100000 (0x82000988, 0x820103C0, 0x8204EC64,
// 0x820C8488) did not move.
#pragma once

// Forced into every runtime translation unit, including the vendored C files
// (qrcodegen.c), which do not use Carbon addresses.
#ifdef __cplusplus

#include <cstdint>

namespace carbon_guest
{
    // Translate a USA Collector's Edition guest address to this build's
    // edition. Identity for the USA build and Most Wanted.
    inline constexpr uint32_t Translate(uint32_t a)
    {
#ifdef SB_GAME_CARBON_ZH
        // Initialised/uninitialised data and code past the code region: the
        // Chinese executable's .data/.bss starts 0x80 bytes earlier.
        if (a >= 0x82A00000u)
            return a - 0x80u;
        // Code offsets, piecewise, from the aligned switch tables.
        if (a >= 0x8268B8E8u)
            return a - 0x120u;
        if (a >= 0x82549C3Cu)
            return a - 0x30u;
        // 0x82452DC4 (the frame's call of the quantiser) is 0x82452D7C in the
        // Chinese XEX; that settles the boundary between -0x38 and -0x48.
        if (a >= 0x82450000u)
            return a - 0x48u;
        if (a >= 0x8234C31Cu)
            return a - 0x38u;
        if (a >= 0x82330208u)
            return a - 0x48u;
        if (a >= 0x8230E720u)
            return a - 0x28u;
#endif
        return a;
    }
}

#define CARBON_GUEST(a) ::carbon_guest::Translate(a)

#ifdef SB_GAME_CARBON_ZH
// Recompiled function names used by the Carbon hooks. Names at or below
// 0x821D3568 did not move, so they need no alias. sub_824680C8 is an entry
// point 0x10 into the Chinese function sub_82468080 (verified by the frame's
// `bl 0x82468080` with lr 0x82452D7C).
#define sub_824463E8 sub_824463B0
#define __imp__sub_824463E8 __imp__sub_824463B0
#define sub_82446690 sub_82446658
#define __imp__sub_82446690 __imp__sub_82446658
#define sub_82447D58 sub_82447D20
#define __imp__sub_82447D58 __imp__sub_82447D20
#define sub_824680C8 sub_82468080
#define __imp__sub_824680C8 __imp__sub_82468080
#define sub_824F0418 sub_824F03D0
#define __imp__sub_824F0418 __imp__sub_824F03D0
#define sub_82505248 sub_82505200
#define __imp__sub_82505248 __imp__sub_82505200
#define sub_82529BE0 sub_82529B98
#define __imp__sub_82529BE0 __imp__sub_82529B98
#define sub_82601788 sub_82601758
#define __imp__sub_82601788 __imp__sub_82601758
#define sub_826CDBD0 sub_826CDAB0
#define __imp__sub_826CDBD0 __imp__sub_826CDAB0
#define sub_826DBBB0 sub_826DBA90
#define __imp__sub_826DBBB0 __imp__sub_826DBA90
#define sub_826E0088 sub_826DFF68
#define __imp__sub_826E0088 __imp__sub_826DFF68
#define sub_826E31B0 sub_826E3090
#define __imp__sub_826E31B0 __imp__sub_826E3090
#define sub_827C9E58 sub_827C9D38
#define __imp__sub_827C9E58 __imp__sub_827C9D38
#endif

#endif // __cplusplus
