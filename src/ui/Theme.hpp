#pragma once

#include "../../third_party/imgui/imgui.h"
#include <string>

namespace PreserveData {

struct AppFonts {
    ImFont* Regular = nullptr;    // Body text (18px)
    ImFont* Bold = nullptr;       // Bold labels (19px)
    ImFont* Header = nullptr;     // Section headers (24px)
    ImFont* Title = nullptr;      // Hero metrics & brand (30px)
    ImFont* Monospace = nullptr;  // Consolas hashes/paths (16px)
};

extern AppFonts g_AppFonts;

enum class ThemeId {
    ObsidianDark = 0,
    CleanLight = 1,
    MidnightCyber = 2
};

class Theme {
public:
    static void ApplyTheme(int themeId) {
        if (themeId == 1) {
            ApplyCleanLightTheme();
        } else if (themeId == 2) {
            ApplyMidnightCyberTheme();
        } else {
            ApplyDarkModernTheme();
        }
    }

    // -----------------------------------------------------------------------
    // Obsidian Dark — refined, airy, premium
    // -----------------------------------------------------------------------
    static void ApplyDarkModernTheme() {
        ImGuiStyle& style = ImGui::GetStyle();
        ImVec4* colors    = style.Colors;

        // Geometry — generous rounding for a soft, modern feel
        style.WindowRounding    = 12.0f;
        style.ChildRounding     = 10.0f;
        style.FrameRounding     = 6.0f;
        style.PopupRounding     = 12.0f;
        style.ScrollbarRounding = 8.0f;
        style.GrabRounding      = 6.0f;
        style.TabRounding       = 8.0f;

        // Spacing — breathable layout
        style.WindowPadding     = ImVec2(20.0f, 16.0f);
        style.FramePadding      = ImVec2(12.0f, 7.0f);
        style.ItemSpacing       = ImVec2(10.0f, 8.0f);
        style.ItemInnerSpacing  = ImVec2(8.0f, 6.0f);
        style.IndentSpacing     = 18.0f;
        style.ScrollbarSize     = 10.0f;
        style.GrabMinSize       = 10.0f;

        // Borders — ultra-thin
        style.WindowBorderSize  = 1.0f;
        style.ChildBorderSize   = 1.0f;
        style.PopupBorderSize   = 1.0f;
        style.FrameBorderSize   = 0.0f;   // No border on inputs — cleaner look
        style.TabBorderSize     = 0.0f;

        // ----- Palette: Deep Navy Slate -----
        // Background
        colors[ImGuiCol_WindowBg]              = ImVec4(0.055f, 0.063f, 0.082f, 1.00f); // #0e1015
        colors[ImGuiCol_ChildBg]               = ImVec4(0.078f, 0.090f, 0.116f, 1.00f); // #14171e
        colors[ImGuiCol_PopupBg]               = ImVec4(0.092f, 0.107f, 0.138f, 0.99f); // #171b23

        // Text
        colors[ImGuiCol_Text]                  = ImVec4(0.918f, 0.937f, 0.965f, 1.00f); // #eaeff7
        colors[ImGuiCol_TextDisabled]          = ImVec4(0.445f, 0.490f, 0.565f, 1.00f); // muted slate

        // Borders
        colors[ImGuiCol_Border]                = ImVec4(0.165f, 0.192f, 0.247f, 1.00f); // #2a3140
        colors[ImGuiCol_BorderShadow]          = ImVec4(0.00f, 0.00f, 0.00f, 0.00f);

        // Frames / Inputs
        colors[ImGuiCol_FrameBg]               = ImVec4(0.098f, 0.114f, 0.148f, 1.00f); // #191d26
        colors[ImGuiCol_FrameBgHovered]        = ImVec4(0.137f, 0.161f, 0.208f, 1.00f);
        colors[ImGuiCol_FrameBgActive]         = ImVec4(0.165f, 0.196f, 0.255f, 1.00f);

        // Title bars
        colors[ImGuiCol_TitleBg]               = ImVec4(0.055f, 0.063f, 0.082f, 1.00f);
        colors[ImGuiCol_TitleBgActive]         = ImVec4(0.078f, 0.090f, 0.116f, 1.00f);
        colors[ImGuiCol_TitleBgCollapsed]      = ImVec4(0.055f, 0.063f, 0.082f, 0.80f);
        colors[ImGuiCol_MenuBarBg]             = ImVec4(0.067f, 0.078f, 0.101f, 1.00f);

        // Scrollbar
        colors[ImGuiCol_ScrollbarBg]           = ImVec4(0.040f, 0.047f, 0.063f, 0.50f);
        colors[ImGuiCol_ScrollbarGrab]         = ImVec4(0.200f, 0.235f, 0.306f, 1.00f);
        colors[ImGuiCol_ScrollbarGrabHovered]  = ImVec4(0.278f, 0.322f, 0.416f, 1.00f);
        colors[ImGuiCol_ScrollbarGrabActive]   = ImVec4(0.357f, 0.420f, 0.541f, 1.00f);

        // Interactive — Sapphire Blue accent
        colors[ImGuiCol_CheckMark]             = ImVec4(0.278f, 0.749f, 0.478f, 1.00f); // emerald
        colors[ImGuiCol_SliderGrab]            = ImVec4(0.220f, 0.565f, 0.973f, 1.00f); // sapphire
        colors[ImGuiCol_SliderGrabActive]      = ImVec4(0.337f, 0.671f, 1.000f, 1.00f);

        // Buttons
        colors[ImGuiCol_Button]                = ImVec4(0.122f, 0.145f, 0.192f, 1.00f);
        colors[ImGuiCol_ButtonHovered]         = ImVec4(0.180f, 0.212f, 0.275f, 1.00f);
        colors[ImGuiCol_ButtonActive]          = ImVec4(0.180f, 0.490f, 0.910f, 1.00f);

        // Headers
        colors[ImGuiCol_Header]                = ImVec4(0.118f, 0.141f, 0.188f, 1.00f);
        colors[ImGuiCol_HeaderHovered]         = ImVec4(0.175f, 0.208f, 0.275f, 1.00f);
        colors[ImGuiCol_HeaderActive]          = ImVec4(0.180f, 0.490f, 0.910f, 1.00f);

        // Separators
        colors[ImGuiCol_Separator]             = ImVec4(0.155f, 0.180f, 0.235f, 1.00f);
        colors[ImGuiCol_SeparatorHovered]      = ImVec4(0.235f, 0.290f, 0.380f, 1.00f);
        colors[ImGuiCol_SeparatorActive]       = ImVec4(0.180f, 0.490f, 0.910f, 1.00f);

        // Resize grip
        colors[ImGuiCol_ResizeGrip]            = ImVec4(0.180f, 0.490f, 0.910f, 0.18f);
        colors[ImGuiCol_ResizeGripHovered]     = ImVec4(0.180f, 0.490f, 0.910f, 0.55f);
        colors[ImGuiCol_ResizeGripActive]      = ImVec4(0.180f, 0.490f, 0.910f, 0.90f);

        // Tabs
        colors[ImGuiCol_Tab]                   = ImVec4(0.078f, 0.090f, 0.116f, 1.00f);
        colors[ImGuiCol_TabHovered]            = ImVec4(0.145f, 0.180f, 0.235f, 1.00f);
        colors[ImGuiCol_TabActive]             = ImVec4(0.120f, 0.196f, 0.298f, 1.00f);
        colors[ImGuiCol_TabUnfocused]          = ImVec4(0.055f, 0.063f, 0.082f, 1.00f);
        colors[ImGuiCol_TabUnfocusedActive]   = ImVec4(0.082f, 0.098f, 0.129f, 1.00f);

        // Plots
        colors[ImGuiCol_PlotLines]             = ImVec4(0.380f, 0.749f, 0.992f, 1.00f);
        colors[ImGuiCol_PlotLinesHovered]      = ImVec4(0.545f, 0.847f, 1.000f, 1.00f);
        colors[ImGuiCol_PlotHistogram]         = ImVec4(0.118f, 0.749f, 0.459f, 1.00f);
        colors[ImGuiCol_PlotHistogramHovered]  = ImVec4(0.200f, 0.878f, 0.545f, 1.00f);

        // Tables
        colors[ImGuiCol_TableHeaderBg]         = ImVec4(0.090f, 0.106f, 0.141f, 1.00f);
        colors[ImGuiCol_TableBorderStrong]     = ImVec4(0.165f, 0.192f, 0.247f, 1.00f);
        colors[ImGuiCol_TableBorderLight]      = ImVec4(0.110f, 0.129f, 0.169f, 1.00f);
        colors[ImGuiCol_TableRowBg]            = ImVec4(0.00f, 0.00f, 0.00f, 0.00f);
        colors[ImGuiCol_TableRowBgAlt]         = ImVec4(1.00f, 1.00f, 1.00f, 0.025f);

        // Misc
        colors[ImGuiCol_TextSelectedBg]        = ImVec4(0.180f, 0.447f, 0.847f, 0.35f);
        colors[ImGuiCol_DragDropTarget]        = ImVec4(0.345f, 0.847f, 0.447f, 0.90f);
        colors[ImGuiCol_NavHighlight]          = ImVec4(0.180f, 0.490f, 0.910f, 1.00f);
        colors[ImGuiCol_NavWindowingHighlight] = ImVec4(1.00f, 1.00f, 1.00f, 0.70f);
        colors[ImGuiCol_NavWindowingDimBg]     = ImVec4(0.00f, 0.00f, 0.00f, 0.50f);
        colors[ImGuiCol_ModalWindowDimBg]      = ImVec4(0.00f, 0.00f, 0.00f, 0.72f);
    }

