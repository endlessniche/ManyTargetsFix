#pragma once

#include "GameCode.h"

#include <string>
#include <string_view>

namespace GameCode {
    inline constexpr std::string_view c_GameVersion = "3.300.0";

    inline std::string Mismatch(std::string_view p_What, std::string_view p_Detail = {}) {
        return Mismatch(p_What, p_Detail, c_GameVersion);
    }
}
