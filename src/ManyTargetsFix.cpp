#include "ManyTargetsFix.h"
#include "GameCode.h"
#include "TestedVersion.h"
#include "InstinctGlow.h"
#include "TouchBufferFix.h"
#include "TrackerRays.h"
#include "ModUi.h"

#include <Logging.h>
#include <IconsMaterialDesign.h>

#include <format>
#include <ranges>

namespace {
    constexpr std::string_view c_Version = "1.0.1";

    std::string GhostBulletDetails() {
        return std::format("{} raycast batches with a full-size touch buffer", TouchBufferFix::BatchesFixed());
    }

    std::string OptimizationDetails() {
        return std::format(
            "{} of {} target checks skipped last frame", TrackerRays::LastSkipped(), TrackerRays::LastTargets()
        );
    }

    std::string InstinctDetails() {
        const uint32_t s_Glowing = InstinctGlow::LastGlowing();
        const std::string s_Shown = s_Glowing > 0
            ? std::format("{} outlined last time", s_Glowing)
            : std::string("nothing outlined yet");
        return std::format(
            "{}, {} of {} speedups found", s_Shown, InstinctGlow::SpeedupsFound(), InstinctGlow::SpeedupsTotal()
        );
    }

    std::string InstinctWarning() {
        if (InstinctGlow::SpeedupsFound() >= InstinctGlow::SpeedupsTotal()) {
            return {};
        }

        return std::format(
            "Running slower: {} of {} speedups found.", InstinctGlow::SpeedupsFound(), InstinctGlow::SpeedupsTotal()
        );
    }
}

void ManyTargetsFix::Init() {
    ModUi::Init();

    m_Parts[0] = {
        "ghost_bullet_fix", "Fix ghost bullets", &TouchBufferFix::Install, &TouchBufferFix::Uninstall,
        &TouchBufferFix::IsInstalled, &TouchBufferFix::SetEnabled, &GhostBulletDetails
    };

    m_Parts[1] = {
        "skip_rays", "Optimizations for many targets", &TrackerRays::Install, &TrackerRays::Uninstall,
        &TrackerRays::IsInstalled, &TrackerRays::SetEnabled, &OptimizationDetails
    };

    m_Parts[2] = {
        "instinct_all_targets", "Fix Instinct showing all targets", &InstinctGlow::Install, &InstinctGlow::Uninstall,
        &InstinctGlow::IsInstalled, &InstinctGlow::SetEnabled, &InstinctDetails, &InstinctWarning
    };

    for (Part& s_Part : m_Parts) {
        SetPartEnabled(s_Part, GetSettingBool("general", ZString(std::string_view(s_Part.Setting)), true));
    }
}

ManyTargetsFix::~ManyTargetsFix() {
    for (Part& s_Part : m_Parts | std::views::reverse) {
        if (s_Part.Uninstall) {
            s_Part.Uninstall();
        }
    }
}

void ManyTargetsFix::SetPartEnabled(Part& p_Part, bool p_Enabled) {
    p_Part.Wanted = p_Enabled;
    p_Part.Problem.clear();

    if (p_Enabled && !p_Part.IsInstalled()) {
        if (std::string s_Error = p_Part.Install(); !s_Error.empty()) {
            p_Part.Problem = std::move(s_Error);
            Logger::Warn("ManyTargetsFix {}: {}: not loaded: {}", c_Version, p_Part.Label, p_Part.Problem);
            return;
        }
    }

    p_Part.SetEnabled(p_Enabled);
    Logger::Info("ManyTargetsFix {}: {}: {}", c_Version, p_Part.Label, p_Enabled ? "on" : "off");

    if (p_Enabled && p_Part.Warning) {
        if (const std::string s_Warning = p_Part.Warning(); !s_Warning.empty()) {
            Logger::Warn("ManyTargetsFix {}: {}: {}", c_Version, p_Part.Label, s_Warning);
        }
    }
}

void ManyTargetsFix::OnDrawMenu() {
    ModUi::MenuButton(ICON_MD_GPS_FIXED, "Many Targets Fix", m_ShowWindow);
}

void ManyTargetsFix::DrawPart(Part& p_Part) {
    bool s_Wanted = p_Part.Wanted;

    if (ModUi::Switch(*this, p_Part.Setting, p_Part.Label, s_Wanted)) {
        SetPartEnabled(p_Part, s_Wanted);
    }

    if (!p_Part.Problem.empty()) {
        ModUi::Problem(ModUi::NotLoaded(p_Part.Problem));
    }
    else if (p_Part.Wanted && p_Part.Warning) {
        if (const std::string s_Warning = p_Part.Warning(); !s_Warning.empty()) {
            ModUi::Problem(s_Warning);
        }
    }
}

void ManyTargetsFix::DrawDebugInfo() {
    if (!ModUi::BeginDebugInfo("Many Targets Fix", c_Version, GameCode::c_GameVersion)) {
        return;
    }

    for (Part& s_Part : m_Parts) {
        const std::string s_State = !s_Part.Problem.empty() ? std::string("not loaded")
            : !s_Part.Wanted ? std::string("off")
            : s_Part.Details();
        ModUi::DebugLine(std::format("{}: {}", s_Part.Label, s_State));
    }

    ModUi::EndDebugInfo();
}

void ManyTargetsFix::OnDrawUI(bool p_HasFocus) {
    if (ModUi::Window s_Window {ICON_MD_GPS_FIXED, "Many Targets Fix", m_ShowWindow}) {
        for (Part& s_Part : m_Parts) {
            DrawPart(s_Part);
        }

        DrawDebugInfo();
    }
}

DECLARE_ZHM_PLUGIN(ManyTargetsFix);
