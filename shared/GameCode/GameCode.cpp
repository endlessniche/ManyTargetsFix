#include "GameCode.h"
#include "CodeMemory.h"
#include "PatternScan.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <Windows.h>
#include <winver.h>

#include <algorithm>
#include <climits>
#include <format>

#pragma comment(lib, "version.lib")

namespace GameCode {
    namespace {
        constexpr size_t c_MaxPattern = 512;
        constexpr size_t c_JumpLength = 5;

        int HexDigit(char c) {
            if (c >= '0' && c <= '9') {
                return c - '0';
            }

            if (c >= 'A' && c <= 'F') {
                return c - 'A' + 10;
            }

            if (c >= 'a' && c <= 'f') {
                return c - 'a' + 10;
            }

            return -1;
        }

        bool Matches(const uint8_t* p_Address, const int16_t* p_Pattern, size_t p_Size) {
            for (size_t i = 0; i < p_Size; ++i) {
                if (p_Pattern[i] >= 0 && p_Address[i] != p_Pattern[i]) {
                    return false;
                }
            }

            return true;
        }

        template <typename MatchFn>
        void ForEachMatch(const Section& p_Section, const int16_t* p_Pattern, size_t p_Size, MatchFn p_OnMatch) {
            PatternScan::ForEach(
                p_Section.Begin, p_Section.End() - p_Size, p_Pattern, p_Size,
                [p_Pattern, p_Size](const uint8_t* p_At) { return Matches(p_At, p_Pattern, p_Size); }, p_OnMatch
            );
        }

        const uint8_t* FindParsed(const Section& p_Section, const int16_t* p_Pattern, size_t p_Size) {
            if (p_Size == 0 || !p_Section.Begin || p_Section.Size < p_Size) {
                return nullptr;
            }

            const uint8_t* s_Found = nullptr;
            bool s_Again = false;

            ForEachMatch(p_Section, p_Pattern, p_Size, [&](const uint8_t* p_At) {
                s_Again = s_Found != nullptr;
                s_Found = p_At;
                return !s_Again;
            });

            return s_Again ? nullptr : s_Found;
        }

        CodeMemory::BytePatch Int32Patch(uint8_t* p_Address, int32_t p_Value) {
            CodeMemory::BytePatch s_Patch;
            s_Patch.At = p_Address;
            s_Patch.Size = sizeof(p_Value);
            memcpy(s_Patch.Original, p_Address, sizeof(p_Value));
            memcpy(s_Patch.Patched, &p_Value, sizeof(p_Value));
            return s_Patch;
        }

        CodeMemory::CodeBlock Block(uint8_t* p_Address, std::span<const uint8_t> p_Bytes) {
            return {p_Address, p_Bytes, 1, p_Bytes.size()};
        }
    }

    std::string GameVersion() {
        static const std::string s_Version = [] {
            std::wstring s_Path(1024, L'\0');
            const DWORD s_Length = GetModuleFileNameW(nullptr, s_Path.data(), static_cast<DWORD>(s_Path.size()));

            if (s_Length == 0 || s_Length >= s_Path.size()) {
                return std::string();
            }

            s_Path.resize(s_Length);
            DWORD s_Handle = 0;
            const DWORD s_Size = GetFileVersionInfoSizeW(s_Path.c_str(), &s_Handle);

            if (s_Size == 0) {
                return std::string();
            }

            std::vector<uint8_t> s_Data(s_Size);
            VS_FIXEDFILEINFO* s_Info = nullptr;
            UINT s_InfoSize = 0;

            if (!GetFileVersionInfoW(s_Path.c_str(), 0, s_Size, s_Data.data()) ||
                !VerQueryValueW(s_Data.data(), L"\\", reinterpret_cast<void**>(&s_Info), &s_InfoSize) || !s_Info ||
                s_InfoSize < sizeof(VS_FIXEDFILEINFO)) {
                return std::string();
            }

            std::string s_Text = std::format(
                "{}.{}.{}", HIWORD(s_Info->dwFileVersionMS), LOWORD(s_Info->dwFileVersionMS),
                HIWORD(s_Info->dwFileVersionLS)
            );

            if (LOWORD(s_Info->dwFileVersionLS) != 0) {
                s_Text += std::format(".{}", LOWORD(s_Info->dwFileVersionLS));
            }

            return s_Text;
        }();

        return s_Version;
    }

