#include "ModUi.h"
#include "KeyRule.h"

#include <IPluginInterface.h>
#include <imgui_stdlib.h>

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <Windows.h>
#include <winver.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <format>
#include <iterator>
#include <vector>

#pragma comment(lib, "version.lib")

void ImTextInitClassifiers();

namespace ModUi {
    namespace {
        constexpr float c_LabelShare = 0.42f;
        constexpr float c_GameColumnEm = 6.0f;
        constexpr float c_TooltipEm = 22.0f;
        constexpr float c_EdgeMarginEm = 2.0f;
        constexpr float c_TopMarginEm = 6.0f;
        constexpr float c_MinControlEm = 3.0f;
        constexpr const char* c_GameOwn = " (the game's own)";
        constexpr uint64_t c_CaptureStaleMs = 500;

        enum class Kind {
            None,
            Switch,
            Row,
        };

        Kind g_Last = Kind::None;
        std::atomic<ImGuiID> g_CaptureId = 0;
        std::atomic<uint64_t> g_CaptureSeen = 0;
        bool g_DownAtCapture[256] {};

        struct Row {
            float X = 0.0f;
            float LabelWidth = 0.0f;
            float ControlWidth = 0.0f;
        };

        ZString Z(std::string_view p_Text) {
            return ZString(p_Text);
        }

        float SwitchIndent() {
            return ImGui::GetFrameHeight() + ImGui::GetStyle().ItemInnerSpacing.x;
        }

        float HelpWidth() {
            return ImGui::GetStyle().ItemSpacing.x + ImGui::CalcTextSize("(?)").x;
        }

        float TrailWidth(std::string_view p_Trail) {
            if (p_Trail.empty()) {
                return 0.0f;
            }

            const float s_Text = ImGui::CalcTextSize(p_Trail.data(), p_Trail.data() + p_Trail.size()).x;
            return ImGui::GetStyle().ItemSpacing.x + std::max(s_Text, ImGui::GetFontSize() * c_GameColumnEm);
        }

        ImVec4 HintColor() {
            return ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled);
        }

        void Wrapped(std::string_view p_Text, const ImVec4* p_Color, bool p_UnderSwitch) {
            const float s_Indent = p_UnderSwitch ? SwitchIndent() : 0.0f;

            if (s_Indent > 0.0f) {
                ImGui::Indent(s_Indent);
            }

            if (p_Color) {
                ImGui::PushStyleColor(ImGuiCol_Text, *p_Color);
            }

            ImGui::TextWrapped("%.*s", static_cast<int>(p_Text.size()), p_Text.data());

            if (p_Color) {
                ImGui::PopStyleColor();
            }

            if (s_Indent > 0.0f) {
                ImGui::Unindent(s_Indent);
            }
        }

        void AppliesHint(Applies p_When) {
            if (p_When == Applies::Now) {
                return;
            }

            const ImVec4 s_Color = HintColor();
            Wrapped(
                p_When == Applies::NextMission ? "From the next mission." : "From the next game start.", &s_Color,
                g_Last == Kind::Switch
            );
        }

        std::string FormatValue(const char* p_Format, double p_Value, bool p_Int) {
            char s_Buffer[96] {};

            if (p_Int) {
                std::snprintf(s_Buffer, sizeof(s_Buffer), p_Format, static_cast<int>(std::lround(p_Value)));
            }
            else {
                std::snprintf(s_Buffer, sizeof(s_Buffer), p_Format, p_Value);
            }

            return s_Buffer;
        }

        std::string TrimWhole(std::string p_Text) {
            const size_t s_Dot = p_Text.find('.');

            if (s_Dot == std::string::npos) {
                return p_Text;
            }

            size_t s_End = s_Dot + 1;

            while (s_End < p_Text.size() && p_Text[s_End] == '0') {
                ++s_End;
            }

            if (s_End == s_Dot + 1 || (s_End < p_Text.size() && std::isdigit(static_cast<unsigned char>(p_Text[s_End])))) {
                return p_Text;
            }

            p_Text.erase(s_Dot, s_End - s_Dot);
            return p_Text;
        }

