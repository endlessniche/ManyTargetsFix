#include "CodeMemory.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <Windows.h>
#include <TlHelp32.h>

#include <climits>
#include <cstring>

namespace CodeMemory {
    namespace {
        constexpr uintptr_t c_Reach = 0x7F000000;
        constexpr size_t c_MostThreads = 4096;
        constexpr size_t c_CallSize = 5;
        constexpr int c_PatchTries = 200;

        using NextThreadFn = LONG(NTAPI*)(HANDLE, HANDLE, ACCESS_MASK, ULONG, ULONG, PHANDLE);
        constexpr LONG c_NoMoreEntries = static_cast<LONG>(0x8000001A);
        constexpr DWORD c_ListAccess = THREAD_QUERY_LIMITED_INFORMATION | SYNCHRONIZE;

        NextThreadFn NextThread() {
            static const NextThreadFn s_Next = [] {
                const HMODULE s_Ntdll = GetModuleHandleW(L"ntdll.dll");
                return s_Ntdll ? reinterpret_cast<NextThreadFn>(GetProcAddress(s_Ntdll, "NtGetNextThread")) : nullptr;
            }();

            return s_Next;
        }

        bool ListByProcess(DWORD p_Access, std::vector<OtherThread>& p_Threads) {
            const NextThreadFn s_Next = NextThread();

            if (!s_Next) {
                return false;
            }

            const DWORD s_Self = GetCurrentThreadId();
            HANDLE s_Previous = nullptr;
            bool s_PreviousKept = false;

            for (;;) {
                HANDLE s_Thread = nullptr;
                const LONG s_Status = s_Next(GetCurrentProcess(), s_Previous, p_Access | c_ListAccess, 0, 0, &s_Thread);

                if (s_Previous && !s_PreviousKept) {
                    CloseHandle(s_Previous);
                }

                if (s_Status == c_NoMoreEntries) {
                    return true;
                }

                if (s_Status < 0 || !s_Thread) {
                    CloseThreads(p_Threads);
                    return false;
                }

                const DWORD s_Id = GetThreadId(s_Thread);

                if (s_Id == 0) {
                    CloseHandle(s_Thread);
                    CloseThreads(p_Threads);
                    return false;
                }

                s_PreviousKept = s_Id != s_Self && WaitForSingleObject(s_Thread, 0) != WAIT_OBJECT_0;

                if (s_PreviousKept) {
                    p_Threads.push_back({s_Thread, s_Id});
                }

                s_Previous = s_Thread;
            }
        }

        bool ListBySnapshot(DWORD p_Access, std::vector<OtherThread>& p_Threads) {
            const HANDLE s_Snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);

            if (s_Snapshot == INVALID_HANDLE_VALUE) {
                return false;
            }

            const DWORD s_Process = GetCurrentProcessId();
            const DWORD s_Self = GetCurrentThreadId();
            THREADENTRY32 s_Entry {};
            s_Entry.dwSize = sizeof(s_Entry);

            if (Thread32First(s_Snapshot, &s_Entry)) {
                do {
                    if (s_Entry.th32OwnerProcessID != s_Process || s_Entry.th32ThreadID == s_Self) {
                        continue;
                    }

                    if (const HANDLE s_Thread = OpenThread(p_Access | c_ListAccess, FALSE, s_Entry.th32ThreadID)) {
                        p_Threads.push_back({s_Thread, s_Entry.th32ThreadID});
                    }
                } while (Thread32Next(s_Snapshot, &s_Entry));
            }

            CloseHandle(s_Snapshot);
            return true;
        }

