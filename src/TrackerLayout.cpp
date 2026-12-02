#include "TrackerLayout.h"
#include "GameCode.h"
#include "TestedVersion.h"

#include <algorithm>
#include <cmath>
#include <iterator>

namespace TrackerLayout {
    namespace {
        constexpr uint8_t c_UpdateSignature[] = {
            0x48, 0x89, 0x4C, 0x24, 0x08, 0x56, 0x41, 0x55, 0x48, 0x81, 0xEC, 0x98, 0x01, 0x00, 0x00, 0x48,
            0x8D, 0x71, 0x08, 0x4C, 0x8B, 0xE9, 0x48, 0x8B, 0x4E, 0x10,
        };

        constexpr uint8_t c_CheckSignature[] = {
            0x48, 0x89, 0x5C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x48, 0x89, 0x7C, 0x24, 0x20, 0x48,
            0x89, 0x4C, 0x24, 0x08, 0x55, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57, 0x48, 0x8D, 0x6C,
            0x24, 0xC9, 0x48, 0x81, 0xEC, 0xC0, 0x00, 0x00, 0x00, 0x48, 0x8B, 0x4A, 0x38, 0x4C, 0x8D, 0x7A,
            0x28,
        };

        constexpr int16_t c_ScoreSetup[] = {
            0xF3, 0x0F, 0x10, 0x35, -1, -1, -1, -1, 0x41, 0xBE, 0xFF, 0xFF, 0xFF, 0xFF, 0xF3, 0x0F,
            0x10, 0x3D, -1, -1, -1, -1,
        };

        constexpr size_t c_PenaltyLoad = 14;
        constexpr size_t c_PenaltyLoadSize = 8;

        constexpr int16_t c_ScoreAdd[] = {
            0x80, 0x7C, -1, -1, 0x00, 0x75, 0x04, 0xF3, 0x0F, 0x58, 0xC7, 0x0F, 0x2F, 0xC6, 0x73,
        };

        constexpr int16_t c_DistanceRead[] = {0xF3, 0x0F, 0x10, 0x44, -1, -1};
        constexpr size_t c_DistanceDisplacement = 5;
        constexpr int c_DistanceReads = 2;

        constexpr size_t c_ScoreWindow = 0x100;
        constexpr size_t c_CallWindow = 0x400;
        constexpr size_t c_LeaWindow = 0x30;
        constexpr float c_MaxPenalty = 1000.0f;

        const uint8_t* FindCheckCall(
            const GameCode::Section& p_Text, const uint8_t* p_Around, const uint8_t* p_Update, const uint8_t* p_Check
        ) {
            const uint8_t* s_Begin = p_Around - std::min(c_CallWindow, static_cast<size_t>(p_Around - p_Text.Begin));
            const uint8_t* s_End = p_Around + std::min(c_CallWindow, static_cast<size_t>(p_Text.End() - p_Around));
            const uint8_t* s_Call = nullptr;

            for (const uint8_t* p = s_Begin; p + 5 <= s_End; ++p) {
                if (p[0] != 0xE8 || GameCode::RipTarget(p, 1, 5) != p_Check || GameCode::FunctionStart(p) != p_Update) {
                    continue;
                }

                if (s_Call) {
                    return nullptr;
                }

                s_Call = p;
            }

            return s_Call;
        }

        bool StoreBefore(const uint8_t* p_Call, int& p_Base, int32_t& p_Displacement, const uint8_t*& p_Store) {
            for (const size_t s_Length : {6u, 5u}) {
                const uint8_t* q = p_Call - s_Length;
                uint8_t s_Rex = 0;
                size_t i = 0;

                if (q[i++] != 0xF3) {
                    continue;
                }

                if (s_Length == 6) {
                    if ((q[i] & 0xF0) != 0x40) {
                        continue;
                    }

                    s_Rex = q[i++];
                }

                if (q[i] != 0x0F || q[i + 1] != 0x11) {
                    continue;
                }

                const uint8_t s_ModRm = q[i + 2];

                if ((s_ModRm >> 6) != 1 || (s_ModRm & 7) == 4) {
                    continue;
                }

                p_Base = (s_ModRm & 7) | ((s_Rex & 1) << 3);
                p_Displacement = static_cast<int8_t>(q[i + 3]);
                p_Store = q;
                return true;
            }

            return false;
        }

