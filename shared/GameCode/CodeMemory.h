#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace CodeMemory {
    struct CallSite {
        uint8_t* Call = nullptr;
        int32_t Original = 0;
        int32_t Redirected = 0;
    };

    struct OtherThread {
        void* Handle = nullptr;
        uint32_t Id = 0;
    };

    bool ListOtherThreads(uint32_t p_Access, std::vector<OtherThread>& p_Threads);
    void CloseThreads(std::vector<OtherThread>& p_Threads);

    uint8_t* AllocateNear(const uint8_t* p_Code, size_t p_Size);
    bool MakeRunnable(uint8_t* p_Page, size_t p_Size);
    bool Displacement(const uint8_t* p_End, const void* p_Target, int32_t& p_Out);

    bool PrepareCall(CallSite& p_Site, uint8_t* p_Call, const void* p_Expected, const void* p_Stub);
    bool CallsAre(std::span<const CallSite> p_Sites, bool p_Redirected);
    bool WriteCalls(std::span<const CallSite> p_Sites, bool p_Redirect);

    inline constexpr size_t c_MostPatchBytes = 16;

    struct BytePatch {
        uint8_t* At = nullptr;
        size_t Size = 0;
        uint8_t Original[c_MostPatchBytes] {};
        uint8_t Patched[c_MostPatchBytes] {};
    };

    bool PatchesAre(std::span<const BytePatch> p_Patches, bool p_Patched);
    bool WritePatches(std::span<const BytePatch> p_Patches, bool p_Patch);

    struct CodeBlock {
        uint8_t* At = nullptr;
        std::span<const uint8_t> Bytes;
        size_t GuardFrom = 1;
        size_t GuardTo = 0;
    };

    inline constexpr int c_MostTries = 200;

    bool WriteBlocks(std::span<const CodeBlock> p_Blocks, int p_Tries = c_MostTries);
}