        std::vector<HANDLE> SuspendOthers(std::vector<uint64_t>* p_Rips = nullptr, bool* p_Unknown = nullptr) {
            std::vector<HANDLE> s_Suspended;
            s_Suspended.reserve(c_MostThreads);

            if (p_Rips) {
                p_Rips->clear();
                p_Rips->reserve(c_MostThreads);
            }

            if (p_Unknown) {
                *p_Unknown = false;
            }

            std::vector<OtherThread> s_Threads;
            ListOtherThreads(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT, s_Threads);

            for (const OtherThread& s_Other : s_Threads) {
                const HANDLE s_Thread = s_Other.Handle;

                if (s_Suspended.size() == s_Suspended.capacity()) {
                    CloseHandle(s_Thread);
                    continue;
                }

                if (SuspendThread(s_Thread) == static_cast<DWORD>(-1)) {
                    CloseHandle(s_Thread);
                    continue;
                }

                CONTEXT s_Context {};
                s_Context.ContextFlags = CONTEXT_CONTROL;

                if (GetThreadContext(s_Thread, &s_Context)) {
                    if (p_Rips) {
                        p_Rips->push_back(s_Context.Rip);
                    }
                }
                else if (p_Unknown) {
                    *p_Unknown = true;
                }

                s_Suspended.push_back(s_Thread);
            }

            return s_Suspended;
        }

