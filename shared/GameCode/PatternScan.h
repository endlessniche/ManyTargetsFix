#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace PatternScan {
    inline constexpr size_t c_MostAnchor = 256;

    struct Run {
        size_t At = 0;
        size_t Size = 0;
    };

    inline Run LongestFixedRun(const int16_t* p_Pattern, size_t p_Size) {
        Run s_Best;
        size_t s_Start = 0;

        for (size_t i = 0; i <= p_Size; ++i) {
            if (i == p_Size || p_Pattern[i] < 0) {
                if (i - s_Start > s_Best.Size) {
                    s_Best = {s_Start, i - s_Start};
                }

                s_Start = i + 1;
            }
        }

        s_Best.Size = std::min(s_Best.Size, c_MostAnchor);
        return s_Best;
    }

    template <typename CheckFn, typename MatchFn>
    void ForEachAnchored(
        const uint8_t* p_First, const uint8_t* p_Last, const uint8_t* p_Run, Run p_At, CheckFn p_Check,
        MatchFn p_OnMatch
    ) {
        const uint8_t* s_To = p_Last + p_At.At + p_At.Size;

        for (const uint8_t* s_At = p_First + p_At.At;;) {
            const uint8_t* s_Hit = std::search(s_At, s_To, p_Run, p_Run + p_At.Size);

            if (s_Hit == s_To) {
                return;
            }

            if (p_Check(s_Hit - p_At.At) && !p_OnMatch(s_Hit - p_At.At)) {
                return;
            }

            s_At = s_Hit + 1;
        }
    }

    template <typename CheckFn, typename MatchFn>
    void ForEach(
        const uint8_t* p_First, const uint8_t* p_Last, const int16_t* p_Pattern, size_t p_Size, CheckFn p_Check,
        MatchFn p_OnMatch
    ) {
        const Run s_Run = LongestFixedRun(p_Pattern, p_Size);

        if (s_Run.Size == 0) {
            for (const uint8_t* s_At = p_First; s_At <= p_Last; ++s_At) {
                if (p_Check(s_At) && !p_OnMatch(s_At)) {
                    return;
                }
            }

            return;
        }

        uint8_t s_Bytes[c_MostAnchor];

        for (size_t i = 0; i < s_Run.Size; ++i) {
            s_Bytes[i] = static_cast<uint8_t>(p_Pattern[s_Run.At + i]);
        }

        ForEachAnchored(p_First, p_Last, s_Bytes, s_Run, p_Check, p_OnMatch);
    }

    template <typename MatchFn>
    void ForEachBytes(
        const uint8_t* p_First, const uint8_t* p_Last, const uint8_t* p_Bytes, size_t p_Size, MatchFn p_OnMatch
    ) {
        ForEachAnchored(
            p_First, p_Last, p_Bytes, Run {0, std::min(p_Size, c_MostAnchor)},
            [p_Bytes, p_Size](const uint8_t* p_At) { return memcmp(p_At, p_Bytes, p_Size) == 0; }, p_OnMatch
        );
    }
}
