#pragma once

#include "../../third_party/imgui/imgui.h"
#include <string>
#include <algorithm>
#include <cstdio>

namespace PreserveData {

struct AppFonts {
    ImFont* Regular = nullptr;
    ImFont* Bold = nullptr;
    ImFont* Header = nullptr;
    ImFont* Title = nullptr;
    ImFont* Monospace = nullptr;
};

extern AppFonts g_AppFonts;

enum class ThemeId {
    ObsidianDark = 0,
    CleanLight = 1,
    MidnightCyber = 2
};

struct ThemePalette {
    int themeId = 0;
    bool isLight = false;

    // Surfaces
    ImVec4 WindowBg;
    ImVec4 TopBarBg;
    ImVec4 SidebarBg;
    ImVec4 ContentBg;
    ImVec4 CardBg;
    ImVec4 CardElevated;
    ImVec4 CardHighlight;
    ImVec4 FrameBg;
    ImVec4 FrameBgHovered;
    ImVec4 FrameBgActive;
    ImVec4 PopupBg;

    // Borders
    ImVec4 BorderSubtle;
    ImVec4 BorderDefault;

    // Text
    ImVec4 TextPrimary;
    ImVec4 TextSecondary;
    ImVec4 TextMuted;

    // Semantic Accents
    ImVec4 Accent;
    ImVec4 AccentBtn;
    ImVec4 AccentBtnHover;
    ImVec4 AccentBtnActive;
    ImVec4 AccentSoft;

    ImVec4 BrandTeal;
    ImVec4 BrandTealSoft;

    ImVec4 Success;
    ImVec4 SuccessBtn;
    ImVec4 SuccessBtnHover;
    ImVec4 SuccessSoft;

    ImVec4 Warning;
    ImVec4 WarningSoft;

    ImVec4 Danger;
    ImVec4 DangerBtn;
    ImVec4 DangerBtnHover;
    ImVec4 DangerSoft;

    ImVec4 NavActiveBg;
    ImVec4 NavActiveHover;
    ImVec4 NavActiveText;
    ImVec4 NavBarAccent;
};

class Theme {
public:
    static ThemePalette& MutablePalette() {
        static ThemePalette pal = BuildDarkPalette();
        return pal;
    }

    static const ThemePalette& Palette() {
        return MutablePalette();
    }

    static void ApplyTheme(int themeId) {
        if (themeId == 1) {
            ApplyCleanLightTheme();
        } else if (themeId == 2) {
            ApplyMidnightCyberTheme();
        } else {
            ApplyDarkModernTheme();
        }
    }

    static void ApplyDarkModernTheme() {
        MutablePalette() = BuildDarkPalette();
        ApplyPaletteToImGui(MutablePalette());
    }

    static void ApplyCleanLightTheme() {
        MutablePalette() = BuildLightPalette();
        ApplyPaletteToImGui(MutablePalette());
    }

    static void ApplyMidnightCyberTheme() {
        MutablePalette() = BuildCyberPalette();
        ApplyPaletteToImGui(MutablePalette());
    }