    std::string VersionNote(std::string_view p_TestedOn) {
        const std::string s_Game = GameVersion();

        if (s_Game.empty()) {
            return std::format("Game version unknown, last tested on {}.", p_TestedOn);
        }

        return std::format("Game {}, last tested on {}.", s_Game, p_TestedOn);
    }

    std::string Mismatch(std::string_view p_What, std::string_view p_Detail, std::string_view p_TestedOn) {
        return std::format(
            "{} didn't match{}{}. {}", p_What, p_Detail.empty() ? "" : ": ", p_Detail, VersionNote(p_TestedOn)
        );
    }

    std::string NoMemoryNear(std::string_view p_What) {
        return std::format(
            "No memory was free close enough to the game's code for {}. Restart the game to load it.", p_What
        );
    }

    bool FindSection(const void* p_Module, const char* p_Name, Section& p_Section) {
        const auto* s_Base = static_cast<const uint8_t*>(p_Module);
        const auto* s_Dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(s_Base);
        const auto* s_Nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(s_Base + s_Dos->e_lfanew);
        const auto* s_Header = IMAGE_FIRST_SECTION(s_Nt);

        for (WORD i = 0; i < s_Nt->FileHeader.NumberOfSections; ++i, ++s_Header) {
            if (strncmp(reinterpret_cast<const char*>(s_Header->Name), p_Name, IMAGE_SIZEOF_SHORT_NAME) == 0) {
                p_Section = {s_Base + s_Header->VirtualAddress, s_Header->Misc.VirtualSize};
                return true;
            }
        }

        return false;
    }

    bool GameText(Section& p_Text) {
        return FindSection(GetModuleHandleW(nullptr), ".text", p_Text);
    }

    bool GameImage(Section& p_Image) {
        const auto* s_Base = reinterpret_cast<const uint8_t*>(GetModuleHandleW(nullptr));
        const auto* s_Dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(s_Base);
        const auto* s_Nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(s_Base + s_Dos->e_lfanew);
        p_Image = {s_Base, s_Nt->OptionalHeader.SizeOfImage};
        return true;
    }

    bool GameSection(const char* p_Name, Section& p_Section) {
        return FindSection(GetModuleHandleW(nullptr), p_Name, p_Section);
    }

    size_t ParsePattern(std::string_view p_Pattern, int16_t* p_Out, size_t p_Max) {
        size_t s_Count = 0;
        size_t i = 0;

        while (i < p_Pattern.size()) {
            if (p_Pattern[i] == ' ') {
                ++i;
                continue;
            }

            if (s_Count >= p_Max || i + 1 >= p_Pattern.size()) {
                return 0;
            }

            if (p_Pattern[i] == '?' && p_Pattern[i + 1] == '?') {
                p_Out[s_Count++] = -1;
            }
            else {
                const int s_High = HexDigit(p_Pattern[i]);
                const int s_Low = HexDigit(p_Pattern[i + 1]);

                if (s_High < 0 || s_Low < 0) {
                    return 0;
                }

                p_Out[s_Count++] = static_cast<int16_t>(s_High * 16 + s_Low);
            }

            i += 2;
        }

        return s_Count;
    }

    const uint8_t* FindUnique(const Section& p_Section, std::string_view p_Pattern) {
        int16_t s_Pattern[c_MaxPattern];
        const size_t s_Size = ParsePattern(p_Pattern, s_Pattern, c_MaxPattern);
        return FindParsed(p_Section, s_Pattern, s_Size);
    }

    const uint8_t* FindUnique(const Section& p_Section, const int16_t* p_Pattern, size_t p_Size) {
        return FindParsed(p_Section, p_Pattern, p_Size);
    }

    const uint8_t* FindUnique(const Section& p_Section, const uint8_t* p_Bytes, size_t p_Size) {
        const auto* s_End = p_Section.End();
        const auto* s_First = std::search(p_Section.Begin, s_End, p_Bytes, p_Bytes + p_Size);

        if (s_First == s_End || std::search(s_First + 1, s_End, p_Bytes, p_Bytes + p_Size) != s_End) {
            return nullptr;
        }

        return s_First;
    }

    const uint8_t* FindFunction(const Section& p_Section, std::string_view p_Pattern) {
        int16_t s_Pattern[c_MaxPattern];
        const size_t s_Size = ParsePattern(p_Pattern, s_Pattern, c_MaxPattern);

        if (const uint8_t* s_Found = FindParsed(p_Section, s_Pattern, s_Size)) {
            return s_Found;
        }

        if (s_Size <= c_JumpLength + 8) {
            return nullptr;
        }

        s_Pattern[0] = 0xE9;

        for (size_t i = 1; i < c_JumpLength; ++i) {
            s_Pattern[i] = -1;
        }

        return FindParsed(p_Section, s_Pattern, s_Size);
    }