        std::string GameText(const char* p_Format, const Extras& p_Extras, bool p_Int) {
            if (!p_Extras.GameValue) {
                return {};
            }

            return "game: " + TrimWhole(FormatValue(p_Format, *p_Extras.GameValue, p_Int));
        }

        bool LabelClick(const char* p_Label, float p_RightPad) {
            ImGui::SameLine(0.0f, ImGui::GetStyle().ItemInnerSpacing.x);
            ImGui::AlignTextToFramePadding();
            ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - p_RightPad);
            ImGui::TextUnformatted(p_Label);
            ImGui::PopTextWrapPos();
            return ImGui::IsItemClicked(ImGuiMouseButton_Left);
        }

        Row BeginRow(const char* p_Label, const Extras& p_Extras, float p_TrailWidth, bool p_Framed) {
            const ImGuiStyle& s_Style = ImGui::GetStyle();
            Row s_Row;
            s_Row.X = ImGui::GetCursorPosX();
            const float s_Avail = ImGui::GetContentRegionAvail().x;
            s_Row.LabelWidth = std::floor(s_Avail * c_LabelShare);
            const float s_Help = p_Extras.Help ? HelpWidth() : 0.0f;
            s_Row.ControlWidth = std::max(
                ImGui::GetFontSize() * c_MinControlEm, s_Avail - s_Row.LabelWidth - p_TrailWidth - s_Help
            );

            if (p_Framed) {
                ImGui::AlignTextToFramePadding();
            }

            ImGui::PushTextWrapPos(s_Row.X + s_Row.LabelWidth - s_Style.ItemSpacing.x);
            ImGui::TextUnformatted(p_Label);
            ImGui::PopTextWrapPos();
            ImGui::SameLine(s_Row.X + s_Row.LabelWidth);
            return s_Row;
        }

        void EndRow(std::string_view p_Trail, const Extras& p_Extras) {
            if (!p_Trail.empty()) {
                ImGui::SameLine();
                ImGui::TextDisabled("%.*s", static_cast<int>(p_Trail.size()), p_Trail.data());
            }

            if (p_Extras.Help) {
                Help(p_Extras.Help);
            }

            g_Last = Kind::Row;
            AppliesHint(p_Extras.When);
        }

        std::string WrapLines(std::string_view p_Text, float p_Width) {
            ImFont* s_Font = ImGui::GetFont();
            const float s_Size = ImGui::GetFontSize();
            const char* s_Begin = p_Text.data();
            const char* s_End = s_Begin + p_Text.size();
            std::string s_Out;

            while (s_Begin < s_End) {
                const char* s_Break = s_Font->CalcWordWrapPosition(s_Size, s_Begin, s_End, p_Width);

                if (s_Break <= s_Begin) {
                    s_Break = s_Begin + 1;
                }

                s_Out.append(s_Begin, s_Break);
                s_Begin = s_Break;

                while (s_Begin < s_End && (*s_Begin == ' ' || *s_Begin == '\t')) {
                    ++s_Begin;
                }

                if (s_Begin < s_End) {
                    s_Out += '\n';
                }
            }

            return s_Out;
        }

        int RadioCore(
            const char* p_Label, const std::vector<std::string>& p_Texts, int p_Selected, const Extras& p_Extras
        ) {
            const ImGuiStyle& s_Style = ImGui::GetStyle();
            const float s_Avail = ImGui::GetContentRegionAvail().x;
            const float s_Help = p_Extras.Help ? HelpWidth() : 0.0f;
            const float s_Column = s_Avail - std::floor(s_Avail * c_LabelShare) - s_Help;
            float s_Total = 0.0f;

            for (size_t i = 0; i < p_Texts.size(); ++i) {
                s_Total += ImGui::GetFrameHeight() + s_Style.ItemInnerSpacing.x +
                    ImGui::CalcTextSize(p_Texts[i].c_str()).x + (i > 0 ? s_Style.ItemSpacing.x : 0.0f);
            }

            int s_Chosen = -1;

            if (s_Total <= s_Column) {
                BeginRow(p_Label, p_Extras, 0.0f, true);

                for (size_t i = 0; i < p_Texts.size(); ++i) {
                    if (i > 0) {
                        ImGui::SameLine();
                    }

                    ImGui::PushID(static_cast<int>(i));

                    if (ImGui::RadioButton(p_Texts[i].c_str(), static_cast<int>(i) == p_Selected)) {
                        s_Chosen = static_cast<int>(i);
                    }

                    ImGui::PopID();
                }

                EndRow({}, p_Extras);
                return s_Chosen;
            }

            ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + s_Avail - s_Help);
            ImGui::TextUnformatted(p_Label);
            ImGui::PopTextWrapPos();

            if (p_Extras.Help) {
                Help(p_Extras.Help);
            }

            const float s_Indent = SwitchIndent();
            ImGui::Indent(s_Indent);

            for (size_t i = 0; i < p_Texts.size(); ++i) {
                ImGui::PushID(static_cast<int>(i));
                bool s_Click = ImGui::RadioButton("##option", static_cast<int>(i) == p_Selected);

                if (LabelClick(p_Texts[i].c_str(), 0.0f)) {
                    s_Click = true;
                }

                if (s_Click) {
                    s_Chosen = static_cast<int>(i);
                }

                ImGui::PopID();
            }

            ImGui::Unindent(s_Indent);
            g_Last = Kind::Row;
            AppliesHint(p_Extras.When);
            return s_Chosen;
        }

        int ComboCore(
            const char* p_Label, const std::vector<std::string>& p_Texts, int p_Selected, const std::string& p_Preview,
            const Extras& p_Extras
        ) {
            const Row s_Row = BeginRow(p_Label, p_Extras, 0.0f, true);
            ImGui::SetNextItemWidth(s_Row.ControlWidth);
            int s_Chosen = -1;

            if (ImGui::BeginCombo("##combo", p_Preview.c_str())) {
                for (size_t i = 0; i < p_Texts.size(); ++i) {
                    const bool s_Selected = static_cast<int>(i) == p_Selected;

                    if (ImGui::Selectable(p_Texts[i].c_str(), s_Selected)) {
                        s_Chosen = static_cast<int>(i);
                    }

                    if (s_Selected) {
                        ImGui::SetItemDefaultFocus();
                    }
                }

                ImGui::EndCombo();
            }

            EndRow({}, p_Extras);
            return s_Chosen;
        }

        std::vector<std::string> Texts(
            std::initializer_list<Option> p_Options, const Extras& p_Extras, int& p_Selected, int p_Value
        ) {
            std::vector<std::string> s_Texts;
            p_Selected = -1;
            int i = 0;

            for (const Option& s_Option : p_Options) {
                std::string s_Text = s_Option.Label;

                if (p_Extras.GameValue && std::lround(*p_Extras.GameValue) == s_Option.Value) {
                    s_Text += c_GameOwn;
                }

                if (s_Option.Value == p_Value) {
                    p_Selected = i;
                }

                s_Texts.push_back(std::move(s_Text));
                ++i;
            }

            return s_Texts;
        }

        std::vector<std::string> Texts(
            std::initializer_list<TextOption> p_Options, const Extras& p_Extras, int& p_Selected,
            const std::string& p_Value
        ) {
            std::vector<std::string> s_Texts;
            p_Selected = -1;
            int i = 0;

            for (const TextOption& s_Option : p_Options) {
                std::string s_Text = s_Option.Label;

                if (p_Extras.GameOption && std::strcmp(p_Extras.GameOption, s_Option.Value) == 0) {
                    s_Text += c_GameOwn;
                }

                if (p_Value == s_Option.Value) {
                    p_Selected = i;
                }

                s_Texts.push_back(std::move(s_Text));
                ++i;
            }

            return s_Texts;
        }

        bool IsKeyDown(int p_Key) {
            return (GetAsyncKeyState(p_Key) & 0x8000) != 0;
        }

        bool Capture(int& p_Key) {
            for (int i = 1; i < 256; ++i) {
                const bool s_Down = IsKeyDown(i);
                const bool s_Pressed = s_Down && !g_DownAtCapture[i];
                g_DownAtCapture[i] = s_Down;

                if (!s_Pressed) {
                    continue;
                }

                if (i == VK_ESCAPE) {
                    g_CaptureId = 0;
                    return false;
                }

                if (KeyRule::CanBeKey(i)) {
                    p_Key = i;
                    g_CaptureId = 0;
                    return true;
                }
            }

            return false;
        }
    }

    void Init() {
        ImTextInitClassifiers();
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

    std::string NotLoaded(std::string_view p_Reason) {
        return std::format("Not loaded: {}", p_Reason);
    }

    std::string Stopped(std::string_view p_Reason) {
        return std::format("Stopped: {} Restart the game to try again.", p_Reason);
    }

    std::string RunningSlower(std::string_view p_Reason) {
        return std::format("Running slower: {}", p_Reason);
    }

    std::string PartlyWorking(std::string_view p_Reason) {
        return std::format("Partly working: {}", p_Reason);
    }

    void MenuButton(const char* p_Icon, const char* p_Title, bool& p_Show) {
        std::string s_Label = p_Icon && *p_Icon ? std::string(p_Icon) + " " : std::string();

        for (const char* c = p_Title; *c; ++c) {
            s_Label += static_cast<char>(std::toupper(static_cast<unsigned char>(*c)));
        }

        if (ImGui::Button(s_Label.c_str())) {
            p_Show = !p_Show;
        }
    }

    Window::Window(const char* p_Icon, const char* p_Title, bool& p_Show, float p_WidthEm) {
        g_Last = Kind::None;

        if (!p_Show) {
            return;
        }

        const float s_Font = ImGui::GetFontSize();
        const float s_Width = std::floor(s_Font * p_WidthEm);
        ImGui::SetNextWindowSizeConstraints(ImVec2(s_Width, 0.0f), ImVec2(s_Width, FLT_MAX));

        const ImGuiViewport* s_View = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(
            ImVec2(
                s_View->WorkPos.x + s_View->WorkSize.x - s_Font * c_EdgeMarginEm,
                s_View->WorkPos.y + s_Font * c_TopMarginEm
            ),
            ImGuiCond_FirstUseEver, ImVec2(1.0f, 0.0f)
        );

        const std::string s_Name = p_Icon && *p_Icon ? std::string(p_Icon) + " " + p_Title : std::string(p_Title);
        m_Begun = true;
        m_Visible = ImGui::Begin(s_Name.c_str(), &p_Show, ImGuiWindowFlags_AlwaysAutoResize);

        if (m_Visible) {
            ImGui::PushTextWrapPos(0.0f);
        }
    }

    Window::~Window() {
        if (!m_Begun) {
            return;
        }

        if (m_Visible) {
            ImGui::PopTextWrapPos();
        }

        ImGui::End();
        g_Last = Kind::None;
    }

    SubOptions::SubOptions(bool p_ParentOn) : m_Disabled(!p_ParentOn), m_Indent(SwitchIndent()) {
        ImGui::Indent(m_Indent);

        if (m_Disabled) {
            ImGui::BeginDisabled();
        }

        g_Last = Kind::None;
    }

    SubOptions::~SubOptions() {
        if (m_Disabled) {
            ImGui::EndDisabled();
        }

        ImGui::Unindent(m_Indent);
        g_Last = Kind::None;
    }

    Disabled::Disabled(bool p_Disabled) : m_Disabled(p_Disabled) {
        if (m_Disabled) {
            ImGui::BeginDisabled();
        }
    }

    Disabled::~Disabled() {
        if (m_Disabled) {
            ImGui::EndDisabled();
        }
    }

    void Section(const char* p_Title) {
        ImGui::SeparatorText(p_Title);
        g_Last = Kind::None;
    }

    void Text(std::string_view p_Text) {
        Wrapped(p_Text, nullptr, false);
        g_Last = Kind::None;
    }

    void Hint(std::string_view p_Text) {
        const ImVec4 s_Color = HintColor();
        Wrapped(p_Text, &s_Color, g_Last == Kind::Switch);
    }

    void Problem(std::string_view p_Text) {
        Wrapped(p_Text, &c_ProblemColor, g_Last == Kind::Switch);
    }

    void Help(const char* p_Text) {
        ImGui::SameLine();
        ImGui::TextDisabled("(?)");

        if (ImGui::BeginItemTooltip()) {
            ImGui::PushTextWrapPos(ImGui::GetFontSize() * c_TooltipEm);
            ImGui::TextUnformatted(p_Text);
            ImGui::PopTextWrapPos();
            ImGui::EndTooltip();
        }
    }

    bool Switch(
        IPluginInterface& p_Plugin, const char* p_Key, const char* p_Label, bool& p_Value, const Extras& p_Extras
    ) {
        ImGui::PushID(p_Key);
        bool s_Changed = ImGui::Checkbox("##switch", &p_Value);

        if (LabelClick(p_Label, p_Extras.Help ? HelpWidth() : 0.0f)) {
            p_Value = !p_Value;
            s_Changed = true;
        }

        if (p_Extras.Help) {
            Help(p_Extras.Help);
        }

        ImGui::PopID();

        if (s_Changed) {
            p_Plugin.SetSettingBool(Z(p_Extras.Section), Z(p_Key), p_Value);
        }

        g_Last = Kind::Switch;
        AppliesHint(p_Extras.When);
        return s_Changed;
    }

    bool Radio(
        IPluginInterface& p_Plugin, const char* p_Key, const char* p_Label, std::initializer_list<Option> p_Options,
        int& p_Value, const Extras& p_Extras
    ) {
        int s_Selected = -1;
        const std::vector<std::string> s_Texts = Texts(p_Options, p_Extras, s_Selected, p_Value);
        ImGui::PushID(p_Key);
        const int s_Chosen = RadioCore(p_Label, s_Texts, s_Selected, p_Extras);
        ImGui::PopID();

        if (s_Chosen < 0 || s_Chosen == s_Selected) {
            return false;
        }

        p_Value = std::data(p_Options)[s_Chosen].Value;
        p_Plugin.SetSettingInt(Z(p_Extras.Section), Z(p_Key), p_Value);
        return true;
    }

    bool Radio(
        IPluginInterface& p_Plugin, const char* p_Key, const char* p_Label, std::initializer_list<TextOption> p_Options,
        std::string& p_Value, const Extras& p_Extras
    ) {
        int s_Selected = -1;
        const std::vector<std::string> s_Texts = Texts(p_Options, p_Extras, s_Selected, p_Value);
        ImGui::PushID(p_Key);
        const int s_Chosen = RadioCore(p_Label, s_Texts, s_Selected, p_Extras);
        ImGui::PopID();

        if (s_Chosen < 0 || s_Chosen == s_Selected) {
            return false;
        }

        p_Value = std::data(p_Options)[s_Chosen].Value;
        p_Plugin.SetSetting(Z(p_Extras.Section), Z(p_Key), Z(p_Value));
        return true;
    }

    bool Combo(
        IPluginInterface& p_Plugin, const char* p_Key, const char* p_Label, std::initializer_list<Option> p_Options,
        int& p_Value, const Extras& p_Extras
    ) {
        int s_Selected = -1;
        const std::vector<std::string> s_Texts = Texts(p_Options, p_Extras, s_Selected, p_Value);
        const std::string s_Preview = s_Selected >= 0 ? s_Texts[s_Selected] : std::to_string(p_Value);
        ImGui::PushID(p_Key);
        const int s_Chosen = ComboCore(p_Label, s_Texts, s_Selected, s_Preview, p_Extras);
        ImGui::PopID();

        if (s_Chosen < 0 || s_Chosen == s_Selected) {
            return false;
        }

        p_Value = std::data(p_Options)[s_Chosen].Value;
        p_Plugin.SetSettingInt(Z(p_Extras.Section), Z(p_Key), p_Value);
        return true;
    }

    bool Combo(
        IPluginInterface& p_Plugin, const char* p_Key, const char* p_Label, std::initializer_list<TextOption> p_Options,
        std::string& p_Value, const Extras& p_Extras
    ) {
        int s_Selected = -1;
        const std::vector<std::string> s_Texts = Texts(p_Options, p_Extras, s_Selected, p_Value);
        const std::string s_Preview = s_Selected >= 0 ? s_Texts[s_Selected] : p_Value;
        ImGui::PushID(p_Key);
        const int s_Chosen = ComboCore(p_Label, s_Texts, s_Selected, s_Preview, p_Extras);
        ImGui::PopID();

        if (s_Chosen < 0 || s_Chosen == s_Selected) {
            return false;
        }

        p_Value = std::data(p_Options)[s_Chosen].Value;
        p_Plugin.SetSetting(Z(p_Extras.Section), Z(p_Key), Z(p_Value));
        return true;
    }

    bool Slider(
        IPluginInterface& p_Plugin, const char* p_Key, const char* p_Label, float& p_Value, float p_Min, float p_Max,
        const char* p_Format, const Extras& p_Extras
    ) {
        const std::string s_Game = GameText(p_Format, p_Extras, false);
        ImGui::PushID(p_Key);
        const Row s_Row = BeginRow(p_Label, p_Extras, TrailWidth(s_Game), true);
        ImGui::SetNextItemWidth(s_Row.ControlWidth);
        const ImGuiSliderFlags s_Flags =
            ImGuiSliderFlags_AlwaysClamp | (p_Extras.Logarithmic ? ImGuiSliderFlags_Logarithmic : ImGuiSliderFlags_None);
        const bool s_Changed = ImGui::SliderFloat("##slider", &p_Value, p_Min, p_Max, p_Format, s_Flags);

        if (ImGui::IsItemDeactivatedAfterEdit()) {
            p_Plugin.SetSettingDouble(Z(p_Extras.Section), Z(p_Key), p_Value);
        }

        EndRow(s_Game, p_Extras);
        ImGui::PopID();
        return s_Changed;
    }

    bool Slider(
        IPluginInterface& p_Plugin, const char* p_Key, const char* p_Label, int& p_Value, int p_Min, int p_Max,
        const char* p_Format, const Extras& p_Extras
    ) {
        const std::string s_Game = GameText(p_Format, p_Extras, true);
        ImGui::PushID(p_Key);
        const Row s_Row = BeginRow(p_Label, p_Extras, TrailWidth(s_Game), true);
        ImGui::SetNextItemWidth(s_Row.ControlWidth);
        const ImGuiSliderFlags s_Flags =
            ImGuiSliderFlags_AlwaysClamp | (p_Extras.Logarithmic ? ImGuiSliderFlags_Logarithmic : ImGuiSliderFlags_None);
        const bool s_Changed = ImGui::SliderInt("##slider", &p_Value, p_Min, p_Max, p_Format, s_Flags);

        if (ImGui::IsItemDeactivatedAfterEdit()) {
            p_Plugin.SetSettingInt(Z(p_Extras.Section), Z(p_Key), p_Value);
        }

        EndRow(s_Game, p_Extras);
        ImGui::PopID();
        return s_Changed;
    }

    bool NumberField(
        const char* p_Id, const char* p_Label, double& p_Value, const char* p_Format, const char* p_Unit, bool* p_Done,
        const Extras& p_Extras
    ) {
        const bool s_HasUnit = p_Unit && *p_Unit;
        const std::string s_Game = p_Extras.GameValue
            ? "game: " + TrimWhole(FormatValue(p_Format, *p_Extras.GameValue, false)) + (s_HasUnit ? p_Unit : "")
            : std::string();
        const float s_Unit = s_HasUnit ? ImGui::GetStyle().ItemInnerSpacing.x + ImGui::CalcTextSize(p_Unit).x : 0.0f;
        ImGui::PushID(p_Id);
        const Row s_Row = BeginRow(p_Label, p_Extras, s_Unit + TrailWidth(s_Game), true);
        ImGui::SetNextItemWidth(s_Row.ControlWidth);
        const bool s_Changed = ImGui::InputDouble("##number", &p_Value, 0.0, 0.0, p_Format);

        if (p_Done) {
            *p_Done = ImGui::IsItemDeactivatedAfterEdit();
        }

        if (s_HasUnit) {
            ImGui::SameLine(0.0f, ImGui::GetStyle().ItemInnerSpacing.x);
            ImGui::TextUnformatted(p_Unit);
        }

        EndRow(s_Game, p_Extras);
        ImGui::PopID();
        return s_Changed;
    }

    bool Number(
        IPluginInterface& p_Plugin, const char* p_Key, const char* p_Label, double& p_Value, double p_Min, double p_Max,
        const char* p_Format, const char* p_Unit, const Extras& p_Extras
    ) {
        bool s_Done = false;
        const bool s_Changed = NumberField(p_Key, p_Label, p_Value, p_Format, p_Unit, &s_Done, p_Extras);

        if (s_Changed) {
            p_Value = std::clamp(p_Value, p_Min, p_Max);
        }

        if (s_Done) {
            p_Plugin.SetSettingDouble(Z(p_Extras.Section), Z(p_Key), p_Value);
        }

        return s_Changed;
    }

    bool Input(
        IPluginInterface& p_Plugin, const char* p_Key, const char* p_Label, std::string& p_Value,
        const Extras& p_Extras
    ) {
        ImGui::PushID(p_Key);
        const Row s_Row = BeginRow(p_Label, p_Extras, 0.0f, true);
        ImGui::SetNextItemWidth(s_Row.ControlWidth);
        const bool s_Changed = ImGui::InputText("##input", &p_Value);

        if (ImGui::IsItemDeactivatedAfterEdit()) {
            p_Plugin.SetSetting(Z(p_Extras.Section), Z(p_Key), Z(p_Value));
        }

        EndRow({}, p_Extras);
        ImGui::PopID();
        return s_Changed;
    }

    bool KeyPicker(
        IPluginInterface& p_Plugin, const char* p_Key, const char* p_Label, int& p_VirtualKey,
        const Extras& p_Extras
    ) {
        ImGui::PushID(p_Key);
        const ImGuiID s_Id = ImGui::GetID("##keypicker");
        BeginRow(p_Label, p_Extras, 0.0f, true);
        bool s_Changed = false;
        const uint64_t s_Now = GetTickCount64();

        if (g_CaptureId != 0 && s_Now - g_CaptureSeen > c_CaptureStaleMs) {
            g_CaptureId = 0;
        }

        if (g_CaptureId == s_Id) {
            g_CaptureSeen = s_Now;
            s_Changed = Capture(p_VirtualKey);
        }

        if (g_CaptureId == s_Id) {
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted("Press a key (Escape cancels)...");
        }
        else {
            ImGui::AlignTextToFramePadding();
            const std::string s_Name = p_VirtualKey > 0 ? KeyName(p_VirtualKey) : std::string("None");
            ImGui::TextUnformatted(s_Name.c_str());
            ImGui::SameLine();

            if (ImGui::Button(p_VirtualKey > 0 ? "Change" : "Set")) {
                for (int i = 0; i < 256; ++i) {
                    g_DownAtCapture[i] = IsKeyDown(i);
                }

                g_CaptureSeen = s_Now;
                g_CaptureId = s_Id;
            }

            if (p_VirtualKey > 0 && p_Extras.CanClear) {
                ImGui::SameLine();

                if (ImGui::Button("Clear")) {
                    p_VirtualKey = 0;
                    s_Changed = true;
                }
            }
        }

        if (s_Changed) {
            p_Plugin.SetSettingInt(Z(p_Extras.Section), Z(p_Key), p_VirtualKey);
        }

        EndRow({}, p_Extras);
        ImGui::PopID();
        return s_Changed;
    }

    bool IsCapturingKey() {
        return g_CaptureId != 0 && GetTickCount64() - g_CaptureSeen <= c_CaptureStaleMs;
    }

    std::string KeyName(int p_VirtualKey) {
        switch (p_VirtualKey) {
            case VK_MBUTTON: return "Middle mouse button";
            case VK_XBUTTON1: return "Mouse button 4";
            case VK_XBUTTON2: return "Mouse button 5";
            default: break;
        }

        const UINT s_ScanCode = MapVirtualKeyW(p_VirtualKey, MAPVK_VK_TO_VSC_EX);
        LONG s_Param = static_cast<LONG>(s_ScanCode & 0xFF) << 16;

        if ((s_ScanCode & 0xFF00) == 0xE000) {
            s_Param |= 1 << 24;
        }

        char s_Name[64] {};

        if (s_ScanCode != 0 && GetKeyNameTextA(s_Param, s_Name, sizeof(s_Name)) > 0) {
            return s_Name;
        }

        return std::format("Key {:#04x}", p_VirtualKey);
    }

    bool Button(const char* p_Label, bool p_Enabled, std::string_view p_WhyNot) {
        const std::string_view s_Full(p_Label);
        const size_t s_Hash = s_Full.find("##");
        const std::string_view s_Text = s_Full.substr(0, s_Hash);
        const std::string_view s_Id = s_Hash == std::string_view::npos ? s_Full : s_Full.substr(s_Hash + 2);
        const float s_Pad = ImGui::GetStyle().FramePadding.x * 2.0f;
        const float s_Avail = ImGui::GetContentRegionAvail().x;
        std::string s_Label;

        if (ImGui::CalcTextSize(s_Text.data(), s_Text.data() + s_Text.size()).x + s_Pad > s_Avail) {
            s_Label = WrapLines(s_Text, s_Avail - s_Pad);
        }
        else {
            s_Label = std::string(s_Text);
        }

        s_Label += "###";
        s_Label += s_Id;

        bool s_Clicked = false;
        {
            Disabled s_Disabled(!p_Enabled);
            s_Clicked = ImGui::Button(s_Label.c_str());
        }

        g_Last = Kind::None;

        if (!p_Enabled && !p_WhyNot.empty()) {
            Hint(p_WhyNot);
        }

        return s_Clicked;
    }

    bool ResetButton(bool p_Enabled) {
        return Button("Reset to the game's values##reset", p_Enabled);
    }

    void Value(const char* p_Label, std::string_view p_Value) {
        BeginRow(p_Label, {}, 0.0f, false);
        ImGui::TextUnformatted(p_Value.data(), p_Value.data() + p_Value.size());
        g_Last = Kind::Row;
    }

    bool BeginDebugInfo(std::string_view p_ModName, std::string_view p_Version, std::string_view p_TestedOn) {
        g_Last = Kind::None;
        ImGui::Spacing();

        if (!ImGui::TreeNode("Debug info")) {
            return false;
        }

        DebugLine(std::format("{} {}. {}", p_ModName, p_Version, VersionNote(p_TestedOn)));
        return true;
    }

    void EndDebugInfo() {
        ImGui::TreePop();
        g_Last = Kind::None;
    }

    void DebugLine(std::string_view p_Text) {
        const ImVec4 s_Color = HintColor();
        Wrapped(p_Text, &s_Color, false);
    }

    void Checks(std::span<const Check> p_Checks) {
        size_t s_Found = 0;

        for (const Check& s_Check : p_Checks) {
            if (s_Check.Found) {
                ++s_Found;
            }
        }

        DebugLine(std::format("Game code checks: {} of {} found.", s_Found, p_Checks.size()));

        for (const Check& s_Check : p_Checks) {
            if (s_Check.Found) {
                continue;
            }

            const std::string s_Line = s_Check.TurnsOff
                ? std::format("{} wasn't found, so {} is off.", s_Check.Name, s_Check.TurnsOff)
                : std::format("{} wasn't found.", s_Check.Name);
            Wrapped(s_Line, &c_ProblemColor, false);
        }
    }
}
