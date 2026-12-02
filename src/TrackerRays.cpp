#include "TrackerRays.h"
#include "GameCode.h"
#include "TrackerLayout.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <Windows.h>

#include <atomic>
#include <cmath>
#include <limits>

namespace TrackerRays {
    namespace {
        constexpr float c_SafetyMargin = 10.0f;
        constexpr float c_NoCutoff = std::numeric_limits<float>::infinity();

        using TrackerUpdateFn = void(*)(void*);
        using TargetCheckFn = void(*)(void*, uint8_t*);

        void* g_TrackerUpdateTarget = nullptr;
        void* g_TargetCheckTarget = nullptr;
        TrackerUpdateFn g_TrackerUpdateOriginal = nullptr;
        TargetCheckFn g_TargetCheckOriginal = nullptr;
        TrackerLayout::Layout g_Layout;

        std::atomic<bool> g_Enabled = false;
        std::atomic<float> g_NextCutoff = c_NoCutoff;
        std::atomic<uint32_t> g_LastTargets = 0;
        std::atomic<uint32_t> g_LastSkipped = 0;
        std::atomic<int32_t> g_Calls = 0;

        thread_local bool t_InTrackerUpdate = false;
        thread_local bool t_Skip = false;
        thread_local float t_Cutoff = c_NoCutoff;
        thread_local float t_Nearest = c_NoCutoff;
        thread_local float t_SecondNearest = c_NoCutoff;
        thread_local uint32_t t_Targets = 0;
        thread_local uint32_t t_Skipped = 0;

        void Detour_TrackerUpdate(void* p_Manager) {
            GameCode::CallGuard s_Guard(g_Calls);

            t_InTrackerUpdate = true;
            t_Skip = g_Enabled;
            t_Cutoff = g_NextCutoff;
            t_Nearest = c_NoCutoff;
            t_SecondNearest = c_NoCutoff;
            t_Targets = 0;
            t_Skipped = 0;

            g_TrackerUpdateOriginal(p_Manager);

            t_InTrackerUpdate = false;
            g_NextCutoff = std::isfinite(t_SecondNearest)
                ? t_SecondNearest + g_Layout.NotVisiblePenalty + c_SafetyMargin
                : c_NoCutoff;
            g_LastTargets = t_Targets;
            g_LastSkipped = t_Skipped;
        }

        void Detour_TargetCheck(void* p_Unused, uint8_t* p_Entry) {
            GameCode::CallGuard s_Guard(g_Calls);

            if (t_InTrackerUpdate) {
                const auto s_Distance = GameCode::Read<float>(p_Entry + g_Layout.DistanceOffset);
                ++t_Targets;

                if (s_Distance < t_Nearest) {
                    t_SecondNearest = t_Nearest;
                    t_Nearest = s_Distance;
                }
                else if (s_Distance < t_SecondNearest) {
                    t_SecondNearest = s_Distance;
                }

                if (t_Skip && s_Distance > t_Cutoff) {
                    ++t_Skipped;
                    return;
                }
            }

            g_TargetCheckOriginal(p_Unused, p_Entry);
        }
    }

    std::string Install() {
        if (g_TrackerUpdateTarget) {
            return {};
        }

        TrackerLayout::Layout s_Layout;

        if (std::string s_Error = TrackerLayout::Locate(GetModuleHandleW(nullptr), s_Layout); !s_Error.empty()) {
            return s_Error;
        }

        g_Layout = s_Layout;

        if (std::string s_Error = GameCode::Hook(
            s_Layout.Check, reinterpret_cast<void*>(&Detour_TargetCheck),
            reinterpret_cast<void**>(&g_TargetCheckOriginal), "The target visibility check",
            GameCode::NoMemory::AskRestart
        ); !s_Error.empty()) {
            return s_Error;
        }

        g_TargetCheckTarget = s_Layout.Check;

        if (std::string s_Error = GameCode::Hook(
            s_Layout.Update, reinterpret_cast<void*>(&Detour_TrackerUpdate),
            reinterpret_cast<void**>(&g_TrackerUpdateOriginal), "The target tracker", GameCode::NoMemory::AskRestart
        ); !s_Error.empty()) {
            Uninstall();
            return s_Error;
        }

        g_TrackerUpdateTarget = s_Layout.Update;
        return {};
    }

    void Uninstall() {
        GameCode::Unhook({g_TrackerUpdateTarget, g_TargetCheckTarget}, g_Calls);
        g_TrackerUpdateTarget = nullptr;
        g_TargetCheckTarget = nullptr;
    }

    bool IsInstalled() {
        return g_TrackerUpdateTarget != nullptr;
    }

    void SetEnabled(bool p_Enabled) {
        g_Enabled = p_Enabled;
    }

    uint32_t LastTargets() {
        return g_LastTargets;
    }

    uint32_t LastSkipped() {
        return g_LastSkipped;
    }
}