    const uint8_t* FindFirst(const Section& p_Section, std::string_view p_Pattern) {
        int16_t s_Pattern[c_MaxPattern];
        const size_t s_Size = ParsePattern(p_Pattern, s_Pattern, c_MaxPattern);

        if (s_Size == 0 || !p_Section.Begin || p_Section.Size < s_Size) {
            return nullptr;
        }

        const uint8_t* s_Found = nullptr;

        ForEachMatch(p_Section, s_Pattern, s_Size, [&](const uint8_t* p_At) {
            s_Found = p_At;
            return false;
        });

        return s_Found;
    }

    std::vector<const uint8_t*> FindAll(const Section& p_Section, std::string_view p_Pattern) {
        std::vector<const uint8_t*> s_Found;
        int16_t s_Pattern[c_MaxPattern];
        const size_t s_Size = ParsePattern(p_Pattern, s_Pattern, c_MaxPattern);

        if (s_Size == 0 || !p_Section.Begin || p_Section.Size < s_Size) {
            return s_Found;
        }

        ForEachMatch(p_Section, s_Pattern, s_Size, [&](const uint8_t* p_At) {
            s_Found.push_back(p_At);
            return true;
        });

        return s_Found;
    }

    std::vector<const uint8_t*> FindAll(const Section& p_Section, const int16_t* p_Pattern, size_t p_Size) {
        std::vector<const uint8_t*> s_Found;

        if (p_Size == 0 || !p_Section.Begin || p_Section.Size < p_Size) {
            return s_Found;
        }

        ForEachMatch(p_Section, p_Pattern, p_Size, [&](const uint8_t* p_At) {
            s_Found.push_back(p_At);
            return true;
        });

        return s_Found;
    }

    size_t CountMatches(const Section& p_Section, const int16_t* p_Pattern, size_t p_Size) {
        if (p_Size == 0 || !p_Section.Begin || p_Section.Size < p_Size) {
            return 0;
        }

        size_t s_Count = 0;

        ForEachMatch(p_Section, p_Pattern, p_Size, [&](const uint8_t*) {
            ++s_Count;
            return true;
        });

        return s_Count;
    }

    size_t CountMatches(const Section& p_Section, const uint8_t* p_Bytes, size_t p_Size) {
        if (p_Size == 0 || !p_Section.Begin || p_Section.Size < p_Size) {
            return 0;
        }

        size_t s_Count = 0;

        PatternScan::ForEachBytes(p_Section.Begin, p_Section.End() - p_Size, p_Bytes, p_Size, [&](const uint8_t*) {
            ++s_Count;
            return true;
        });

        return s_Count;
    }

    bool MatchesAt(const uint8_t* p_Address, std::string_view p_Pattern) {
        int16_t s_Pattern[c_MaxPattern];
        const size_t s_Size = ParsePattern(p_Pattern, s_Pattern, c_MaxPattern);
        return s_Size > 0 && Matches(p_Address, s_Pattern, s_Size);
    }

    bool MatchesAt(const uint8_t* p_Address, const int16_t* p_Pattern, size_t p_Size) {
        return Matches(p_Address, p_Pattern, p_Size);
    }

    bool Contains(const uint8_t* p_Begin, size_t p_Size, uint32_t p_Value) {
        for (const uint8_t* p = p_Begin; p + sizeof(p_Value) <= p_Begin + p_Size; ++p) {
            if (Read<uint32_t>(p) == p_Value) {
                return true;
            }
        }

        return false;
    }

    const uint8_t* RipTarget(const uint8_t* p_Instruction, size_t p_DisplacementOffset, size_t p_Length) {
        return p_Instruction + p_Length + Read<int32_t>(p_Instruction + p_DisplacementOffset);
    }

    bool Displacement(const uint8_t* p_InstructionEnd, const void* p_Target, int32_t& p_Displacement) {
        return CodeMemory::Displacement(p_InstructionEnd, p_Target, p_Displacement);
    }