    // -----------------------------------------------------------------------
    // Utilities & Modern Vector Primitives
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
            snprintf(buf, sizeof(buf), "%llu B", (unsigned long long)bytes);
        } else {
            snprintf(buf, sizeof(buf), "%.2f %s", d, units[i]);
        }
        return std::string(buf);
    }

    static ImVec4 WithAlpha(const ImVec4& c, float alpha) {
        return ImVec4(c.x, c.y, c.z, alpha);
    }

    static ImU32 ColU32(const ImVec4& c, float alphaScale = 1.0f) {
        return ImGui::GetColorU32(ImVec4(c.x, c.y, c.z, c.w * alphaScale));
    }

    // Sleek pill-shaped badge (static non-interactive tag)
    static void RenderBadge(const char* text,
                            const ImVec4& bgCol,
                            const ImVec4& textCol = ImVec4(1, 1, 1, 1)) {
        ImGui::PushStyleColor(ImGuiCol_Button,        bgCol);
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, bgCol);
        ImGui::PushStyleColor(ImGuiCol_ButtonActive,  bgCol);
        ImGui::PushStyleColor(ImGuiCol_Text,          textCol);
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 20.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,  ImVec2(10.0f, 3.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.0f);
        ImGui::Button(text);
        ImGui::PopStyleVar(3);
        ImGui::PopStyleColor(4);
    }

    // Pill badge with crisp anti-aliased vector dot (no missing Unicode bullets)
    static void RenderStatusDotBadge(const char* text,
                                     const ImVec4& bgCol,
                                     const ImVec4& dotCol,
                                     const ImVec4& textCol) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImVec2 pos = ImGui::GetCursorScreenPos();
        ImVec2 txtSize = ImGui::CalcTextSize(text);
        const float padX = 11.0f;
        const float padY = 4.0f;
        const float dotR = 3.6f;
        const float dotGap = 7.0f;
        float w = padX * 2.0f + dotR * 2.0f + dotGap + txtSize.x;
        float h = txtSize.y + padY * 2.0f;

        ImGui::Dummy(ImVec2(w, h));
        ImVec2 pMax(pos.x + w, pos.y + h);
        dl->AddRectFilled(pos, pMax, ColU32(bgCol), h * 0.5f);
        dl->AddRect(pos, pMax, ColU32(dotCol, 0.35f), h * 0.5f, 0, 1.0f);

        ImVec2 dotCenter(pos.x + padX + dotR, pos.y + h * 0.5f);
        dl->AddCircleFilled(dotCenter, dotR + 2.2f, ColU32(dotCol, 0.22f));
        dl->AddCircleFilled(dotCenter, dotR, ColU32(dotCol));

        ImVec2 txtPos(dotCenter.x + dotR + dotGap, pos.y + padY);
        dl->AddText(txtPos, ColU32(textCol), text);
    }

    // Consistent crisp page header with subtle left accent indicator
    static void RenderPageHeader(const char* title,
                                 const char* subtitle,
                                 const ImVec4& accentCol) {
        const auto& pal = Palette();
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImVec2 p0 = ImGui::GetCursorScreenPos();

        if (g_AppFonts.Header) ImGui::PushFont(g_AppFonts.Header);
        float titleH = ImGui::GetTextLineHeight();
        dl->AddRectFilled(
            ImVec2(p0.x, p0.y + 3.0f),
            ImVec2(p0.x + 4.0f, p0.y + titleH - 2.0f),
            ColU32(accentCol),
            2.0f
        );
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 13.0f);
        ImGui::TextColored(pal.TextPrimary, "%s", title);
        if (g_AppFonts.Header) ImGui::PopFont();

        if (subtitle && subtitle[0] != '\0') {
            ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 13.0f);
            ImGui::TextColored(pal.TextSecondary, "%s", subtitle);
        }
        ImGui::Dummy(ImVec2(0, 6.0f));
        ImGui::PushStyleColor(ImGuiCol_Separator, pal.BorderSubtle);
        ImGui::Separator();
        ImGui::PopStyleColor();
        ImGui::Dummy(ImVec2(0, 8.0f));
    }

    // Modern card header: soft tinted icon chip + bold title
    static void RenderCardTitle(const char* icon,
                                const char* title,
                                const ImVec4& accentCol) {
        const auto& pal = Palette();
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImVec2 p0 = ImGui::GetCursorScreenPos();
        const float boxSize = 28.0f;

        dl->AddRectFilled(p0, ImVec2(p0.x + boxSize, p0.y + boxSize), ColU32(accentCol, pal.isLight ? 0.14f : 0.16f), 7.0f);
        dl->AddRect(p0, ImVec2(p0.x + boxSize, p0.y + boxSize), ColU32(accentCol, 0.30f), 7.0f, 0, 1.0f);

        ImVec2 iconSz = ImGui::CalcTextSize(icon);
        dl->AddText(
            ImVec2(p0.x + (boxSize - iconSz.x) * 0.5f, p0.y + (boxSize - iconSz.y) * 0.5f),
            ColU32(accentCol),
            icon
        );

        ImGui::Dummy(ImVec2(boxSize, boxSize));
        ImGui::SameLine(0, 10.0f);

        if (g_AppFonts.Bold) ImGui::PushFont(g_AppFonts.Bold);
        float textH = ImGui::GetTextLineHeight();
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + (boxSize - textH) * 0.5f);
        ImGui::TextColored(pal.TextPrimary, "%s", title);
        if (g_AppFonts.Bold) ImGui::PopFont();
    }

    // KPI Stat Card with subtle gradient shimmer, accent top strip, and optional icon chip
    static void RenderStatCard(const char* title,
                               const char* value,
                               const char* subtitle,
                               const ImVec4& accentColor,
                               const char* icon = nullptr) {
        const auto& pal = Palette();
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImVec2 winPos = ImGui::GetWindowPos();
        ImVec2 winSz  = ImGui::GetWindowSize();

        // Soft top ambient shimmer inside the card
        ImU32 topTint = ColU32(accentColor, pal.isLight ? 0.08f : 0.12f);
        ImU32 botTint = ColU32(accentColor, 0.0f);
        dl->AddRectFilledMultiColor(
            ImVec2(winPos.x + 1.0f, winPos.y + 1.0f),
            ImVec2(winPos.x + winSz.x - 1.0f, winPos.y + 42.0f),
            topTint, topTint, botTint, botTint
        );

        // Sleek 3px rounded top accent bar
        ImVec2 barP0(winPos.x + 14.0f, winPos.y);
        ImVec2 barP1(winPos.x + winSz.x - 14.0f, winPos.y + 3.0f);
        dl->AddRectFilled(barP0, barP1, ColU32(accentColor), 2.0f);

        // Optional top-right icon chip
        if (icon && icon[0] != '\0') {
            const float chip = 30.0f;
            ImVec2 cp0(winPos.x + winSz.x - chip - 14.0f, winPos.y + 12.0f);
            ImVec2 cp1(cp0.x + chip, cp0.y + chip);
            dl->AddRectFilled(cp0, cp1, ColU32(accentColor, pal.isLight ? 0.14f : 0.16f), 8.0f);
            ImVec2 iconSz = ImGui::CalcTextSize(icon);
            dl->AddText(
                ImVec2(cp0.x + (chip - iconSz.x) * 0.5f, cp0.y + (chip - iconSz.y) * 0.5f),
                ColU32(accentColor),
                icon
            );
        }

        ImGui::Dummy(ImVec2(0, 2.0f));
        ImGui::TextColored(pal.TextSecondary, "%s", title);
        ImGui::Dummy(ImVec2(0, 3.0f));

        if (g_AppFonts.Header) ImGui::PushFont(g_AppFonts.Header);
        else if (g_AppFonts.Bold) ImGui::PushFont(g_AppFonts.Bold);
        ImGui::TextColored(pal.TextPrimary, "%s", value);
        if (g_AppFonts.Header || g_AppFonts.Bold) ImGui::PopFont();

        ImGui::Dummy(ImVec2(0, 3.0f));
        ImGui::TextColored(accentColor, "%s", subtitle);
    }

    // Modern smooth pill-shaped storage/progress bar
    static void RenderStorageBar(float fraction, const ImVec4& fillCol, float height = 8.0f) {
        const auto& pal = Palette();
        float f = (std::max)(0.0f, (std::min)(1.0f, fraction));
        ImVec2 p0 = ImGui::GetCursorScreenPos();
        float availW = ImGui::GetContentRegionAvail().x;
        if (availW < 20.0f) availW = 20.0f;
        ImVec2 p1(p0.x + availW, p0.y + height);

        ImGui::Dummy(ImVec2(availW, height));
        ImDrawList* dl = ImGui::GetWindowDrawList();
        float r = height * 0.5f;
        dl->AddRectFilled(p0, p1, ColU32(pal.FrameBg), r);
        if (f > 0.0f) {
            float fillW = (std::max)(height, availW * f);
            dl->AddRectFilled(p0, ImVec2(p0.x + fillW, p1.y), ColU32(fillCol), r);
        }
    }

    // Clean centered empty state container
    static void RenderEmptyState(const char* icon, const char* title, const char* subtitle) {
        const auto& pal = Palette();
        float availW = ImGui::GetContentRegionAvail().x;
        float availH = ImGui::GetContentRegionAvail().y;
        float boxH = (std::min)(220.0f, (std::max)(150.0f, availH));

        ImGui::PushStyleColor(ImGuiCol_ChildBg, pal.CardBg);
        ImGui::PushStyleColor(ImGuiCol_Border, pal.BorderSubtle);
        ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 12.0f);
        ImGui::BeginChild("##EmptyStateCard", ImVec2(availW, boxH), true,
                          ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);

        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImVec2 wp = ImGui::GetWindowPos();
        ImVec2 ws = ImGui::GetWindowSize();
        float cx = wp.x + ws.x * 0.5f;
        float iconY = wp.y + (ws.y - 110.0f) * 0.5f;
        if (iconY < wp.y + 18.0f) iconY = wp.y + 18.0f;

        const float badge = 48.0f;
        ImVec2 b0(cx - badge * 0.5f, iconY);
        ImVec2 b1(cx + badge * 0.5f, iconY + badge);
        dl->AddRectFilled(b0, b1, ColU32(pal.AccentSoft), 14.0f);
        dl->AddRect(b0, b1, ColU32(pal.Accent, 0.30f), 14.0f, 0, 1.0f);

        if (g_AppFonts.Header) ImGui::PushFont(g_AppFonts.Header);
        ImVec2 icSz = ImGui::CalcTextSize(icon);
        dl->AddText(ImVec2(cx - icSz.x * 0.5f, iconY + (badge - icSz.y) * 0.5f), ColU32(pal.Accent), icon);
        if (g_AppFonts.Header) ImGui::PopFont();

        ImGui::SetCursorScreenPos(ImVec2(wp.x + 24.0f, iconY + badge + 14.0f));
        if (g_AppFonts.Bold) ImGui::PushFont(g_AppFonts.Bold);
        float tW = ImGui::CalcTextSize(title).x;
        ImGui::SetCursorPosX((std::max)(16.0f, (ws.x - tW) * 0.5f));
        ImGui::TextColored(pal.TextPrimary, "%s", title);
        if (g_AppFonts.Bold) ImGui::PopFont();

        if (subtitle && subtitle[0] != '\0') {
            ImGui::Spacing();
            float sW = ImGui::CalcTextSize(subtitle).x;
            if (sW < ws.x - 40.0f) {
                ImGui::SetCursorPosX((ws.x - sW) * 0.5f);
                ImGui::TextColored(pal.TextSecondary, "%s", subtitle);
            } else {
                ImGui::TextColored(pal.TextSecondary, "%s", subtitle);
            }
        }

        ImGui::EndChild();
        ImGui::PopStyleVar();
        ImGui::PopStyleColor(2);
    }

    // Button color helpers
    static void PushPrimaryButtonStyle() {
        const auto& pal = Palette();
        ImGui::PushStyleColor(ImGuiCol_Button,        pal.AccentBtn);
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, pal.AccentBtnHover);
        ImGui::PushStyleColor(ImGuiCol_ButtonActive,  pal.AccentBtnActive);
        ImGui::PushStyleColor(ImGuiCol_Text,          ImVec4(1.0f, 1.0f, 1.0f, 1.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 8.0f);
    }
    static void PopButtonStyle() {
        ImGui::PopStyleVar();
        ImGui::PopStyleColor(4);
    }

    static void PushSuccessButtonStyle() {
        const auto& pal = Palette();
        ImGui::PushStyleColor(ImGuiCol_Button,        pal.SuccessBtn);
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, pal.SuccessBtnHover);
        ImGui::PushStyleColor(ImGuiCol_ButtonActive,  pal.SuccessBtn);
        ImGui::PushStyleColor(ImGuiCol_Text,          ImVec4(1.0f, 1.0f, 1.0f, 1.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 8.0f);
    }

    static void PushDangerButtonStyle() {
        const auto& pal = Palette();
        ImGui::PushStyleColor(ImGuiCol_Button,        pal.DangerBtn);
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, pal.DangerBtnHover);
        ImGui::PushStyleColor(ImGuiCol_ButtonActive,  pal.DangerBtn);
        ImGui::PushStyleColor(ImGuiCol_Text,          ImVec4(1.0f, 1.0f, 1.0f, 1.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 8.0f);
    }

    static void PushSecondaryButtonStyle() {
        const auto& pal = Palette();
        ImGui::PushStyleColor(ImGuiCol_Button,        pal.CardElevated);
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, pal.FrameBgHovered);
        ImGui::PushStyleColor(ImGuiCol_ButtonActive,  pal.FrameBgActive);
        ImGui::PushStyleColor(ImGuiCol_Text,          pal.TextPrimary);
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 8.0f);
    }

