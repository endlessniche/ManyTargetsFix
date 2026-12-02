#pragma once

#include <imgui.h>

#include <cstdint>
#include <initializer_list>
#include <optional>
#include <span>
#include <string>
#include <string_view>

class IPluginInterface;

namespace ModUi {
    inline constexpr float c_PlayerWidth = 30.0f;
    inline constexpr float c_ToolWidth = 46.0f;
    inline constexpr const char* c_Section = "general";
    inline constexpr ImVec4 c_ProblemColor = {1.0f, 0.72f, 0.3f, 1.0f};

    enum class Applies {
        Now,
        NextMission,
        NextGameStart,
    };

    struct Extras {
        const char* Help = nullptr;
        Applies When = Applies::Now;
        std::optional<double> GameValue;
        const char* GameOption = nullptr;
        const char* Section = c_Section;
        bool Logarithmic = false;
        bool CanClear = true;
    };

    struct Option {
        const char* Label = nullptr;
        int Value = 0;
    };

    struct TextOption {
        const char* Label = nullptr;
        const char* Value = nullptr;
    };

    struct Check {
        const char* Name = nullptr;
        bool Found = false;
        const char* TurnsOff = nullptr;
    };

    void Init();

    std::string GameVersion();
    std::string VersionNote(std::string_view p_TestedOn);
    std::string NotLoaded(std::string_view p_Reason);
    std::string Stopped(std::string_view p_Reason);
    std::string RunningSlower(std::string_view p_Reason);
    std::string PartlyWorking(std::string_view p_Reason);

    void MenuButton(const char* p_Icon, const char* p_Title, bool& p_Show);

    class Window {
    public:
        Window(const char* p_Icon, const char* p_Title, bool& p_Show, float p_WidthEm = c_PlayerWidth);
        ~Window();
        Window(const Window&) = delete;
        Window& operator=(const Window&) = delete;

        explicit operator bool() const {
            return m_Visible;
        }

    private:
        bool m_Begun = false;
        bool m_Visible = false;
    };

    class SubOptions {
    public:
        explicit SubOptions(bool p_ParentOn);
        ~SubOptions();
        SubOptions(const SubOptions&) = delete;
        SubOptions& operator=(const SubOptions&) = delete;

    private:
        bool m_Disabled = false;
        float m_Indent = 0.0f;
    };

    class Disabled {
    public:
        explicit Disabled(bool p_Disabled);
        ~Disabled();
        Disabled(const Disabled&) = delete;
        Disabled& operator=(const Disabled&) = delete;

    private:
        bool m_Disabled = false;
    };

    void Section(const char* p_Title);
    void Text(std::string_view p_Text);
    void Hint(std::string_view p_Text);
    void Problem(std::string_view p_Text);
    void Help(const char* p_Text);

    bool Switch(
        IPluginInterface& p_Plugin, const char* p_Key, const char* p_Label, bool& p_Value, const Extras& p_Extras = {}
    );

    bool Radio(
        IPluginInterface& p_Plugin, const char* p_Key, const char* p_Label, std::initializer_list<Option> p_Options,
        int& p_Value, const Extras& p_Extras = {}
    );

    bool Radio(
        IPluginInterface& p_Plugin, const char* p_Key, const char* p_Label, std::initializer_list<TextOption> p_Options,
        std::string& p_Value, const Extras& p_Extras = {}
    );

    bool Combo(
        IPluginInterface& p_Plugin, const char* p_Key, const char* p_Label, std::initializer_list<Option> p_Options,
        int& p_Value, const Extras& p_Extras = {}
    );

    bool Combo(
        IPluginInterface& p_Plugin, const char* p_Key, const char* p_Label, std::initializer_list<TextOption> p_Options,
        std::string& p_Value, const Extras& p_Extras = {}
    );

    bool Slider(
        IPluginInterface& p_Plugin, const char* p_Key, const char* p_Label, float& p_Value, float p_Min, float p_Max,
        const char* p_Format, const Extras& p_Extras = {}
    );

    bool Slider(
        IPluginInterface& p_Plugin, const char* p_Key, const char* p_Label, int& p_Value, int p_Min, int p_Max,
        const char* p_Format, const Extras& p_Extras = {}
    );

    bool NumberField(
        const char* p_Id, const char* p_Label, double& p_Value, const char* p_Format, const char* p_Unit,
        bool* p_Done = nullptr, const Extras& p_Extras = {}
    );

    bool Number(
        IPluginInterface& p_Plugin, const char* p_Key, const char* p_Label, double& p_Value, double p_Min, double p_Max,
        const char* p_Format, const char* p_Unit, const Extras& p_Extras = {}
    );

    bool Input(
        IPluginInterface& p_Plugin, const char* p_Key, const char* p_Label, std::string& p_Value,
        const Extras& p_Extras = {}
    );

    bool KeyPicker(
        IPluginInterface& p_Plugin, const char* p_Key, const char* p_Label, int& p_VirtualKey,
        const Extras& p_Extras = {}
    );

    bool IsCapturingKey();
    std::string KeyName(int p_VirtualKey);

    bool Button(const char* p_Label, bool p_Enabled = true, std::string_view p_WhyNot = {});
    bool ResetButton(bool p_Enabled = true);
    void Value(const char* p_Label, std::string_view p_Value);

    bool BeginDebugInfo(std::string_view p_ModName, std::string_view p_Version, std::string_view p_TestedOn);
    void EndDebugInfo();
    void DebugLine(std::string_view p_Text);
    void Checks(std::span<const Check> p_Checks);
}
