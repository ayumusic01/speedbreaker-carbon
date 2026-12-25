// SpeedBreaker runtime. GPL-3.0-or-later (see COPYING).
//
// Settings > Controls' footer legend: what the controller's buttons do on the
// row the cursor is on. The keyboard's rows: A sets a key, Y clears it, X
// puts the default back. The Controller rows (GitHub #27) take no Y: a row
// always has a button (assigning swaps, so none is ever unbound), so their
// legend leaves "Y: clear" out; their Reset to Default row takes only A.
// While a Controller row waits for a button, every button but Start is one
// it can take (LB, RB and B too: no page turn, no close), and Start cancels.
// Header only; tests/controller_split_test.cpp checks it.
#pragma once

#include "i18n.h"

namespace ui::controls
{
    enum class Row { Keyboard, Controller, ControllerReset, ControllerWaiting };

    constexpr const char* Legend(Row row)
    {
        switch (row)
        {
        case Row::Controller: return UI_TR("A: set button   X: default   LB RB: page   B: close", "A：设置按键   X：恢复默认   LB RB：翻页   B：关闭");
        case Row::ControllerReset: return UI_TR("A: reset   LB RB: page   B: close", "A：重置   LB RB：翻页   B：关闭");
        case Row::ControllerWaiting: return UI_TR("Any button: set   Start: cancel", "任意按键：设置   Start：取消");
        case Row::Keyboard: break;
        }
        return UI_TR("A: set key   Y: clear   X: default   LB RB: page   B: close", "A：设置按键   Y：清除   X：恢复默认   LB RB：翻页   B：关闭");
    }
}