        void Resume(std::vector<HANDLE>& p_Threads) {
            for (const HANDLE s_Thread : p_Threads) {
                ResumeThread(s_Thread);
                CloseHandle(s_Thread);
            }

            p_Threads.clear();
        }
    }

    bool ListOtherThreads(uint32_t p_Access, std::vector<OtherThread>& p_Threads) {
        p_Threads.clear();
        return ListByProcess(p_Access, p_Threads) || ListBySnapshot(p_Access, p_Threads);
    }

    void CloseThreads(std::vector<OtherThread>& p_Threads) {
        for (const OtherThread& s_Thread : p_Threads) {
            CloseHandle(s_Thread.Handle);
        }

        p_Threads.clear();
    }

    bool Displacement(const uint8_t* p_End, const void* p_Target, int32_t& p_Out) {
        const int64_t s_Distance = reinterpret_cast<intptr_t>(p_Target) - reinterpret_cast<intptr_t>(p_End);

        if (s_Distance < INT32_MIN || s_Distance > INT32_MAX) {
            return false;
        }

        p_Out = static_cast<int32_t>(s_Distance);
        return true;
    }

    uint8_t* AllocateNear(const uint8_t* p_Code, size_t p_Size) {
        SYSTEM_INFO s_System;
        GetSystemInfo(&s_System);
        const uintptr_t s_Granularity = s_System.dwAllocationGranularity;
        const uintptr_t s_Code = reinterpret_cast<uintptr_t>(p_Code);
        const uintptr_t s_Low = s_Code > c_Reach ? s_Code - c_Reach : s_Granularity;
        const uintptr_t s_High = s_Code + c_Reach;

        for (uintptr_t s_Address = s_Code; s_Address < s_High;) {
            MEMORY_BASIC_INFORMATION s_Info;

            if (!VirtualQuery(reinterpret_cast<void*>(s_Address), &s_Info, sizeof(s_Info))) {
                break;
            }

            const uintptr_t s_RegionStart = reinterpret_cast<uintptr_t>(s_Info.BaseAddress);
            const uintptr_t s_RegionEnd = s_RegionStart + s_Info.RegionSize;

            if (s_Info.State == MEM_FREE) {
                const uintptr_t s_Start = (s_RegionStart + s_Granularity - 1) / s_Granularity * s_Granularity;

                if (s_Start + p_Size <= s_RegionEnd && s_Start + p_Size <= s_High) {
                    if (void* s_Memory = VirtualAlloc(
                        reinterpret_cast<void*>(s_Start), p_Size, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE
                    )) {
                        return static_cast<uint8_t*>(s_Memory);
                    }
                }
            }

            s_Address = s_RegionEnd;
        }

        for (uintptr_t s_Address = s_Code; s_Address > s_Low;) {
            MEMORY_BASIC_INFORMATION s_Info;

            if (!VirtualQuery(reinterpret_cast<void*>(s_Address), &s_Info, sizeof(s_Info))) {
                break;
            }

            const uintptr_t s_RegionStart = reinterpret_cast<uintptr_t>(
                s_Info.AllocationBase ? s_Info.AllocationBase : s_Info.BaseAddress
            );

            if (s_Info.State == MEM_FREE) {
                const uintptr_t s_RegionEnd = reinterpret_cast<uintptr_t>(s_Info.BaseAddress) + s_Info.RegionSize;
                const uintptr_t s_Start = (s_RegionEnd - p_Size) / s_Granularity * s_Granularity;

                if (s_Start >= reinterpret_cast<uintptr_t>(s_Info.BaseAddress) && s_Start >= s_Low) {
                    if (void* s_Memory = VirtualAlloc(
                        reinterpret_cast<void*>(s_Start), p_Size, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE
                    )) {
                        return static_cast<uint8_t*>(s_Memory);
                    }
                }
            }

            if (s_RegionStart <= s_Granularity) {
                break;
            }

            s_Address = s_RegionStart - 1;
        }

        return nullptr;
    }

    bool MakeRunnable(uint8_t* p_Page, size_t p_Size) {
        DWORD s_OldProtect;

        if (!VirtualProtect(p_Page, p_Size, PAGE_EXECUTE_READWRITE, &s_OldProtect)) {
            return false;
        }

        FlushInstructionCache(GetCurrentProcess(), p_Page, p_Size);
        return true;
    }

    bool PrepareCall(CallSite& p_Site, uint8_t* p_Call, const void* p_Expected, const void* p_Stub) {
        if (p_Call[0] != 0xE8) {
            return false;
        }

        p_Site.Call = p_Call;
        memcpy(&p_Site.Original, p_Call + 1, sizeof(p_Site.Original));
        return p_Call + c_CallSize + p_Site.Original == p_Expected &&
            Displacement(p_Call + c_CallSize, p_Stub, p_Site.Redirected);
    }

    bool CallsAre(std::span<const CallSite> p_Sites, bool p_Redirected) {
        for (const CallSite& s_Site : p_Sites) {
            int32_t s_Value;
            memcpy(&s_Value, s_Site.Call + 1, sizeof(s_Value));

            if (s_Site.Call[0] != 0xE8 || s_Value != (p_Redirected ? s_Site.Redirected : s_Site.Original)) {
                return false;
            }
        }

        return true;
    }

    bool WriteCalls(std::span<const CallSite> p_Sites, bool p_Redirect) {
        if (p_Sites.empty()) {
            return true;
        }

        std::vector<DWORD> s_OldProtect(p_Sites.size());

        for (size_t i = 0; i < p_Sites.size(); ++i) {
            if (!VirtualProtect(p_Sites[i].Call + 1, sizeof(int32_t), PAGE_EXECUTE_READWRITE, &s_OldProtect[i])) {
                for (size_t j = 0; j < i; ++j) {
                    DWORD s_Ignored;
                    VirtualProtect(p_Sites[j].Call + 1, sizeof(int32_t), s_OldProtect[j], &s_Ignored);
                }

                return false;
            }
        }

        std::vector<HANDLE> s_Suspended = SuspendOthers();

        for (const CallSite& s_Site : p_Sites) {
            const int32_t s_Value = p_Redirect ? s_Site.Redirected : s_Site.Original;
            memcpy(s_Site.Call + 1, &s_Value, sizeof(s_Value));
            FlushInstructionCache(GetCurrentProcess(), s_Site.Call, c_CallSize);
        }

        Resume(s_Suspended);

        for (size_t i = p_Sites.size(); i-- > 0;) {
            DWORD s_Ignored;
            VirtualProtect(p_Sites[i].Call + 1, sizeof(int32_t), s_OldProtect[i], &s_Ignored);
        }

        return true;
    }

    bool PatchesAre(std::span<const BytePatch> p_Patches, bool p_Patched) {
        for (const BytePatch& s_Patch : p_Patches) {
            if (!s_Patch.At || !s_Patch.Size || s_Patch.Size > c_MostPatchBytes ||
                memcmp(s_Patch.At, p_Patched ? s_Patch.Patched : s_Patch.Original, s_Patch.Size) != 0) {
                return false;
            }
        }

        return true;
    }

    bool WritePatches(std::span<const BytePatch> p_Patches, bool p_Patch) {
        if (p_Patches.empty()) {
            return true;
        }

        std::vector<DWORD> s_OldProtect(p_Patches.size());

        for (size_t i = 0; i < p_Patches.size(); ++i) {
            if (p_Patches[i].Size > c_MostPatchBytes ||
                !VirtualProtect(p_Patches[i].At, p_Patches[i].Size, PAGE_EXECUTE_READWRITE, &s_OldProtect[i])) {
                for (size_t j = 0; j < i; ++j) {
                    DWORD s_Ignored;
                    VirtualProtect(p_Patches[j].At, p_Patches[j].Size, s_OldProtect[j], &s_Ignored);
                }

                return false;
            }
        }

        std::vector<uint64_t> s_Rips;
        bool s_Written = false;

        for (int s_Try = 0; s_Try < c_PatchTries && !s_Written; ++s_Try) {
            bool s_Unknown = false;
            std::vector<HANDLE> s_Suspended = SuspendOthers(&s_Rips, &s_Unknown);
            bool s_Clear = !s_Unknown;

            for (const uint64_t s_Rip : s_Rips) {
                for (const BytePatch& s_Patch : p_Patches) {
                    const auto s_At = reinterpret_cast<uint64_t>(s_Patch.At);

                    if (s_Rip > s_At && s_Rip < s_At + s_Patch.Size) {
                        s_Clear = false;
                    }
                }
            }

            if (s_Clear) {
                for (const BytePatch& s_Patch : p_Patches) {
                    memcpy(s_Patch.At, p_Patch ? s_Patch.Patched : s_Patch.Original, s_Patch.Size);
                    FlushInstructionCache(GetCurrentProcess(), s_Patch.At, s_Patch.Size);
                }

                s_Written = true;
            }

            Resume(s_Suspended);

            if (!s_Written) {
                Sleep(1);
            }
        }

        for (size_t i = p_Patches.size(); i-- > 0;) {
            DWORD s_Ignored;
            VirtualProtect(p_Patches[i].At, p_Patches[i].Size, s_OldProtect[i], &s_Ignored);
        }

        return s_Written;
    }

    bool WriteBlocks(std::span<const CodeBlock> p_Blocks, int p_Tries) {
        if (p_Blocks.empty()) {
            return true;
        }

        std::vector<DWORD> s_OldProtect(p_Blocks.size());

        for (size_t i = 0; i < p_Blocks.size(); ++i) {
            if (!p_Blocks[i].At || p_Blocks[i].Bytes.empty() ||
                !VirtualProtect(p_Blocks[i].At, p_Blocks[i].Bytes.size(), PAGE_EXECUTE_READWRITE, &s_OldProtect[i])) {
                for (size_t j = 0; j < i; ++j) {
                    DWORD s_Ignored;
                    VirtualProtect(p_Blocks[j].At, p_Blocks[j].Bytes.size(), s_OldProtect[j], &s_Ignored);
                }

                return false;
            }
        }

        std::vector<uint64_t> s_Rips;
        bool s_Written = false;

        for (int s_Try = 0; s_Try < p_Tries && !s_Written; ++s_Try) {
            bool s_Unknown = false;
            std::vector<HANDLE> s_Suspended = SuspendOthers(&s_Rips, &s_Unknown);
            bool s_Clear = !s_Unknown;

            for (const uint64_t s_Rip : s_Rips) {
                for (const CodeBlock& s_Block : p_Blocks) {
                    const auto s_At = reinterpret_cast<uint64_t>(s_Block.At);

                    if (s_Rip >= s_At + s_Block.GuardFrom && s_Rip < s_At + s_Block.GuardTo) {
                        s_Clear = false;
                    }
                }
            }

            if (s_Clear) {
                for (const CodeBlock& s_Block : p_Blocks) {
                    memcpy(s_Block.At, s_Block.Bytes.data(), s_Block.Bytes.size());
                    FlushInstructionCache(GetCurrentProcess(), s_Block.At, s_Block.Bytes.size());
                }

                s_Written = true;
            }

            Resume(s_Suspended);

            if (!s_Written && s_Try + 1 < p_Tries) {
                Sleep(1);
            }
        }

        for (size_t i = p_Blocks.size(); i-- > 0;) {
            DWORD s_Ignored;
            VirtualProtect(p_Blocks[i].At, p_Blocks[i].Bytes.size(), s_OldProtect[i], &s_Ignored);
        }

        return s_Written;
    }
}