private:
    static ThemePalette BuildDarkPalette() {
        ThemePalette p;
        p.themeId = 0;
        p.isLight = false;

        p.WindowBg       = ImVec4(0.035f, 0.051f, 0.078f, 1.00f); // #090D14
        p.TopBarBg       = ImVec4(0.047f, 0.067f, 0.106f, 1.00f); // #0C111B
        p.SidebarBg      = ImVec4(0.043f, 0.059f, 0.094f, 1.00f); // #0B0F18
        p.ContentBg      = ImVec4(0.055f, 0.075f, 0.118f, 1.00f); // #0E131E
        p.CardBg         = ImVec4(0.075f, 0.102f, 0.157f, 1.00f); // #131A28
        p.CardElevated   = ImVec4(0.102f, 0.137f, 0.208f, 1.00f); // #1A2335
        p.CardHighlight  = ImVec4(0.067f, 0.122f, 0.184f, 1.00f); // #111F2F
        p.FrameBg        = ImVec4(0.098f, 0.129f, 0.192f, 1.00f);
        p.FrameBgHovered = ImVec4(0.137f, 0.180f, 0.263f, 1.00f);
        p.FrameBgActive  = ImVec4(0.173f, 0.224f, 0.322f, 1.00f);
        p.PopupBg        = ImVec4(0.082f, 0.110f, 0.169f, 0.99f);

        p.BorderSubtle   = ImVec4(0.145f, 0.192f, 0.275f, 0.85f);
        p.BorderDefault  = ImVec4(0.188f, 0.247f, 0.349f, 1.00f);

        p.TextPrimary    = ImVec4(0.945f, 0.961f, 0.980f, 1.00f); // #F1F5FA
        p.TextSecondary  = ImVec4(0.596f, 0.659f, 0.753f, 1.00f); // #98A8C0
        p.TextMuted      = ImVec4(0.420f, 0.482f, 0.576f, 1.00f);

        p.Accent         = ImVec4(0.290f, 0.729f, 0.988f, 1.00f); // #4ABAF C
        p.AccentBtn      = ImVec4(0.145f, 0.447f, 0.918f, 1.00f);
        p.AccentBtnHover = ImVec4(0.200f, 0.533f, 0.980f, 1.00f);
        p.AccentBtnActive= ImVec4(0.118f, 0.380f, 0.820f, 1.00f);
        p.AccentSoft     = ImVec4(0.145f, 0.447f, 0.918f, 0.20f);

        p.BrandTeal      = ImVec4(0.078f, 0.722f, 0.651f, 1.00f); // #14B8A6
        p.BrandTealSoft  = ImVec4(0.078f, 0.722f, 0.651f, 0.18f);

        p.Success        = ImVec4(0.204f, 0.867f, 0.569f, 1.00f);
        p.SuccessBtn     = ImVec4(0.059f, 0.490f, 0.290f, 1.00f);
        p.SuccessBtnHover= ImVec4(0.078f, 0.600f, 0.361f, 1.00f);
        p.SuccessSoft    = ImVec4(0.063f, 0.320f, 0.188f, 0.65f);

        p.Warning        = ImVec4(0.961f, 0.675f, 0.157f, 1.00f);
        p.WarningSoft    = ImVec4(0.400f, 0.240f, 0.045f, 0.65f);

        p.Danger         = ImVec4(0.973f, 0.443f, 0.443f, 1.00f);
        p.DangerBtn      = ImVec4(0.690f, 0.165f, 0.196f, 1.00f);
        p.DangerBtnHover = ImVec4(0.835f, 0.216f, 0.251f, 1.00f);
        p.DangerSoft     = ImVec4(0.420f, 0.106f, 0.125f, 0.72f);

        p.NavActiveBg    = ImVec4(0.118f, 0.208f, 0.345f, 0.92f);
        p.NavActiveHover = ImVec4(0.145f, 0.251f, 0.412f, 1.00f);
        p.NavActiveText  = ImVec4(0.490f, 0.824f, 0.996f, 1.00f);
        p.NavBarAccent   = ImVec4(0.290f, 0.729f, 0.988f, 1.00f);
        return p;
    }

    static ThemePalette BuildLightPalette() {
        ThemePalette p;
        p.themeId = 1;
        p.isLight = true;

        p.WindowBg       = ImVec4(0.933f, 0.949f, 0.973f, 1.00f); // #EEF2F8
        p.TopBarBg       = ImVec4(1.000f, 1.000f, 1.000f, 1.00f);
        p.SidebarBg      = ImVec4(0.969f, 0.976f, 0.992f, 1.00f);
        p.ContentBg      = ImVec4(0.949f, 0.961f, 0.980f, 1.00f);
        p.CardBg         = ImVec4(1.000f, 1.000f, 1.000f, 1.00f);
        p.CardElevated   = ImVec4(0.933f, 0.953f, 0.980f, 1.00f);
        p.CardHighlight  = ImVec4(0.929f, 0.965f, 1.000f, 1.00f);
        p.FrameBg        = ImVec4(0.914f, 0.933f, 0.965f, 1.00f);
        p.FrameBgHovered = ImVec4(0.859f, 0.890f, 0.941f, 1.00f);
        p.FrameBgActive  = ImVec4(0.792f, 0.835f, 0.910f, 1.00f);
        p.PopupBg        = ImVec4(1.000f, 1.000f, 1.000f, 0.99f);

        p.BorderSubtle   = ImVec4(0.847f, 0.878f, 0.922f, 1.00f);
        p.BorderDefault  = ImVec4(0.761f, 0.808f, 0.875f, 1.00f);

        p.TextPrimary    = ImVec4(0.059f, 0.090f, 0.165f, 1.00f); // #0F172A
        p.TextSecondary  = ImVec4(0.278f, 0.333f, 0.412f, 1.00f); // #475569
        p.TextMuted      = ImVec4(0.420f, 0.475f, 0.557f, 1.00f);

        p.Accent         = ImVec4(0.145f, 0.388f, 0.922f, 1.00f); // #2563EB
        p.AccentBtn      = ImVec4(0.145f, 0.388f, 0.922f, 1.00f);
        p.AccentBtnHover = ImVec4(0.114f, 0.310f, 0.847f, 1.00f);
        p.AccentBtnActive= ImVec4(0.094f, 0.255f, 0.741f, 1.00f);
        p.AccentSoft     = ImVec4(0.145f, 0.388f, 0.922f, 0.14f);

        p.BrandTeal      = ImVec4(0.051f, 0.580f, 0.533f, 1.00f); // #0D9488
        p.BrandTealSoft  = ImVec4(0.051f, 0.580f, 0.533f, 0.14f);

        p.Success        = ImVec4(0.020f, 0.588f, 0.412f, 1.00f);
        p.SuccessBtn     = ImVec4(0.020f, 0.588f, 0.412f, 1.00f);
        p.SuccessBtnHover= ImVec4(0.016f, 0.471f, 0.341f, 1.00f);
        p.SuccessSoft    = ImVec4(0.843f, 0.969f, 0.906f, 1.00f);

        p.Warning        = ImVec4(0.851f, 0.467f, 0.024f, 1.00f);
        p.WarningSoft    = ImVec4(0.996f, 0.941f, 0.808f, 1.00f);

        p.Danger         = ImVec4(0.863f, 0.149f, 0.149f, 1.00f);
        p.DangerBtn      = ImVec4(0.863f, 0.149f, 0.149f, 1.00f);
        p.DangerBtnHover = ImVec4(0.725f, 0.110f, 0.110f, 1.00f);
        p.DangerSoft     = ImVec4(0.996f, 0.886f, 0.886f, 1.00f);

        p.NavActiveBg    = ImVec4(0.875f, 0.922f, 0.996f, 1.00f);
        p.NavActiveHover = ImVec4(0.820f, 0.886f, 0.992f, 1.00f);
        p.NavActiveText  = ImVec4(0.114f, 0.310f, 0.847f, 1.00f);
        p.NavBarAccent   = ImVec4(0.145f, 0.388f, 0.922f, 1.00f);
        return p;
    }

    static ThemePalette BuildCyberPalette() {
        ThemePalette p = BuildDarkPalette();
        p.themeId = 2;
        p.isLight = false;

        p.WindowBg       = ImVec4(0.016f, 0.024f, 0.055f, 1.00f);
        p.TopBarBg       = ImVec4(0.024f, 0.035f, 0.078f, 1.00f);
        p.SidebarBg      = ImVec4(0.020f, 0.031f, 0.071f, 1.00f);
        p.ContentBg      = ImVec4(0.027f, 0.043f, 0.094f, 1.00f);
        p.CardBg         = ImVec4(0.039f, 0.063f, 0.133f, 1.00f);
        p.CardElevated   = ImVec4(0.059f, 0.098f, 0.196f, 1.00f);
        p.CardHighlight  = ImVec4(0.035f, 0.098f, 0.184f, 1.00f);
        p.FrameBg        = ImVec4(0.047f, 0.078f, 0.157f, 1.00f);
        p.FrameBgHovered = ImVec4(0.078f, 0.129f, 0.247f, 1.00f);
        p.FrameBgActive  = ImVec4(0.102f, 0.180f, 0.329f, 1.00f);
        p.PopupBg        = ImVec4(0.035f, 0.059f, 0.125f, 0.99f);

        p.BorderSubtle   = ImVec4(0.063f, 0.251f, 0.451f, 0.72f);
        p.BorderDefault  = ImVec4(0.078f, 0.361f, 0.627f, 0.90f);

        p.TextPrimary    = ImVec4(0.925f, 0.988f, 1.000f, 1.00f);
        p.TextSecondary  = ImVec4(0.510f, 0.780f, 0.945f, 1.00f);
        p.TextMuted      = ImVec4(0.350f, 0.560f, 0.720f, 1.00f);

        p.Accent         = ImVec4(0.000f, 0.831f, 1.000f, 1.00f); // #00D4FF
        p.AccentBtn      = ImVec4(0.000f, 0.569f, 0.878f, 1.00f);
        p.AccentBtnHover = ImVec4(0.000f, 0.690f, 0.980f, 1.00f);
        p.AccentBtnActive= ImVec4(0.000f, 0.478f, 0.761f, 1.00f);
        p.AccentSoft     = ImVec4(0.000f, 0.749f, 0.949f, 0.18f);

        p.BrandTeal      = ImVec4(0.000f, 0.961f, 0.769f, 1.00f); // #00F5C4
        p.BrandTealSoft  = ImVec4(0.000f, 0.961f, 0.769f, 0.16f);

        p.Success        = ImVec4(0.000f, 0.949f, 0.667f, 1.00f);
        p.SuccessBtn     = ImVec4(0.000f, 0.549f, 0.412f, 1.00f);
        p.SuccessBtnHover= ImVec4(0.000f, 0.678f, 0.510f, 1.00f);
        p.SuccessSoft    = ImVec4(0.000f, 0.349f, 0.251f, 0.65f);

        p.NavActiveBg    = ImVec4(0.000f, 0.329f, 0.549f, 0.65f);
        p.NavActiveHover = ImVec4(0.000f, 0.412f, 0.667f, 0.80f);
        p.NavActiveText  = ImVec4(0.000f, 0.922f, 1.000f, 1.00f);
        p.NavBarAccent   = ImVec4(0.000f, 0.922f, 1.000f, 1.00f);
        return p;
    }

    static void ApplyPaletteToImGui(const ThemePalette& p) {
        ImGuiStyle& style = ImGui::GetStyle();
        ImVec4* colors    = style.Colors;

        // Geometry
        style.WindowRounding    = 12.0f;
        style.ChildRounding     = 12.0f;
        style.FrameRounding     = 8.0f;
        style.PopupRounding     = 10.0f;
        style.ScrollbarRounding = 8.0f;
        style.GrabRounding      = 8.0f;
        style.TabRounding       = 8.0f;

        // Spacing
        style.WindowPadding     = ImVec2(18.0f, 16.0f);
        style.FramePadding      = ImVec2(12.0f, 7.0f);
        style.CellPadding       = ImVec2(10.0f, 8.0f);
        style.ItemSpacing       = ImVec2(10.0f, 8.0f);
        style.ItemInnerSpacing  = ImVec2(8.0f, 6.0f);
        style.IndentSpacing     = 18.0f;
        style.ScrollbarSize     = 9.0f;
        style.GrabMinSize       = 10.0f;

        // Borders
        style.WindowBorderSize  = 1.0f;
        style.ChildBorderSize   = 1.0f;
        style.PopupBorderSize   = 1.0f;
        style.FrameBorderSize   = 0.0f;
        style.TabBorderSize     = 0.0f;
        style.TabBarBorderSize  = 1.0f;

        colors[ImGuiCol_WindowBg]              = p.WindowBg;
        colors[ImGuiCol_ChildBg]               = p.CardBg;
        colors[ImGuiCol_PopupBg]               = p.PopupBg;

        colors[ImGuiCol_Text]                  = p.TextPrimary;
        colors[ImGuiCol_TextDisabled]          = p.TextSecondary;

        colors[ImGuiCol_Border]                = p.BorderSubtle;
        colors[ImGuiCol_BorderShadow]          = ImVec4(0, 0, 0, 0);

        colors[ImGuiCol_FrameBg]               = p.FrameBg;
        colors[ImGuiCol_FrameBgHovered]        = p.FrameBgHovered;
        colors[ImGuiCol_FrameBgActive]         = p.FrameBgActive;

        colors[ImGuiCol_TitleBg]               = p.TopBarBg;
        colors[ImGuiCol_TitleBgActive]         = p.CardElevated;
        colors[ImGuiCol_TitleBgCollapsed]      = p.TopBarBg;
        colors[ImGuiCol_MenuBarBg]             = p.TopBarBg;

        colors[ImGuiCol_ScrollbarBg]           = WithAlpha(p.SidebarBg, 0.45f);
        colors[ImGuiCol_ScrollbarGrab]         = WithAlpha(p.TextMuted, 0.55f);
        colors[ImGuiCol_ScrollbarGrabHovered]  = WithAlpha(p.TextSecondary, 0.75f);
        colors[ImGuiCol_ScrollbarGrabActive]   = p.Accent;

        colors[ImGuiCol_CheckMark]             = p.Success;
        colors[ImGuiCol_SliderGrab]            = p.Accent;
        colors[ImGuiCol_SliderGrabActive]      = p.AccentBtnHover;

        colors[ImGuiCol_Button]                = p.CardElevated;
        colors[ImGuiCol_ButtonHovered]         = p.FrameBgHovered;
        colors[ImGuiCol_ButtonActive]          = p.AccentBtn;

        colors[ImGuiCol_Header]                = p.NavActiveBg;
        colors[ImGuiCol_HeaderHovered]         = p.FrameBgHovered;
        colors[ImGuiCol_HeaderActive]          = p.AccentBtn;

        colors[ImGuiCol_Separator]             = p.BorderSubtle;
        colors[ImGuiCol_SeparatorHovered]      = p.BorderDefault;
        colors[ImGuiCol_SeparatorActive]       = p.Accent;

        colors[ImGuiCol_ResizeGrip]            = WithAlpha(p.Accent, 0.20f);
        colors[ImGuiCol_ResizeGripHovered]     = WithAlpha(p.Accent, 0.55f);
        colors[ImGuiCol_ResizeGripActive]      = WithAlpha(p.Accent, 0.90f);

        colors[ImGuiCol_Tab]                   = p.CardBg;
        colors[ImGuiCol_TabHovered]            = p.FrameBgHovered;
        colors[ImGuiCol_TabSelected]           = p.NavActiveBg;
        colors[ImGuiCol_TabSelectedOverline]   = p.Accent;
        colors[ImGuiCol_TabUnfocused]          = p.SidebarBg;
        colors[ImGuiCol_TabUnfocusedActive]    = p.CardElevated;

        colors[ImGuiCol_PlotLines]             = p.Accent;
        colors[ImGuiCol_PlotLinesHovered]      = p.BrandTeal;
        colors[ImGuiCol_PlotHistogram]         = p.Success;
        colors[ImGuiCol_PlotHistogramHovered]  = p.BrandTeal;

        colors[ImGuiCol_TableHeaderBg]         = p.CardElevated;
        colors[ImGuiCol_TableBorderStrong]     = p.BorderDefault;
        colors[ImGuiCol_TableBorderLight]      = p.BorderSubtle;
        colors[ImGuiCol_TableRowBg]            = ImVec4(0, 0, 0, 0);
        colors[ImGuiCol_TableRowBgAlt]         = p.isLight ? ImVec4(0.05f, 0.10f, 0.20f, 0.03f) : ImVec4(1, 1, 1, 0.025f);

        colors[ImGuiCol_TextSelectedBg]        = WithAlpha(p.Accent, 0.30f);
        colors[ImGuiCol_DragDropTarget]        = p.Success;
        colors[ImGuiCol_NavHighlight]          = p.Accent;
        colors[ImGuiCol_NavWindowingHighlight] = ImVec4(1, 1, 1, 0.70f);
        colors[ImGuiCol_NavWindowingDimBg]     = ImVec4(0, 0, 0, 0.50f);
        colors[ImGuiCol_ModalWindowDimBg]      = p.isLight ? ImVec4(0.08f, 0.12f, 0.22f, 0.45f) : ImVec4(0.02f, 0.03f, 0.06f, 0.74f);
    }
};

} // namespace PreserveData
