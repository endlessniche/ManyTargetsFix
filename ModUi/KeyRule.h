#pragma once

namespace KeyRule {
    inline constexpr int c_LeftButton = 0x01;
    inline constexpr int c_RightButton = 0x02;
    inline constexpr int c_Shift = 0x10;
    inline constexpr int c_Control = 0x11;
    inline constexpr int c_Alt = 0x12;
    inline constexpr int c_Escape = 0x1B;

    constexpr bool CanBeKey(int p_Key) {
        return p_Key > 0 && p_Key < 256 && p_Key != c_LeftButton && p_Key != c_RightButton && p_Key != c_Escape &&
            p_Key != c_Shift && p_Key != c_Control && p_Key != c_Alt;
    }
}