    // -----------------------------------------------------------------------
    // Clean Light — crisp enterprise white
    // -----------------------------------------------------------------------
    static void ApplyCleanLightTheme() {
        ImGuiStyle& style = ImGui::GetStyle();
        ImVec4* colors = style.Colors;

        style.WindowRounding    = 12.0f;
        style.ChildRounding     = 10.0f;
        style.FrameRounding     = 6.0f;
        style.PopupRounding     = 12.0f;
        style.ScrollbarRounding = 8.0f;
        style.GrabRounding      = 6.0f;
        style.TabRounding       = 8.0f;
        style.WindowBorderSize  = 1.0f;
        style.ChildBorderSize   = 1.0f;
        style.PopupBorderSize   = 1.0f;
        style.FrameBorderSize   = 0.0f;
        style.WindowPadding     = ImVec2(20.0f, 16.0f);
        style.FramePadding      = ImVec2(12.0f, 7.0f);
        style.ItemSpacing       = ImVec2(10.0f, 8.0f);

        colors[ImGuiCol_Text]                  = ImVec4(0.071f, 0.094f, 0.149f, 1.00f);
        colors[ImGuiCol_TextDisabled]          = ImVec4(0.435f, 0.486f, 0.561f, 1.00f);
        colors[ImGuiCol_WindowBg]              = ImVec4(0.945f, 0.957f, 0.976f, 1.00f);
        colors[ImGuiCol_ChildBg]               = ImVec4(1.000f, 1.000f, 1.000f, 1.00f);
        colors[ImGuiCol_PopupBg]               = ImVec4(1.000f, 1.000f, 1.000f, 0.99f);
        colors[ImGuiCol_Border]                = ImVec4(0.820f, 0.851f, 0.898f, 1.00f);
        colors[ImGuiCol_BorderShadow]          = ImVec4(0.00f, 0.00f, 0.00f, 0.00f);
        colors[ImGuiCol_FrameBg]               = ImVec4(0.918f, 0.933f, 0.957f, 1.00f);
        colors[ImGuiCol_FrameBgHovered]        = ImVec4(0.863f, 0.882f, 0.929f, 1.00f);
        colors[ImGuiCol_FrameBgActive]         = ImVec4(0.804f, 0.835f, 0.900f, 1.00f);
        colors[ImGuiCol_TitleBg]               = ImVec4(0.900f, 0.914f, 0.941f, 1.00f);
        colors[ImGuiCol_TitleBgActive]         = ImVec4(0.851f, 0.871f, 0.914f, 1.00f);
        colors[ImGuiCol_TitleBgCollapsed]      = ImVec4(0.900f, 0.914f, 0.941f, 0.80f);
        colors[ImGuiCol_MenuBarBg]             = ImVec4(0.945f, 0.957f, 0.976f, 1.00f);
        colors[ImGuiCol_ScrollbarBg]           = ImVec4(0.918f, 0.933f, 0.957f, 0.60f);
        colors[ImGuiCol_ScrollbarGrab]         = ImVec4(0.698f, 0.733f, 0.796f, 1.00f);
        colors[ImGuiCol_ScrollbarGrabHovered]  = ImVec4(0.549f, 0.596f, 0.671f, 1.00f);
        colors[ImGuiCol_ScrollbarGrabActive]   = ImVec4(0.400f, 0.455f, 0.549f, 1.00f);
        colors[ImGuiCol_CheckMark]             = ImVec4(0.082f, 0.639f, 0.349f, 1.00f);
        colors[ImGuiCol_SliderGrab]            = ImVec4(0.180f, 0.467f, 0.945f, 1.00f);
        colors[ImGuiCol_SliderGrabActive]      = ImVec4(0.122f, 0.380f, 0.847f, 1.00f);
        colors[ImGuiCol_Button]                = ImVec4(0.886f, 0.910f, 0.953f, 1.00f);
        colors[ImGuiCol_ButtonHovered]         = ImVec4(0.820f, 0.855f, 0.929f, 1.00f);
        colors[ImGuiCol_ButtonActive]          = ImVec4(0.180f, 0.490f, 0.966f, 1.00f);
        colors[ImGuiCol_Header]                = ImVec4(0.886f, 0.910f, 0.953f, 1.00f);
        colors[ImGuiCol_HeaderHovered]         = ImVec4(0.820f, 0.863f, 0.929f, 1.00f);
        colors[ImGuiCol_HeaderActive]          = ImVec4(0.180f, 0.490f, 0.966f, 1.00f);
        colors[ImGuiCol_Separator]             = ImVec4(0.820f, 0.851f, 0.898f, 1.00f);
        colors[ImGuiCol_SeparatorHovered]      = ImVec4(0.647f, 0.694f, 0.776f, 1.00f);
        colors[ImGuiCol_SeparatorActive]       = ImVec4(0.180f, 0.490f, 0.966f, 1.00f);
        colors[ImGuiCol_Tab]                   = ImVec4(0.886f, 0.910f, 0.953f, 1.00f);
        colors[ImGuiCol_TabHovered]            = ImVec4(0.800f, 0.843f, 0.918f, 1.00f);
        colors[ImGuiCol_TabActive]             = ImVec4(1.000f, 1.000f, 1.000f, 1.00f);
        colors[ImGuiCol_TabUnfocused]          = ImVec4(0.900f, 0.918f, 0.949f, 1.00f);
        colors[ImGuiCol_TabUnfocusedActive]   = ImVec4(0.941f, 0.957f, 0.976f, 1.00f);
        colors[ImGuiCol_PlotLines]             = ImVec4(0.180f, 0.490f, 0.966f, 1.00f);
        colors[ImGuiCol_PlotLinesHovered]      = ImVec4(0.102f, 0.400f, 0.847f, 1.00f);
        colors[ImGuiCol_PlotHistogram]         = ImVec4(0.122f, 0.639f, 0.349f, 1.00f);
        colors[ImGuiCol_PlotHistogramHovered]  = ImVec4(0.161f, 0.745f, 0.400f, 1.00f);
        colors[ImGuiCol_TableHeaderBg]         = ImVec4(0.898f, 0.918f, 0.953f, 1.00f);
        colors[ImGuiCol_TableBorderStrong]     = ImVec4(0.800f, 0.835f, 0.898f, 1.00f);
        colors[ImGuiCol_TableBorderLight]      = ImVec4(0.878f, 0.906f, 0.949f, 1.00f);
        colors[ImGuiCol_TableRowBg]            = ImVec4(0.00f, 0.00f, 0.00f, 0.00f);
        colors[ImGuiCol_TableRowBgAlt]         = ImVec4(0.00f, 0.00f, 0.00f, 0.030f);
        colors[ImGuiCol_TextSelectedBg]        = ImVec4(0.180f, 0.490f, 0.966f, 0.25f);
        colors[ImGuiCol_ModalWindowDimBg]      = ImVec4(0.102f, 0.149f, 0.247f, 0.45f);
    }

