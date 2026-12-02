#pragma once

#include <cstdint>
#include <string>

namespace TrackerLayout {
    struct Layout {
        uint8_t* Update = nullptr;
        uint8_t* Check = nullptr;
        uint32_t DistanceOffset = 0;
        float NotVisiblePenalty = 0.0f;
    };

    std::string Locate(void* p_Module, Layout& p_Layout);
}