    const uint8_t* FunctionStart(const uint8_t* p_Address) {
        DWORD64 s_ImageBase = 0;
        const auto* s_Function = RtlLookupFunctionEntry(reinterpret_cast<DWORD64>(p_Address), &s_ImageBase, nullptr);

        if (!s_Function) {
            return nullptr;
        }

        for (;;) {
            const auto* s_Unwind = reinterpret_cast<const uint8_t*>(s_ImageBase + s_Function->UnwindData);

            if (!((s_Unwind[0] >> 3) & UNW_FLAG_CHAININFO)) {
                break;
            }

            s_Function = reinterpret_cast<const RUNTIME_FUNCTION*>(s_Unwind + 4 + ((s_Unwind[2] + 1) & ~1) * 2);
        }

        return reinterpret_cast<const uint8_t*>(s_ImageBase + s_Function->BeginAddress);
    }

    bool FunctionBody(const uint8_t* p_Address, Section& p_Body) {
        DWORD64 s_ImageBase = 0;
        const auto* s_Function = RtlLookupFunctionEntry(reinterpret_cast<DWORD64>(p_Address), &s_ImageBase, nullptr);

        if (!s_Function) {
            return false;
        }

        p_Body = {
            reinterpret_cast<const uint8_t*>(s_ImageBase + s_Function->BeginAddress),
            static_cast<size_t>(s_Function->EndAddress - s_Function->BeginAddress)
        };

        return true;
    }

    uint8_t* AllocateNear(const uint8_t* p_Code, size_t p_Size) {
        return CodeMemory::AllocateNear(p_Code, p_Size);
    }

    uint8_t* MakeJumps(const uint8_t* p_Near, std::span<const void* const> p_Targets) {
        constexpr size_t c_JumpPage = 0x1000;
        constexpr uint8_t c_Jump[] = {0xFF, 0x25, 0x00, 0x00, 0x00, 0x00};

        if (p_Targets.empty() || p_Targets.size() * c_JumpStride > c_JumpPage) {
            return nullptr;
        }

        uint8_t* s_Page = AllocateNear(p_Near, c_JumpPage);

        if (!s_Page) {
            return nullptr;
        }

        for (size_t i = 0; i < p_Targets.size(); ++i) {
            const auto s_Target = reinterpret_cast<uint64_t>(p_Targets[i]);
            memcpy(s_Page + i * c_JumpStride, c_Jump, sizeof(c_Jump));
            memcpy(s_Page + i * c_JumpStride + sizeof(c_Jump), &s_Target, sizeof(s_Target));
        }

        DWORD s_OldProtect;

        if (!VirtualProtect(s_Page, c_JumpPage, PAGE_EXECUTE_READ, &s_OldProtect)) {
            VirtualFree(s_Page, 0, MEM_RELEASE);
            return nullptr;
        }

        FlushInstructionCache(GetCurrentProcess(), s_Page, c_JumpPage);
        return s_Page;
    }

    bool WriteCodeInt32(uint8_t* p_Address, int32_t p_Value) {
        const CodeMemory::BytePatch s_Patch = Int32Patch(p_Address, p_Value);
        return CodeMemory::WritePatches({&s_Patch, 1}, true);
    }

    bool WriteCode(std::span<const CodeWrite> p_Writes) {
        std::vector<CodeMemory::BytePatch> s_Patches;
        s_Patches.reserve(p_Writes.size());

        for (const CodeWrite& s_Write : p_Writes) {
            s_Patches.push_back(Int32Patch(s_Write.Address, s_Write.Value));
        }

        return CodeMemory::WritePatches(s_Patches, true);
    }

    bool WriteCode(uint8_t* p_Address, const uint8_t* p_Bytes, size_t p_Size) {
        const CodeMemory::CodeBlock s_Block = Block(p_Address, {p_Bytes, p_Size});
        return CodeMemory::WriteBlocks({&s_Block, 1});
    }

    bool ApplyPatches(const std::vector<Patch>& p_Patches, bool p_Patched) {
        std::vector<CodeMemory::CodeBlock> s_Blocks;
        s_Blocks.reserve(p_Patches.size());

        for (const Patch& s_Patch : p_Patches) {
            s_Blocks.push_back(Block(s_Patch.Address, p_Patched ? s_Patch.Patched : s_Patch.Original));
        }

        return CodeMemory::WriteBlocks(s_Blocks);
    }

    bool WriteBlock(uint8_t* p_Address, std::span<const uint8_t> p_Bytes, size_t p_GuardFrom, size_t p_GuardTo) {
        const CodeMemory::CodeBlock s_Block {p_Address, p_Bytes, p_GuardFrom, p_GuardTo};
        return CodeMemory::WriteBlocks({&s_Block, 1}, 1);
    }
}