        bool EntryLeaBefore(const uint8_t* p_Store, int p_Base, int32_t& p_Displacement) {
            for (const uint8_t* q = p_Store - 4; q >= p_Store - c_LeaWindow; --q) {
                if ((q[0] != 0x48 && q[0] != 0x49) || q[1] != 0x8D || (q[2] & 0xF8) != 0x50 || (q[2] & 7) == 4) {
                    continue;
                }

                if (((q[2] & 7) | ((q[0] & 1) << 3)) != p_Base) {
                    continue;
                }

                p_Displacement = static_cast<int8_t>(q[3]);
                return true;
            }

            return false;
        }

        bool DistanceFromCall(
            const GameCode::Section& p_Text, const uint8_t* p_Around, const uint8_t* p_Update, const uint8_t* p_Check,
            uint32_t& p_Offset
        ) {
            const uint8_t* s_Call = FindCheckCall(p_Text, p_Around, p_Update, p_Check);
            int s_Base = -1;
            int32_t s_Store = 0;
            int32_t s_Lea = 0;
            const uint8_t* s_StoreAt = nullptr;

            if (!s_Call || !StoreBefore(s_Call, s_Base, s_Store, s_StoreAt) || !EntryLeaBefore(s_StoreAt, s_Base, s_Lea)) {
                return false;
            }

            const int32_t s_Offset = s_Store - s_Lea;

            if (s_Offset <= 0) {
                return false;
            }

            p_Offset = static_cast<uint32_t>(s_Offset);
            return true;
        }
    }

    std::string Locate(void* p_Module, Layout& p_Layout) {
        GameCode::Section s_Text;

        if (!GameCode::FindSection(p_Module, ".text", s_Text)) {
            return "HITMAN3.exe has no .text section.";
        }

        const uint8_t* s_Update = GameCode::FindUnique(s_Text, c_UpdateSignature, sizeof(c_UpdateSignature));
        const uint8_t* s_Check = GameCode::FindUnique(s_Text, c_CheckSignature, sizeof(c_CheckSignature));

        if (!s_Update) {
            return GameCode::Mismatch("The target tracker");
        }

        if (!s_Check) {
            return GameCode::Mismatch("The target visibility check");
        }

        const uint8_t* s_Setup = GameCode::FindUnique(s_Text, c_ScoreSetup, std::size(c_ScoreSetup));

        if (!s_Setup || GameCode::FunctionStart(s_Setup) != s_Update) {
            return GameCode::Mismatch("The target tracker's choice of target");
        }

        const GameCode::Section s_Window = {
            s_Setup, std::min(c_ScoreWindow, static_cast<size_t>(s_Text.End() - s_Setup))
        };
        const uint8_t* s_Add = GameCode::FindUnique(s_Window, c_ScoreAdd, std::size(c_ScoreAdd));

        if (!s_Add) {
            return GameCode::Mismatch("The target tracker's choice of target");
        }

        int s_Reads = 0;
        uint8_t s_Distance = 0;

        for (const uint8_t* p = s_Setup; p + std::size(c_DistanceRead) <= s_Add; ++p) {
            if (!GameCode::MatchesAt(p, c_DistanceRead, std::size(c_DistanceRead))) {
                continue;
            }

            if (s_Reads > 0 && p[c_DistanceDisplacement] != s_Distance) {
                return GameCode::Mismatch("The target tracker's distance field");
            }

            s_Distance = p[c_DistanceDisplacement];
            ++s_Reads;
        }

        uint32_t s_FromCall = 0;

        if (s_Reads != c_DistanceReads || !DistanceFromCall(s_Text, s_Setup, s_Update, s_Check, s_FromCall) ||
            s_FromCall != s_Distance) {
            return GameCode::Mismatch("The target tracker's distance field");
        }

        const auto s_Penalty = GameCode::Read<float>(GameCode::RipTarget(s_Setup + c_PenaltyLoad, 4, c_PenaltyLoadSize));

        if (!std::isfinite(s_Penalty) || s_Penalty < 0.0f || s_Penalty > c_MaxPenalty) {
            return GameCode::Mismatch("The target tracker's penalty for unseen targets");
        }

        p_Layout.Update = const_cast<uint8_t*>(s_Update);
        p_Layout.Check = const_cast<uint8_t*>(s_Check);
        p_Layout.DistanceOffset = s_Distance;
        p_Layout.NotVisiblePenalty = s_Penalty;
        return {};
    }
}