    // -----------------------------------------------------------------------
    // Midnight Cyber — electric cobalt + neon accent
    // -----------------------------------------------------------------------
    static void ApplyMidnightCyberTheme() {
        ApplyDarkModernTheme();
        ImGuiStyle& style = ImGui::GetStyle();
        ImVec4* colors = style.Colors;

        colors[ImGuiCol_WindowBg]              = ImVec4(0.016f, 0.024f, 0.043f, 1.00f); // almost black
        colors[ImGuiCol_ChildBg]               = ImVec4(0.031f, 0.047f, 0.082f, 1.00f);
        colors[ImGuiCol_PopupBg]               = ImVec4(0.031f, 0.047f, 0.082f, 0.99f);
        colors[ImGuiCol_Border]                = ImVec4(0.063f, 0.275f, 0.490f, 0.75f); // cobalt border
        colors[ImGuiCol_FrameBg]               = ImVec4(0.039f, 0.063f, 0.114f, 1.00f);
        colors[ImGuiCol_FrameBgHovered]        = ImVec4(0.059f, 0.098f, 0.176f, 1.00f);
        colors[ImGuiCol_Button]                = ImVec4(0.051f, 0.165f, 0.302f, 1.00f);
        colors[ImGuiCol_ButtonHovered]         = ImVec4(0.082f, 0.267f, 0.490f, 1.00f);
        colors[ImGuiCol_ButtonActive]          = ImVec4(0.000f, 0.682f, 0.949f, 1.00f); // electric cyan
        colors[ImGuiCol_CheckMark]             = ImVec4(0.000f, 0.949f, 0.843f, 1.00f); // neon teal
        colors[ImGuiCol_SliderGrab]            = ImVec4(0.000f, 0.800f, 0.949f, 1.00f);
        colors[ImGuiCol_Header]                = ImVec4(0.059f, 0.200f, 0.349f, 1.00f);
        colors[ImGuiCol_HeaderHovered]         = ImVec4(0.098f, 0.310f, 0.510f, 1.00f);
        colors[ImGuiCol_HeaderActive]          = ImVec4(0.000f, 0.682f, 0.949f, 1.00f);
        colors[ImGuiCol_TabActive]             = ImVec4(0.000f, 0.427f, 0.682f, 1.00f);
        colors[ImGuiCol_PlotHistogram]         = ImVec4(0.000f, 0.843f, 0.749f, 1.00f);
        colors[ImGuiCol_Separator]             = ImVec4(0.063f, 0.275f, 0.490f, 0.60f);
    }

