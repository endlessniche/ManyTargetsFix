#include "GameCode.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <Windows.h>

#include <MinHook.h>

#include <cctype>
#include <format>

namespace GameCode {
    namespace {
        constexpr int c_UnhookWaits = 200;
        constexpr DWORD c_UnhookWaitMs = 10;
    }

    std::string Hook(void* p_Target, void* p_Detour, void** p_Original, std::string_view p_Name, NoMemory p_NoMemory) {
        const MH_STATUS s_Init = MH_Initialize();

        if (s_Init != MH_OK && s_Init != MH_ERROR_ALREADY_INITIALIZED) {
            return std::format("MinHook could not start ({}).", MH_StatusToString(s_Init));
        }

        MH_STATUS s_Status = MH_CreateHook(p_Target, p_Detour, p_Original);

        if (s_Status == MH_OK) {
            s_Status = MH_EnableHook(p_Target);
        }

        if (s_Status != MH_OK) {
            MH_RemoveHook(p_Target);

            if (s_Status == MH_ERROR_MEMORY_ALLOC && p_NoMemory == NoMemory::AskRestart) {
                std::string s_Name(p_Name);
                s_Name[0] = static_cast<char>(std::tolower(static_cast<unsigned char>(s_Name[0])));
                return NoMemoryNear(std::format("the hook on {}", s_Name));
            }

            return std::format("{} could not be hooked ({}).", p_Name, MH_StatusToString(s_Status));
        }

        return {};
    }

    void WaitForCalls(const std::atomic<int32_t>& p_Calls) {
        for (int i = 0; i < c_UnhookWaits && p_Calls > 0; ++i) {
            Sleep(c_UnhookWaitMs);
        }
    }

    void Unhook(void* p_Target, const std::atomic<int32_t>& p_Calls) {
        if (!p_Target) {
            return;
        }

        MH_DisableHook(p_Target);
        WaitForCalls(p_Calls);
        MH_RemoveHook(p_Target);
    }

    void Unhook(std::initializer_list<void*> p_Targets, const std::atomic<int32_t>& p_Calls) {
        for (void* s_Target : p_Targets) {
            if (s_Target) {
                MH_DisableHook(s_Target);
            }
        }

        WaitForCalls(p_Calls);

        for (void* s_Target : p_Targets) {
            if (s_Target) {
                MH_RemoveHook(s_Target);
            }
        }
    }
}
