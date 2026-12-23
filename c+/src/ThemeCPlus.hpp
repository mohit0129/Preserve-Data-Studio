#pragma once

#include <imgui.h>

namespace PreserveDataCPlus {

struct PaletteCPlus {
    ImVec4 windowBg;
    ImVec4 topBarBg;
    ImVec4 sidebarBg;
    ImVec4 contentBg;
    ImVec4 cardBg;
    ImVec4 cardElevated;
    ImVec4 border;
    ImVec4 textPrimary;
    ImVec4 textSecondary;
    ImVec4 textMuted;
    ImVec4 accent;
    ImVec4 brandTeal;
    ImVec4 success;
    ImVec4 warning;
    ImVec4 danger;
    ImVec4 navActiveBg;
    bool isLight = false;
};

inline PaletteCPlus GetPalette(int themeId) {
    PaletteCPlus p{};
    if (themeId == 1) {
        // Clean Slate Light
        p.isLight = true;
        p.windowBg      = ImVec4(0.95f, 0.96f, 0.98f, 1.0f);
        p.topBarBg      = ImVec4(1.00f, 1.00f, 1.00f, 1.0f);
        p.sidebarBg     = ImVec4(0.97f, 0.98f, 0.99f, 1.0f);
        p.contentBg     = ImVec4(0.95f, 0.96f, 0.98f, 1.0f);
        p.cardBg        = ImVec4(1.00f, 1.00f, 1.00f, 1.0f);
        p.cardElevated  = ImVec4(0.93f, 0.95f, 0.98f, 1.0f);
        p.border        = ImVec4(0.84f, 0.87f, 0.92f, 1.0f);
        p.textPrimary   = ImVec4(0.08f, 0.11f, 0.16f, 1.0f);
        p.textSecondary = ImVec4(0.28f, 0.34f, 0.43f, 1.0f);
        p.textMuted     = ImVec4(0.45f, 0.50f, 0.58f, 1.0f);
        p.accent        = ImVec4(0.15f, 0.39f, 0.92f, 1.0f);
        p.brandTeal     = ImVec4(0.05f, 0.58f, 0.53f, 1.0f);
        p.success       = ImVec4(0.09f, 0.64f, 0.29f, 1.0f);
        p.warning       = ImVec4(0.85f, 0.47f, 0.02f, 1.0f);
        p.danger        = ImVec4(0.86f, 0.15f, 0.15f, 1.0f);
        p.navActiveBg   = ImVec4(0.15f, 0.39f, 0.92f, 0.12f);
    } else if (themeId == 2) {
        // Midnight Cyber
        p.isLight = false;
        p.windowBg      = ImVec4(0.03f, 0.04f, 0.08f, 1.0f);
        p.topBarBg      = ImVec4(0.05f, 0.07f, 0.13f, 1.0f);
        p.sidebarBg     = ImVec4(0.04f, 0.06f, 0.11f, 1.0f);
        p.contentBg     = ImVec4(0.03f, 0.05f, 0.09f, 1.0f);
        p.cardBg        = ImVec4(0.07f, 0.09f, 0.17f, 1.0f);
        p.cardElevated  = ImVec4(0.10f, 0.14f, 0.24f, 1.0f);
        p.border        = ImVec4(0.13f, 0.26f, 0.38f, 1.0f);
        p.textPrimary   = ImVec4(0.92f, 0.97f, 1.00f, 1.0f);
        p.textSecondary = ImVec4(0.64f, 0.78f, 0.88f, 1.0f);
        p.textMuted     = ImVec4(0.45f, 0.57f, 0.68f, 1.0f);
        p.accent        = ImVec4(0.02f, 0.71f, 0.83f, 1.0f);
        p.brandTeal     = ImVec4(0.08f, 0.72f, 0.65f, 1.0f);
        p.success       = ImVec4(0.06f, 0.73f, 0.51f, 1.0f);
        p.warning       = ImVec4(0.96f, 0.62f, 0.04f, 1.0f);
        p.danger        = ImVec4(0.94f, 0.27f, 0.27f, 1.0f);
        p.navActiveBg   = ImVec4(0.02f, 0.71f, 0.83f, 0.16f);
    } else {
        // Obsidian Dark (default)
        p.isLight = false;
        p.windowBg      = ImVec4(0.06f, 0.08f, 0.11f, 1.0f);
        p.topBarBg      = ImVec4(0.08f, 0.10f, 0.14f, 1.0f);
        p.sidebarBg     = ImVec4(0.07f, 0.09f, 0.13f, 1.0f);
        p.contentBg     = ImVec4(0.06f, 0.08f, 0.11f, 1.0f);
        p.cardBg        = ImVec4(0.10f, 0.12f, 0.17f, 1.0f);
        p.cardElevated  = ImVec4(0.13f, 0.16f, 0.22f, 1.0f);
        p.border        = ImVec4(0.18f, 0.22f, 0.29f, 1.0f);
        p.textPrimary   = ImVec4(0.95f, 0.96f, 0.98f, 1.0f);
        p.textSecondary = ImVec4(0.67f, 0.72f, 0.80f, 1.0f);
        p.textMuted     = ImVec4(0.49f, 0.54f, 0.63f, 1.0f);
        p.accent        = ImVec4(0.23f, 0.51f, 0.96f, 1.0f);
        p.brandTeal     = ImVec4(0.08f, 0.72f, 0.65f, 1.0f);
        p.success       = ImVec4(0.13f, 0.77f, 0.37f, 1.0f);
        p.warning       = ImVec4(0.96f, 0.62f, 0.04f, 1.0f);
        p.danger        = ImVec4(0.94f, 0.27f, 0.27f, 1.0f);
        p.navActiveBg   = ImVec4(0.23f, 0.51f, 0.96f, 0.18f);
    }
    return p;
}

inline void ApplyImGuiTheme(int themeId) {
    PaletteCPlus p = GetPalette(themeId);
    ImGuiStyle& s = ImGui::GetStyle();
    s.WindowRounding = 0.0f;
    s.ChildRounding = 10.0f;
    s.FrameRounding = 7.0f;
    s.PopupRounding = 10.0f;
    s.GrabRounding = 6.0f;
    s.ScrollbarRounding = 8.0f;
    s.WindowBorderSize = 0.0f;
    s.ChildBorderSize = 1.0f;
    s.FrameBorderSize = 1.0f;
    s.WindowPadding = ImVec2(14, 14);
    s.FramePadding = ImVec2(10, 7);
    s.ItemSpacing = ImVec2(10, 8);
    s.ScrollbarSize = 10.0f;

    ImVec4* c = s.Colors;
    c[ImGuiCol_WindowBg]         = p.contentBg;
    c[ImGuiCol_ChildBg]          = p.cardBg;
    c[ImGuiCol_PopupBg]          = p.cardElevated;
    c[ImGuiCol_Border]           = p.border;
    c[ImGuiCol_Text]             = p.textPrimary;
    c[ImGuiCol_TextDisabled]     = p.textMuted;
    c[ImGuiCol_FrameBg]          = p.windowBg;
    c[ImGuiCol_FrameBgHovered]   = p.cardElevated;
    c[ImGuiCol_FrameBgActive]    = p.cardElevated;
    c[ImGuiCol_Button]           = p.cardElevated;
    c[ImGuiCol_ButtonHovered]    = ImVec4(p.accent.x, p.accent.y, p.accent.z, 0.35f);
    c[ImGuiCol_ButtonActive]     = ImVec4(p.accent.x, p.accent.y, p.accent.z, 0.55f);
    c[ImGuiCol_Header]           = p.navActiveBg;
    c[ImGuiCol_HeaderHovered]    = ImVec4(p.accent.x, p.accent.y, p.accent.z, 0.25f);
    c[ImGuiCol_HeaderActive]     = ImVec4(p.accent.x, p.accent.y, p.accent.z, 0.35f);
    c[ImGuiCol_Separator]        = p.border;
    c[ImGuiCol_CheckMark]        = p.accent;
    c[ImGuiCol_PlotHistogram]    = p.accent;
    c[ImGuiCol_TitleBg]          = p.topBarBg;
    c[ImGuiCol_TitleBgActive]    = p.topBarBg;
    c[ImGuiCol_ModalWindowDimBg] = ImVec4(0.0f, 0.0f, 0.0f, 0.55f);
}

} // namespace PreserveDataCPlus