    // -----------------------------------------------------------------------
    // Utilities
    // -----------------------------------------------------------------------
    static std::string FormatBytes(uint64_t bytes) {
        if (bytes == 0) return "0 B";
        const char* units[] = {"B", "KB", "MB", "GB", "TB"};
        int i = 0;
        double d = (double)bytes;
        while (d >= 1024.0 && i < 4) {
            d /= 1024.0;
            i++;
        }
        char buf[64];
        if (i == 0) {
            snprintf(buf, sizeof(buf), "%llu B", bytes);
        } else {
            snprintf(buf, sizeof(buf), "%.2f %s", d, units[i]);
        }
        return std::string(buf);
    }

    // Small pill-shaped badge
    static void RenderBadge(const char* text,
                             const ImVec4& bgCol,
                             const ImVec4& textCol = ImVec4(1, 1, 1, 1)) {
        ImGui::PushStyleColor(ImGuiCol_Button,        bgCol);
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, bgCol);
        ImGui::PushStyleColor(ImGuiCol_ButtonActive,  bgCol);
        ImGui::PushStyleColor(ImGuiCol_Text,          textCol);
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 20.0f);  // fully rounded pill
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,  ImVec2(10.0f, 3.0f));
        ImGui::Button(text);
        ImGui::PopStyleVar(2);
        ImGui::PopStyleColor(4);
    }

    // Stat card: coloured accent line at top + title / value / subtitle
    static void RenderStatCard(const char* title,
                                const char* value,
                                const char* subtitle,
                                const ImVec4& accentColor) {
        // Top accent bar
        ImVec2 p0 = ImGui::GetCursorScreenPos();
        ImVec2 p1 = ImVec2(p0.x + ImGui::GetContentRegionAvail().x, p0.y + 3.0f);
        ImGui::GetWindowDrawList()->AddRectFilled(p0, p1, ImGui::GetColorU32(accentColor), 2.0f);
        ImGui::Dummy(ImVec2(0, 6.0f));

        ImGui::TextDisabled("%s", title);
        ImGui::Spacing();
        if (g_AppFonts.Header) ImGui::PushFont(g_AppFonts.Header);
        else if (g_AppFonts.Bold) ImGui::PushFont(g_AppFonts.Bold);
        ImGui::TextColored(accentColor, "%s", value);
        if (g_AppFonts.Header || g_AppFonts.Bold) ImGui::PopFont();
        ImGui::Spacing();
        ImGui::TextDisabled("%s", subtitle);
    }
};

} // namespace PreserveData
