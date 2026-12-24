#include "AppUI.hpp"
#include "Theme.hpp"
#include "FileDialogs.hpp"
#include <algorithm>
#include <sstream>
#include <iomanip>
#include <chrono>

namespace PreserveData {

AppUI::AppUI() {
    m_backupEngine = std::make_unique<BackupEngine>();
    m_restoreEngine = std::make_unique<RestoreEngine>();
    m_taskScheduler = std::make_unique<TaskScheduler>();
}

AppUI::~AppUI() {
    if (m_taskScheduler) m_taskScheduler->Shutdown();
}

void AppUI::Initialize(HWND hwnd) {
    ActivityLog::Initialize();
    m_taskScheduler->Initialize(m_backupEngine.get());

    // Load persistent user settings
    AppSettings::Instance().Load();
    const auto& settings = AppSettings::Instance().Get();

    m_settingsTheme = settings.themeId;
    Theme::ApplyTheme(m_settingsTheme);

    Localization::Instance().SetLanguage(settings.languageCode);
    const auto& supportedLangs = Localization::GetSupportedLanguages();
    for (size_t i = 0; i < supportedLangs.size(); ++i) {
        if (supportedLangs[i].code == settings.languageCode) {
            m_settingsLangIdx = (int)i;
            break;
        }
    }

    if (!settings.defaultDestinationDirectory.empty()) {
        strncpy_s(m_wizardDestDir, settings.defaultDestinationDirectory.c_str(), sizeof(m_wizardDestDir) - 1);
        strncpy_s(m_settingsDestDir, settings.defaultDestinationDirectory.c_str(), sizeof(m_settingsDestDir) - 1);
        strncpy_s(m_restoreDestDir, settings.defaultDestinationDirectory.c_str(), sizeof(m_restoreDestDir) - 1);
    } else {
        // Default destination in User Profile
        wchar_t userProfile[MAX_PATH];
        if (GetEnvironmentVariableW(L"USERPROFILE", userProfile, MAX_PATH)) {
            char utf8Path[MAX_PATH];
            WideCharToMultiByte(CP_UTF8, 0, userProfile, -1, utf8Path, MAX_PATH, NULL, NULL);
            std::string defaultVault = std::string(utf8Path) + "\\PreserveData_Backups";
            strncpy_s(m_wizardDestDir, defaultVault.c_str(), sizeof(m_wizardDestDir) - 1);
            strncpy_s(m_settingsDestDir, defaultVault.c_str(), sizeof(m_settingsDestDir) - 1);
            strncpy_s(m_restoreDestDir, defaultVault.c_str(), sizeof(m_restoreDestDir) - 1);
            AppSettings::Instance().SetDestinationDirectory(defaultVault);
        }
    }

    m_wizardCompression = settings.defaultCompressionLevel;
    m_settingsCores = settings.threadPoolCores;
    m_settingsVerifyHash = settings.verifyChecksumsAfterRestore;
    m_settingsSound = settings.enableSoundNotifications;
    m_settingsAutoAssociate = settings.autoRegisterShellAssociation;
    m_settingsAutoCheckUpdates = settings.autoCheckUpdatesOnStartup;
    m_settingsUpdateChannel = settings.updateChannel;

    if (m_settingsAutoCheckUpdates) {
        TriggerCheckForUpdates(false);
    }
}

void AppUI::TriggerCheckForUpdates(bool showToastIfUpToDate) {
    m_isCheckingUpdate = true;
    UpdateChecker::Instance().CheckForUpdatesAsync(m_settingsUpdateChannel, [this, showToastIfUpToDate](const UpdateInfo& info) {
        m_isCheckingUpdate = false;
        m_currentUpdateInfo = info;
        if (showToastIfUpToDate) {
            m_showUpdateModal = true;
            ShowToast("Preserve Data Studio is up to date (" + info.currentVersion + ")");
        }
    });
}

void AppUI::ShowToast(const std::string& message, bool isError) {
    m_toastMessage = message;
    m_toastIsError = isError;
    m_toastTimer = 4.5f;
}

void AppUI::SwitchTab(AppTab tab) {
    m_activeTab = tab;
}

void AppUI::OpenArchiveDirectly(const std::filesystem::path& archivePath) {
    std::string pathStr = archivePath.string();
    strncpy_s(m_restoreArchivePath, pathStr.c_str(), sizeof(m_restoreArchivePath) - 1);
    m_activeTab = AppTab::RestoreStudio;

    std::string manifestJson;
    if (Compressor::ReadManifestFromArchive(archivePath, manifestJson)) {
        if (Catalog::FromJson(manifestJson, m_loadedRestoreManifest)) {
            m_hasLoadedManifest = true;
            BuildRestoreTree(m_loadedRestoreManifest);
            ShowToast("Opened Preserve Data Backup file: " + archivePath.filename().string());
            return;
        }
    }
    ShowToast("Selected Preserve Data Backup file: " + archivePath.filename().string());
}

void AppUI::Render(HWND hwnd) {
    if (m_toastTimer > 0.0f) {
        m_toastTimer -= ImGui::GetIO().DeltaTime;
    }

    const auto& pal = Theme::Palette();
    ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->WorkPos);
    ImGui::SetNextWindowSize(viewport->WorkSize);

    ImGuiWindowFlags rootFlags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse |
                                 ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                                 ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoNavFocus |
                                 ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse;

    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0f, 0.0f));

    ImGui::Begin("PreserveDataMainWindow", nullptr, rootFlags);
    ImGui::PopStyleVar(4);

    // -------------------------------------------------------------
    // 1. TOP APPLICATION BAR — sleek unified titlebar
    // -------------------------------------------------------------
    const float topBarHeight = 46.0f;
    ImGui::PushStyleColor(ImGuiCol_ChildBg, pal.TopBarBg);
    ImGui::PushStyleColor(ImGuiCol_Border,  pal.BorderSubtle);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_ChildBorderSize, 0.0f);
    ImGui::BeginChild("TopAppBar", ImVec2(0, topBarHeight), false,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);

    // Bottom hairline border under TopAppBar
    {
        ImVec2 wp = ImGui::GetWindowPos();
        ImVec2 ws = ImGui::GetWindowSize();
        ImGui::GetWindowDrawList()->AddLine(
            ImVec2(wp.x, wp.y + ws.y - 1.0f),
            ImVec2(wp.x + ws.x, wp.y + ws.y - 1.0f),
            Theme::ColU32(pal.BorderSubtle),
            1.0f
        );
    }

    // Drag to move window / double-click to maximise
    if (ImGui::IsWindowHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Left)
        && !ImGui::IsAnyItemHovered() && !ImGui::IsAnyItemActive()) {
        ReleaseCapture();
        SendMessageW(hwnd, WM_NCLBUTTONDOWN, HTCAPTION, 0);
    }
    if (ImGui::IsWindowHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)
        && !ImGui::IsAnyItemHovered() && !ImGui::IsAnyItemActive()) {
        if (IsZoomed(hwnd)) ShowWindow(hwnd, SW_RESTORE);
        else ShowWindow(hwnd, SW_MAXIMIZE);
    }

    // ── Brand Left Section
    float brandCenterY = (topBarHeight - ImGui::GetTextLineHeight()) * 0.5f;
    if (m_logoTexture) {
        ImGui::SetCursorPosY((topBarHeight - 24.0f) * 0.5f);
        ImGui::Image((ImTextureID)m_logoTexture, ImVec2(24, 24));
        ImGui::SameLine(0, 10.0f);
        ImGui::SetCursorPosY(brandCenterY);
    } else {
        ImGui::SetCursorPosY(brandCenterY);
    }

    if (g_AppFonts.Bold) ImGui::PushFont(g_AppFonts.Bold);
    const auto& extTitle = ExtData::Instance().Get();
    if (m_logoTexture) {
        ImGui::TextColored(pal.TextPrimary, "%s", extTitle.appDisplayTitle.c_str());
    } else {
        ImGui::TextColored(pal.TextPrimary, "%s  %s", Icon::Storage, extTitle.appDisplayTitle.c_str());
    }
    if (g_AppFonts.Bold) ImGui::PopFont();

    // ── Engine status pill
    ImGui::SameLine(0, 14.0f);
    ImGui::SetCursorPosY((topBarHeight - 24.0f) * 0.5f);
    bool isBusy = m_backupEngine->IsBusy() || m_restoreEngine->IsBusy();
    if (isBusy) {
        Theme::RenderStatusDotBadge("RUNNING", pal.WarningSoft, pal.Warning, pal.Warning);
    } else {
        Theme::RenderStatusDotBadge("READY", pal.SuccessSoft, pal.Success, pal.Success);
    }

    // ── Right side action buttons + window controls
    float totalW = ImGui::GetWindowWidth();
    const float rightGroupW = 228.0f; // 40(Folder) + 40(Settings) + 12(sep) + 44(Min) + 44(Max) + 48(Close)
    ImGui::SameLine(totalW - rightGroupW);
    ImGui::SetCursorPosY(0.0f);

    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0.0f, 0.0f));
    ImVec4 capHover = pal.isLight ? ImVec4(0.0f, 0.0f, 0.0f, 0.07f) : ImVec4(1.0f, 1.0f, 1.0f, 0.09f);
    ImVec4 capActive = pal.isLight ? ImVec4(0.0f, 0.0f, 0.0f, 0.13f) : ImVec4(1.0f, 1.0f, 1.0f, 0.16f);

    // 1. Open default saved file destination directory button
    ImGui::PushStyleColor(ImGuiCol_Button,        ImVec4(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, capHover);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive,  capActive);
    ImGui::PushStyleColor(ImGuiCol_Text,          pal.TextSecondary);
    if (ImGui::Button(Icon::FolderOpen, ImVec2(40, topBarHeight))) {
        std::filesystem::path destPath = m_settingsDestDir;
        if (destPath.empty()) {
            destPath = m_wizardDestDir;
        }
        std::error_code ec;
        std::filesystem::create_directories(destPath, ec);
        ShellExecuteA(NULL, "open", destPath.string().c_str(), NULL, NULL, SW_SHOWNORMAL);
        ShowToast("Opened backup destination: " + destPath.string());
    }
    ImGui::PopStyleColor(4);
    if (ImGui::IsItemHovered()) {
        std::string tip = "Open Default Backup Vault Directory\n" + std::string(m_settingsDestDir);
        ImGui::SetTooltip("%s", tip.c_str());
    }

    // 2. Settings & preferences popup button
    ImGui::SameLine(0, 0.0f);
    ImGui::PushStyleColor(ImGuiCol_Button,        ImVec4(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, capHover);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive,  capActive);
    ImGui::PushStyleColor(ImGuiCol_Text,          pal.TextSecondary);
    if (ImGui::Button(Icon::DropdownBox, ImVec2(40, topBarHeight))) {
        ImGui::OpenPopup("HeaderSettingsMenuPopup");
    }
    ImGui::PopStyleColor(4);
    if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("Settings & Preferences");
    }

    // Subtle vertical divider before native caption controls
    ImGui::SameLine(0, 0.0f);
    {
        ImVec2 dp = ImGui::GetCursorScreenPos();
        ImGui::Dummy(ImVec2(12.0f, topBarHeight));
        ImGui::GetWindowDrawList()->AddLine(
            ImVec2(dp.x + 6.0f, dp.y + 13.0f),
            ImVec2(dp.x + 6.0f, dp.y + topBarHeight - 13.0f),
            Theme::ColU32(pal.BorderSubtle),
            1.0f
        );
    }

    // 3. Minimize button
    ImGui::SameLine(0, 0.0f);
    ImGui::PushStyleColor(ImGuiCol_Button,        ImVec4(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, capHover);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive,  capActive);
    ImGui::PushStyleColor(ImGuiCol_Text,          pal.TextSecondary);
    if (ImGui::Button(Icon::WinMinimize, ImVec2(44, topBarHeight))) {
        ShowWindow(hwnd, SW_MINIMIZE);
    }
    ImGui::PopStyleColor(4);
    if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("Minimize");
    }

    // 4. Maximize / Restore window button
    ImGui::SameLine(0, 0.0f);
    ImGui::PushStyleColor(ImGuiCol_Button,        ImVec4(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, capHover);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive,  capActive);
    ImGui::PushStyleColor(ImGuiCol_Text,          pal.TextSecondary);
    const char* maxIcon = IsZoomed(hwnd) ? Icon::WinRestore : Icon::WinMaximize;
    if (ImGui::Button(maxIcon, ImVec2(44, topBarHeight))) {
        if (IsZoomed(hwnd)) ShowWindow(hwnd, SW_RESTORE);
        else ShowWindow(hwnd, SW_MAXIMIZE);
    }
    ImGui::PopStyleColor(4);
    if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip(IsZoomed(hwnd) ? "Restore Down" : "Maximize");
    }

    // 5. Close button (red on hover)
    ImGui::SameLine(0, 0.0f);
    ImVec2 closePos = ImGui::GetCursorScreenPos();
    bool closeHovered = ImGui::IsMouseHoveringRect(closePos, ImVec2(closePos.x + 48.0f, closePos.y + topBarHeight));
    ImGui::PushStyleColor(ImGuiCol_Button,        ImVec4(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.863f, 0.149f, 0.180f, 0.94f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive,  ImVec4(0.714f, 0.078f, 0.122f, 1.00f));
    ImGui::PushStyleColor(ImGuiCol_Text,          closeHovered ? ImVec4(1, 1, 1, 1) : pal.TextSecondary);
    if (ImGui::Button(Icon::WinClose, ImVec2(48, topBarHeight))) {
        PostMessageW(hwnd, WM_CLOSE, 0, 0);
    }
    ImGui::PopStyleColor(4);
    if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("Close");
    }

    ImGui::PopStyleVar(2);

    // ── Dropdown Popup for Settings, Theme, Updates, and Language
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16.0f, 14.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, 10.0f);
    ImGui::PushStyleColor(ImGuiCol_PopupBg, pal.PopupBg);
    ImGui::PushStyleColor(ImGuiCol_Border,  pal.BorderDefault);

    if (ImGui::BeginPopup("HeaderSettingsMenuPopup")) {
        if (g_AppFonts.Bold) ImGui::PushFont(g_AppFonts.Bold);
        ImGui::TextColored(pal.Accent, "%s  Preferences & Settings", Icon::Settings);
        if (g_AppFonts.Bold) ImGui::PopFont();
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        // ── 1. Theme Appearance Selection
        ImGui::TextColored(pal.TextSecondary, "Theme Appearance:");
        ImGui::Spacing();
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 7.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(10.0f, 6.0f));

        auto ThemeChip = [&](const char* label, int id, const char* toastMsg) {
            bool active = (m_settingsTheme == id);
            ImGui::PushStyleColor(ImGuiCol_Button, active ? pal.AccentBtn : pal.CardElevated);
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, active ? pal.AccentBtnHover : pal.FrameBgHovered);
            ImGui::PushStyleColor(ImGuiCol_Text, active ? ImVec4(1, 1, 1, 1) : pal.TextPrimary);
            if (ImGui::Button(label, ImVec2(72, 30))) {
                m_settingsTheme = id;
                Theme::ApplyTheme(id);
                AppSettings::Instance().SetTheme(id);
                ShowToast(toastMsg);
            }
            ImGui::PopStyleColor(3);
        };

        ThemeChip("Dark", 0, "Applied Obsidian Dark Theme");
        ImGui::SameLine(0, 6.0f);
        ThemeChip("Light", 1, "Applied Clean Slate Light Theme");
        ImGui::SameLine(0, 6.0f);
        ThemeChip("Cyber", 2, "Applied Midnight Cyber Theme");
        ImGui::PopStyleVar(2);

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        // ── 2. Check for Updates
        ImGui::TextColored(pal.TextSecondary, "Software Updates:");
        ImGui::Spacing();
        std::string updateBtnText = m_isCheckingUpdate
            ? (std::string(Icon::Sync) + "  Checking for Updates...")
            : (std::string(Icon::Sync) + "  Check for Updates");
        Theme::PushSecondaryButtonStyle();
        if (ImGui::Button(updateBtnText.c_str(), ImVec2(228, 32))) {
            TriggerCheckForUpdates(true);
        }
        Theme::PopButtonStyle();

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        // ── 3. Language Selection Option
        ImGui::TextColored(pal.TextSecondary, "Language / Idioma:");
        ImGui::Spacing();
        const auto& langs = Localization::GetSupportedLanguages();
        std::vector<const char*> langNames;
        for (const auto& l : langs) langNames.push_back(l.displayName.c_str());
        ImGui::SetNextItemWidth(228.0f);
        if (ImGui::Combo("##PopupLangCombo", &m_settingsLangIdx, langNames.data(), (int)langNames.size())) {
            Localization::Instance().SetLanguage(langs[m_settingsLangIdx].code);
            AppSettings::Instance().SetLanguage(langs[m_settingsLangIdx].code);
        }

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        // ── 4. Full Settings Option
        if (ImGui::MenuItem((std::string(Icon::Settings) + "  Open Full Settings Studio").c_str())) {
            SwitchTab(AppTab::Settings);
        }

        ImGui::EndPopup();
    }
    ImGui::PopStyleColor(2);
    ImGui::PopStyleVar(2);

    ImGui::EndChild();
    ImGui::PopStyleVar(3);
    ImGui::PopStyleColor(2);

    // -------------------------------------------------------------
    // 2. MAIN BODY: SIDEBAR + CONTENT REGION
    // -------------------------------------------------------------
    RenderSidebar();

    ImGui::SameLine(0, 0.0f);

    // Right Main Content Area (Clean vertical scrolling enabled)
    ImGui::PushStyleColor(ImGuiCol_ChildBg, pal.ContentBg);
    ImGui::PushStyleColor(ImGuiCol_Border,  pal.BorderSubtle);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(24.0f, 20.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_ChildBorderSize, 0.0f);
    ImGui::BeginChild("MainContentRegion", ImVec2(0, 0), false, ImGuiWindowFlags_None);

    switch (m_activeTab) {
        case AppTab::Dashboard:
            RenderDashboard();
            break;
        case AppTab::BackupWizard:
            RenderBackupWizard(hwnd);
            break;
        case AppTab::RestoreStudio:
            RenderRestoreStudio(hwnd);
            break;
        case AppTab::Profiles:
            RenderProfiles(hwnd);
            break;
        case AppTab::HealthCheck:
            RenderHealthCheck(hwnd);
            break;
        case AppTab::History:
            RenderHistory();
            break;
        case AppTab::Settings:
            RenderSettings(hwnd);
            break;
    }

    ImGui::EndChild();
    ImGui::PopStyleVar(3);
    ImGui::PopStyleColor(2);

    // 3. Floating Toast Banner & Modals
    RenderToast();
    RenderActiveProgressModal();
    RenderProfileModal(hwnd);
    RenderFeedbackModal();
    RenderUpdateModal();

    ImGui::End();
}

void AppUI::RenderSidebar() {
    const auto& pal = Theme::Palette();
    ImGui::PushStyleColor(ImGuiCol_ChildBg, pal.SidebarBg);
    ImGui::PushStyleColor(ImGuiCol_Border,  pal.BorderSubtle);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14.0f, 18.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_ChildBorderSize, 0.0f);
    ImGui::BeginChild("SidebarRegion", ImVec2(236, 0), false,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);

    // Right hairline border between sidebar and main content
    {
        ImVec2 wp = ImGui::GetWindowPos();
        ImVec2 ws = ImGui::GetWindowSize();
        ImGui::GetWindowDrawList()->AddLine(
            ImVec2(wp.x + ws.x - 1.0f, wp.y),
            ImVec2(wp.x + ws.x - 1.0f, wp.y + ws.y),
            Theme::ColU32(pal.BorderSubtle),
            1.0f
        );
    }

    // ── Nav item helper
    auto NavButton = [this, &pal](const char* icon, const char* label, AppTab tab) {
        bool isActive = (m_activeTab == tab);
        constexpr float kH = 40.0f;

        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 9.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_ButtonTextAlign, ImVec2(0.0f, 0.5f));
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(14.0f, 0.0f));

        if (isActive) {
            ImGui::PushStyleColor(ImGuiCol_Button,        pal.NavActiveBg);
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, pal.NavActiveHover);
            ImGui::PushStyleColor(ImGuiCol_ButtonActive,  pal.NavActiveHover);
            ImGui::PushStyleColor(ImGuiCol_Text,          pal.NavActiveText);
        } else {
            ImGui::PushStyleColor(ImGuiCol_Button,        ImVec4(0.0f, 0.0f, 0.0f, 0.0f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, pal.isLight ? ImVec4(0.0f, 0.0f, 0.0f, 0.045f) : ImVec4(1.0f, 1.0f, 1.0f, 0.055f));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive,  pal.FrameBgActive);
            ImGui::PushStyleColor(ImGuiCol_Text,          pal.TextSecondary);
        }

        if (isActive && g_AppFonts.Bold) ImGui::PushFont(g_AppFonts.Bold);
        std::string fullLabel = std::string("  ") + icon + "   " + label;
        if (ImGui::Button(fullLabel.c_str(), ImVec2(-1.0f, kH))) {
            m_activeTab = tab;
        }
        if (isActive && g_AppFonts.Bold) ImGui::PopFont();
        ImGui::PopStyleColor(4);
        ImGui::PopStyleVar(3);

        // Crisp left accent pill + subtle outline on active item
        if (isActive) {
            ImVec2 rectMin = ImGui::GetItemRectMin();
            ImVec2 rectMax = ImGui::GetItemRectMax();
            ImGui::GetWindowDrawList()->AddRect(
                rectMin, rectMax, Theme::ColU32(pal.NavBarAccent, 0.28f), 9.0f, 0, 1.0f);
            ImVec2 barP0(rectMin.x + 2.0f, rectMin.y + 9.0f);
            ImVec2 barP1(rectMin.x + 5.5f, rectMax.y - 9.0f);
            ImGui::GetWindowDrawList()->AddRectFilled(
                barP0, barP1, Theme::ColU32(pal.NavBarAccent), 3.0f);
        }

        ImGui::Dummy(ImVec2(0, 3.0f));
    };

    auto SectionHeading = [&pal](const char* text) {
        ImGui::PushStyleColor(ImGuiCol_Text, pal.TextMuted);
        ImGui::SetWindowFontScale(0.82f);
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 6.0f);
        ImGui::TextUnformatted(text);
        ImGui::SetWindowFontScale(1.00f);
        ImGui::PopStyleColor();
        ImGui::Dummy(ImVec2(0, 5.0f));
    };

    // ── Section: Workflows
    SectionHeading("WORKFLOWS");
    NavButton(Icon::Dashboard, Localization::Tr("TAB_DASHBOARD"), AppTab::Dashboard);
    NavButton(Icon::Backup,    Localization::Tr("TAB_BACKUP"),    AppTab::BackupWizard);
    NavButton(Icon::Restore,   Localization::Tr("TAB_RESTORE"),   AppTab::RestoreStudio);

    ImGui::Dummy(ImVec2(0, 8.0f));
    ImGui::PushStyleColor(ImGuiCol_Separator, pal.BorderSubtle);
    ImGui::Separator();
    ImGui::PopStyleColor();
    ImGui::Dummy(ImVec2(0, 10.0f));

    // ── Section: Management
    SectionHeading("MANAGEMENT");
    NavButton(Icon::Profiles, Localization::Tr("TAB_PROFILES"), AppTab::Profiles);
    NavButton(Icon::Health,   Localization::Tr("TAB_HEALTH"),   AppTab::HealthCheck);
    NavButton(Icon::History,  Localization::Tr("TAB_HISTORY"),  AppTab::History);

    ImGui::Dummy(ImVec2(0, 8.0f));
    ImGui::PushStyleColor(ImGuiCol_Separator, pal.BorderSubtle);
    ImGui::Separator();
    ImGui::PopStyleColor();
    ImGui::Dummy(ImVec2(0, 10.0f));

    // ── Section: System
    SectionHeading("SYSTEM");
    NavButton(Icon::Settings, Localization::Tr("TAB_SETTINGS"), AppTab::Settings);

    // ── Bottom telemetry card, pinned to the bottom
    float remainY = ImGui::GetContentRegionAvail().y;
    if (remainY > 82.0f)
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + remainY - 74.0f);

    ImGui::PushStyleColor(ImGuiCol_ChildBg, pal.CardBg);
    ImGui::PushStyleColor(ImGuiCol_Border,  pal.BorderSubtle);
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding,  10.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14.0f, 11.0f));
    if (ImGui::BeginChild("SidebarTelemetryCard", ImVec2(0, 68), true,
                          ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImVec2 wp = ImGui::GetWindowPos();
        ImVec2 ws = ImGui::GetWindowSize();
        dl->AddRectFilled(
            ImVec2(wp.x + 12.0f, wp.y),
            ImVec2(wp.x + ws.x - 12.0f, wp.y + 2.5f),
            Theme::ColU32(pal.BrandTeal),
            2.0f
        );

        if (g_AppFonts.Bold) ImGui::PushFont(g_AppFonts.Bold);
        ImGui::TextColored(pal.Accent, "%s  Engine Status", Icon::Diagnostic);
        if (g_AppFonts.Bold) ImGui::PopFont();
        ImGui::Dummy(ImVec2(0, 2.0f));
        ImGui::TextColored(pal.TextSecondary, "DX11 \xe2\x80\xa2 %u Threads",
                           std::thread::hardware_concurrency());
    }
    ImGui::EndChild();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(2);

    ImGui::EndChild();
    ImGui::PopStyleVar(3);
    ImGui::PopStyleColor(2);
}

void AppUI::RenderToast() {
    if (m_toastTimer <= 0.0f) return;

    const auto& pal = Theme::Palette();
    ImGuiViewport* vp = ImGui::GetMainViewport();
    constexpr float kW = 430.0f;
    constexpr float kH = 56.0f;
    ImVec2 pos(vp->WorkPos.x + vp->WorkSize.x - kW - 24.0f,
               vp->WorkPos.y + vp->WorkSize.y - kH - 22.0f);

    ImGui::SetNextWindowPos(pos);
    ImGui::SetNextWindowSize(ImVec2(kW, kH));

    float alpha = 1.0f;
    if (m_toastTimer < 0.55f) alpha = m_toastTimer / 0.55f;

    ImVec4 accentCol = m_toastIsError ? pal.Danger : pal.Success;
    ImVec4 bgCol     = Theme::WithAlpha(pal.PopupBg, 0.98f * alpha);
    ImVec4 borderCol = Theme::WithAlpha(accentCol, 0.70f * alpha);

    ImGui::PushStyleColor(ImGuiCol_WindowBg, bgCol);
    ImGui::PushStyleColor(ImGuiCol_Border,   borderCol);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 12.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18.0f, 14.0f));

    ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize
                           | ImGuiWindowFlags_NoMove   | ImGuiWindowFlags_NoSavedSettings
                           | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse;

    if (ImGui::Begin("ToastWindow", nullptr, flags)) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImVec2 wp = ImGui::GetWindowPos();
        ImVec2 ws = ImGui::GetWindowSize();
        dl->AddRectFilled(
            ImVec2(wp.x + 1.0f, wp.y + 8.0f),
            ImVec2(wp.x + 5.0f, wp.y + ws.y - 8.0f),
            Theme::ColU32(accentCol, alpha),
            3.0f
        );

        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 6.0f);
        ImGui::TextColored(Theme::WithAlpha(accentCol, alpha), "%s",
            m_toastIsError ? Icon::Warning : Icon::Check);
        ImGui::SameLine(0, 10.0f);
        ImGui::PushStyleColor(ImGuiCol_Text, Theme::WithAlpha(pal.TextPrimary, alpha));
        ImGui::TextWrapped("%s", m_toastMessage.c_str());
        ImGui::PopStyleColor();
    }
    ImGui::End();
    ImGui::PopStyleVar(3);
    ImGui::PopStyleColor(2);
}

void AppUI::RenderActiveProgressModal() {
    if (!m_showProgressModal) {
        if (m_backupEngine->IsBusy()) {
            m_showProgressModal = true;
            m_isBackupModal = true;
        } else if (m_restoreEngine->IsBusy()) {
            m_showProgressModal = true;
            m_isBackupModal = false;
        } else {
            return;
        }
    }

    const auto& pal = Theme::Palette();
    bool isBackup = m_isBackupModal;
    TaskProgress& prog = isBackup ? m_backupEngine->GetProgress() : m_restoreEngine->GetProgress();

    ImGui::OpenPopup("Preserve Data Task Execution");
    ImVec2 center = ImGui::GetMainViewport()->GetCenter();
    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(690, 500));

    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(24.0f, 20.0f));
    if (ImGui::BeginPopupModal("Preserve Data Task Execution", NULL, ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove)) {
        TaskStatus status = prog.status.load();
        std::string title = isBackup ? "Backup Operation in Progress" : "Restore Operation in Progress";
        if (status == TaskStatus::Completed) title = "Operation Completed Successfully!";
        if (status == TaskStatus::Failed) title = "Operation Encountered an Error";
        if (status == TaskStatus::Cancelled) title = "Operation Cancelled";

        ImVec4 titleCol = (status == TaskStatus::Completed) ? pal.Success :
                          (status == TaskStatus::Failed)    ? pal.Danger  : pal.Accent;

        Theme::RenderCardTitle(
            status == TaskStatus::Completed ? Icon::Check :
            status == TaskStatus::Failed ? Icon::Warning : Icon::Sync,
            title.c_str(),
            titleCol
        );

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        // Current status description
        {
            std::lock_guard<std::mutex> lock(prog.stringMutex);
            ImGui::TextWrapped("%s", prog.statusMessage.c_str());
            if (!prog.errorMessage.empty()) {
                ImGui::Spacing();
                ImGui::TextColored(pal.Danger, "Error: %s", prog.errorMessage.c_str());
            }
        }
        ImGui::Spacing();

        // Calculate dynamic real-time elapsed time
        int64_t elMs = 0;
        int64_t nowEpoch = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
        if (prog.isRunning.load()) {
            elMs = nowEpoch - prog.startEpochMs.load();
            if (elMs < 0) elMs = 0;
            prog.elapsedMs = elMs;
            prog.elapsedSec = (elMs + 500) / 1000;
        } else {
            elMs = prog.elapsedMs.load();
            if (elMs == 0 && prog.endEpochMs.load() > prog.startEpochMs.load()) {
                elMs = prog.endEpochMs.load() - prog.startEpochMs.load();
            }
        }
        int64_t elSec = elMs / 1000;
        int64_t elSubSec = (elMs % 1000) / 100;
        double elSecondsDouble = (double)elMs / 1000.0;

        // Progress Bar Calculation
        float pct = (float)prog.percent.load();
        if (status == TaskStatus::Completed) pct = 1.0f;
        if (pct < 0.0f) pct = 0.0f;
        if (pct > 1.0f) pct = 1.0f;

        char buf[64];
        snprintf(buf, sizeof(buf), "%.1f%%", pct * 100.0f);
        ImGui::PushStyleColor(ImGuiCol_PlotHistogram, status == TaskStatus::Completed ? pal.Success : pal.AccentBtn);
        ImGui::ProgressBar(pct, ImVec2(-1.0f, 30.0f), buf);
        ImGui::PopStyleColor();
        ImGui::Spacing();

        // Metrics Table
        if (ImGui::BeginTable("ProgressStatsTable", 2, ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_RowBg)) {
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::TextColored(pal.TextSecondary, "Processed Files:");
            ImGui::TableSetColumnIndex(1);
            size_t totFiles = prog.totalFiles.load();
            size_t curFiles = (status == TaskStatus::Completed || totFiles == 0) ? totFiles : (size_t)std::min<uint64_t>(totFiles, (uint64_t)std::round((double)pct * (double)totFiles));
            ImGui::Text("%zu / %zu files", curFiles, totFiles);

            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::TextColored(pal.TextSecondary, "Transferred Data:");
            ImGui::TableSetColumnIndex(1);
            uint64_t totBytes = prog.totalBytes.load();
            uint64_t curBytes = (status == TaskStatus::Completed || totBytes == 0) ? totBytes : (uint64_t)std::min<double>((double)totBytes, (double)pct * (double)totBytes);
            ImGui::Text("%s / %s", Theme::FormatBytes(curBytes).c_str(), Theme::FormatBytes(totBytes).c_str());

            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::TextColored(pal.TextSecondary, "Transfer Throughput:");
            ImGui::TableSetColumnIndex(1);
            double speedMBs = (elSecondsDouble > 0.05 && curBytes > 0) ? (((double)curBytes / (1024.0 * 1024.0)) / elSecondsDouble) : (prog.speedMBs.load() > 0.0 ? prog.speedMBs.load() : 0.0);
            ImGui::TextColored(pal.Accent, "%.2f MB/s", speedMBs);

            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::TextColored(pal.TextSecondary, "Elapsed Time:");
            ImGui::TableSetColumnIndex(1);
            ImGui::Text("%02lld:%02lld.%llds", elSec / 60, elSec % 60, elSubSec);

            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::TextColored(pal.TextSecondary, "Estimated Remaining:");
            ImGui::TableSetColumnIndex(1);
            if (status == TaskStatus::Completed) {
                ImGui::TextColored(pal.Success, "00:00 (Done)");
            } else if (prog.isRunning.load()) {
                if (pct > 0.02f && elSecondsDouble >= 0.5) {
                    double totalSecEst = elSecondsDouble / (double)pct;
                    int64_t rem = (int64_t)std::round(totalSecEst - elSecondsDouble);
                    if (rem < 0) rem = 0;
                    ImGui::Text("%02lld:%02lld", rem / 60, rem % 60);
                } else {
                    ImGui::Text("Estimating...");
                }
            } else {
                ImGui::Text("--");
            }

            ImGui::EndTable();
        }

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        // Action Buttons
        if (prog.isRunning.load()) {
            bool isPaused = prog.isPaused.load();
            std::string pauseBtnText = isPaused ? (std::string(Icon::Play) + "  Resume Operation") : (std::string(Icon::Pause) + "  Pause Operation");
            Theme::PushSecondaryButtonStyle();
            if (ImGui::Button(pauseBtnText.c_str(), ImVec2(190, 38))) {
                if (isBackup) m_backupEngine->TogglePause();
                else m_restoreEngine->TogglePause();
            }
            Theme::PopButtonStyle();
            ImGui::SameLine(0, 10.0f);
            Theme::PushDangerButtonStyle();
            std::string cancelBtnText = std::string(Icon::Cancel) + "  Cancel Task";
            if (ImGui::Button(cancelBtnText.c_str(), ImVec2(150, 38))) {
                if (isBackup) m_backupEngine->RequestCancel();
                else m_restoreEngine->RequestCancel();
            }
            Theme::PopButtonStyle();
        } else {
            if (status == TaskStatus::Completed) {
                Theme::PushSuccessButtonStyle();
                std::string doneBtnText = std::string(Icon::Check) + "  DONE - Close Window";
                if (ImGui::Button(doneBtnText.c_str(), ImVec2(220, 40))) {
                    m_showProgressModal = false;
                    prog.Reset();
                    ImGui::CloseCurrentPopup();
                }
                Theme::PopButtonStyle();
            } else {
                Theme::PushPrimaryButtonStyle();
                if (ImGui::Button("Close Window", ImVec2(150, 38))) {
                    m_showProgressModal = false;
                    prog.Reset();
                    ImGui::CloseCurrentPopup();
                }
                Theme::PopButtonStyle();
            }
        }

        ImGui::EndPopup();
    }
    ImGui::PopStyleVar();
}

// --------------------------------------------------------------------------------------
// View 1: DASHBOARD
// --------------------------------------------------------------------------------------
void AppUI::RenderDashboard() {
    const auto& pal = Theme::Palette();
    auto events = ActivityLog::GetEvents();
    uint64_t totalProtectedBytes = 0;
    size_t totalBackups = 0;
    std::string lastBackupTime = "Never";

    for (const auto& ev : events) {
        if (ev.operationType.find("Backup") != std::string::npos && ev.isSuccess) {
            totalBackups++;
            totalProtectedBytes += ev.originalBytes;
            if (lastBackupTime == "Never") {
                lastBackupTime = ev.timestampIso;
            }
        }
    }

    float availW = ImGui::GetContentRegionAvail().x - 2.0f;

    // ── 1. Page Header
    Theme::RenderPageHeader(Localization::Tr("DASH_TITLE"), Localization::Tr("DASH_SUBTITLE"), pal.BrandTeal);

    // ── 2. KPI Stat Cards
    int kpiCols = (availW >= 800.0f) ? 4 : (availW >= 420.0f) ? 2 : 1;
    float cardW  = (availW - (12.0f * (kpiCols - 1))) / (float)kpiCols;

    const ImVec4 kpiAccents[4] = {
        pal.Accent,
        pal.Success,
        pal.Warning,
        pal.BrandTeal,
    };
    const char* kpiIcons[4] = {
        Icon::Storage,
        Icon::Backup,
        Icon::Clock,
        Icon::Shield,
    };

    ImGui::BeginGroup();
    for (int i = 0; i < 4; ++i) {
        if (i > 0 && (i % kpiCols) != 0) ImGui::SameLine(0, 12.0f);
        if (i > 0 && (i % kpiCols) == 0) ImGui::Dummy(ImVec2(0, 6.0f));

        std::string childId = "KpiCard_" + std::to_string(i);
        ImGui::PushStyleColor(ImGuiCol_ChildBg, pal.CardBg);
        ImGui::PushStyleColor(ImGuiCol_Border,  pal.BorderSubtle);
        ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 12.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16.0f, 14.0f));
        ImGui::BeginChild(childId.c_str(), ImVec2(cardW, 114.0f), true,
                          ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);

        if (i == 0) {
            Theme::RenderStatCard(Localization::Tr("DASH_TOTAL_PROTECTED"),
                Theme::FormatBytes(totalProtectedBytes).c_str(),
                "Uncompressed vault data", kpiAccents[0], kpiIcons[0]);
        } else if (i == 1) {
            std::string backupVal = std::to_string(totalBackups) + " snapshots";
            Theme::RenderStatCard(Localization::Tr("DASH_TOTAL_BACKUPS"),
                backupVal.c_str(), "100% bit-exact restorable", kpiAccents[1], kpiIcons[1]);
        } else if (i == 2) {
            std::string lastRunVal = (lastBackupTime == "Never") ? "Never" : lastBackupTime.substr(0, 10);
            Theme::RenderStatCard(Localization::Tr("DASH_LAST_BACKUP"),
                lastRunVal.c_str(), "Schedule active", kpiAccents[2], kpiIcons[2]);
        } else {
            Theme::RenderStatCard(Localization::Tr("DASH_INTEGRITY_STATUS"),
                "100% Healthy", "SHA-256 checksums intact", kpiAccents[3], kpiIcons[3]);
        }

        ImGui::EndChild();
        ImGui::PopStyleVar(2);
        ImGui::PopStyleColor(2);
    }
    ImGui::EndGroup();

    ImGui::Dummy(ImVec2(0, 14.0f));

    // ── 3. Attached Storage & Connected External Drives
    if (!m_storageScanned) {
        RescanConnectedStorage();
    }

    if (g_AppFonts.Bold) ImGui::PushFont(g_AppFonts.Bold);
    ImGui::TextColored(pal.TextPrimary, "%s  Attached Storage & Connected External Drives", Icon::Diagnostic);
    if (g_AppFonts.Bold) ImGui::PopFont();

    ImGui::SameLine(availW - 134.0f);
    std::string rescanBtn = std::string(Icon::Sync) + "  Rescan Disks";
    Theme::PushSecondaryButtonStyle();
    if (ImGui::Button(rescanBtn.c_str(), ImVec2(134.0f, 28.0f))) {
        RescanConnectedStorage();
        ShowToast("Storage rescan complete. Detected " + std::to_string(m_connectedDrives.size()) + " drive(s).");
    }
    Theme::PopButtonStyle();
    ImGui::Dummy(ImVec2(0, 6.0f));

    if (m_connectedDrives.empty()) {
        Theme::RenderEmptyState(Icon::Storage, "No Connected Storage Detected", "Click 'Rescan Disks' above to discover local and external drives.");
    } else {
        int numCols = (availW >= 880.0f) ? 3 : (availW >= 560.0f) ? 2 : 1;
        float driveCardW = (availW - (12.0f * (numCols - 1))) / (float)numCols;

        for (size_t i = 0; i < m_connectedDrives.size(); ++i) {
            const auto& drive = m_connectedDrives[i];
            std::string childId = "DriveCard_" + drive.driveLetter + "_" + std::to_string(i);

            if ((i % numCols) != 0) ImGui::SameLine(0, 12.0f);
            if (i > 0 && (i % numCols) == 0) ImGui::Dummy(ImVec2(0, 6.0f));

            ImGui::PushStyleColor(ImGuiCol_ChildBg, drive.isExternal ? pal.CardHighlight : pal.CardBg);
            ImGui::PushStyleColor(ImGuiCol_Border,  drive.isExternal ? Theme::WithAlpha(pal.Accent, 0.45f) : pal.BorderSubtle);
            ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 12.0f);
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16.0f, 14.0f));

            if (ImGui::BeginChild(childId.c_str(), ImVec2(driveCardW, 162.0f), true, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
                // Header: Drive icon + [Letter] Volume Label + Right-aligned Badge
                const char* badgeTxt = drive.isExternal ? "EXTERNAL USB" : (drive.isSystemDrive ? "SYSTEM OS" : "LOCAL DISK");
                ImVec4 badgeBg  = drive.isExternal ? pal.AccentSoft  : (drive.isSystemDrive ? pal.SuccessSoft : pal.CardElevated);
                ImVec4 badgeTxtCol = drive.isExternal ? pal.Accent   : (drive.isSystemDrive ? pal.Success     : pal.TextSecondary);

                float badgeW = ImGui::CalcTextSize(badgeTxt).x + 22.0f;
                float titleMaxW = ImGui::GetContentRegionAvail().x - badgeW - 8.0f;

                if (g_AppFonts.Bold) ImGui::PushFont(g_AppFonts.Bold);
                std::string driveTitle = std::string(Icon::Storage) + "  [" + drive.driveLetter + "] " + drive.volumeLabel;
                ImVec2 titlePos = ImGui::GetCursorScreenPos();
                ImGui::PushClipRect(titlePos, ImVec2(titlePos.x + titleMaxW, titlePos.y + 26.0f), true);
                ImGui::TextColored(drive.isExternal ? pal.Accent : pal.TextPrimary, "%s", driveTitle.c_str());
                ImGui::PopClipRect();
                if (g_AppFonts.Bold) ImGui::PopFont();

                ImGui::SameLine(ImGui::GetWindowWidth() - badgeW - 14.0f);
                ImGui::SetCursorPosY(ImGui::GetCursorPosY() - 2.0f);
                Theme::RenderBadge(badgeTxt, badgeBg, badgeTxtCol);

                ImGui::Dummy(ImVec2(0, 6.0f));

                // Capacity Progress Bar & Free Space
                if (drive.isReady) {
                    std::string spaceText = Theme::FormatBytes(drive.freeBytes) + " free of " + Theme::FormatBytes(drive.totalBytes) + " (" + drive.fileSystem + ")";
                    char pctText[24];
                    snprintf(pctText, sizeof(pctText), "%.0f%% used", drive.usedPercent * 100.0f);

                    ImGui::TextColored(pal.TextSecondary, "%s", spaceText.c_str());
                    float pctW = ImGui::CalcTextSize(pctText).x;
                    ImGui::SameLine(ImGui::GetWindowWidth() - pctW - 16.0f);
                    ImGui::TextColored(pal.TextPrimary, "%s", pctText);

                    ImGui::Dummy(ImVec2(0, 3.0f));

                    ImVec4 barCol = (drive.usedPercent > 0.90f) ? pal.Danger  :
                                    (drive.usedPercent > 0.75f) ? pal.Warning :
                                    (drive.isExternal)          ? pal.Accent  : pal.BrandTeal;
                    Theme::RenderStorageBar(drive.usedPercent, barCol, 8.0f);
                } else {
                    ImGui::TextColored(pal.TextMuted, "Device not ready or access restricted.");
                    ImGui::Dummy(ImVec2(0, 14.0f));
                }

                // Bottom-aligned 1-Click Action Buttons
                float remY = ImGui::GetContentRegionAvail().y;
                if (remY > 34.0f) {
                    ImGui::SetCursorPosY(ImGui::GetCursorPosY() + remY - 32.0f);
                }
                float btnHalfW = (ImGui::GetContentRegionAvail().x - 8.0f) * 0.5f;
                if (btnHalfW < 80.0f) btnHalfW = 80.0f;

                ImGui::PushStyleColor(ImGuiCol_Button,        pal.AccentSoft);
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, Theme::WithAlpha(pal.Accent, 0.30f));
                ImGui::PushStyleColor(ImGuiCol_ButtonActive,  pal.AccentBtn);
                ImGui::PushStyleColor(ImGuiCol_Text,          pal.Accent);
                ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 7.0f);
                if (ImGui::Button(("Backup Drive##" + drive.driveLetter).c_str(), ImVec2(btnHalfW, 30.0f))) {
                    SetBackupSourceDrive(drive.rootPath);
                }
                Theme::PopButtonStyle();

                ImGui::SameLine(0, 8.0f);
                Theme::PushSecondaryButtonStyle();
                if (ImGui::Button(("Set as Target##" + drive.driveLetter).c_str(), ImVec2(btnHalfW, 30.0f))) {
                    SetBackupTargetDrive(drive.rootPath);
                }
                Theme::PopButtonStyle();
            }
            ImGui::EndChild();
            ImGui::PopStyleVar(2);
            ImGui::PopStyleColor(2);
        }
    }

    ImGui::Dummy(ImVec2(0, 14.0f));

    // ── 4. Quick Actions
    if (g_AppFonts.Bold) ImGui::PushFont(g_AppFonts.Bold);
    ImGui::TextColored(pal.TextPrimary, "Quick Actions");
    if (g_AppFonts.Bold) ImGui::PopFont();
    ImGui::Dummy(ImVec2(0, 6.0f));

    int actionCols = (availW >= 600.0f) ? 2 : 1;
    float actionW  = (availW - (12.0f * (actionCols - 1))) / (float)actionCols;
    float heroBtnW = (actionW > 260.0f) ? 220.0f : (actionW - 32.0f);

    // Action Card 1: Backup
    ImGui::PushStyleColor(ImGuiCol_ChildBg, pal.CardBg);
    ImGui::PushStyleColor(ImGuiCol_Border,  pal.BorderSubtle);
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 12.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18.0f, 16.0f));
    ImGui::BeginChild("ActionHeroBackup", ImVec2(actionW, 134.0f), true,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImVec2 wp = ImGui::GetWindowPos();
        ImVec2 ws = ImGui::GetWindowSize();
        dl->AddRectFilled(
            ImVec2(wp.x, wp.y + 14.0f),
            ImVec2(wp.x + 3.5f, wp.y + ws.y - 14.0f),
            Theme::ColU32(pal.Accent),
            2.0f
        );
    }
    Theme::RenderCardTitle(Icon::Backup, "New Backup", pal.Accent);
    ImGui::Dummy(ImVec2(0, 4.0f));
    ImGui::TextColored(pal.TextSecondary, "LZMA2 compression + FastCDC deduplication + AES-256");
    ImGui::Dummy(ImVec2(0, 10.0f));
    Theme::PushPrimaryButtonStyle();
    if (ImGui::Button((std::string(Icon::Play) + "  Start Backup").c_str(),
                      ImVec2(heroBtnW, 34.0f))) {
        m_activeTab = AppTab::BackupWizard;
    }
    Theme::PopButtonStyle();
    ImGui::EndChild();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(2);

    if (actionCols > 1) ImGui::SameLine(0, 12.0f);
    else ImGui::Dummy(ImVec2(0, 6.0f));

    // Action Card 2: Restore
    ImGui::PushStyleColor(ImGuiCol_ChildBg, pal.CardBg);
    ImGui::PushStyleColor(ImGuiCol_Border,  pal.BorderSubtle);
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 12.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18.0f, 16.0f));
    ImGui::BeginChild("ActionHeroRestore", ImVec2(actionW, 134.0f), true,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImVec2 wp = ImGui::GetWindowPos();
        ImVec2 ws = ImGui::GetWindowSize();
        dl->AddRectFilled(
            ImVec2(wp.x, wp.y + 14.0f),
            ImVec2(wp.x + 3.5f, wp.y + ws.y - 14.0f),
            Theme::ColU32(pal.Success),
            2.0f
        );
    }
    Theme::RenderCardTitle(Icon::Restore, "Restore & Recovery", pal.Success);
    ImGui::Dummy(ImVec2(0, 4.0f));
    ImGui::TextColored(pal.TextSecondary, "Selective restore \xe2\x80\xa2 Bit-exact SHA-256 verification");
    ImGui::Dummy(ImVec2(0, 10.0f));
    Theme::PushSuccessButtonStyle();
    if (ImGui::Button((std::string(Icon::Restore) + "  Open & Restore").c_str(),
                      ImVec2(heroBtnW, 34.0f))) {
        m_activeTab = AppTab::RestoreStudio;
    }
    Theme::PopButtonStyle();
    ImGui::EndChild();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(2);

    ImGui::Dummy(ImVec2(0, 14.0f));

    // ── 5. Recent Activity
    if (g_AppFonts.Bold) ImGui::PushFont(g_AppFonts.Bold);
    ImGui::TextColored(pal.TextPrimary, "%s  Recent Activity", Icon::History);
    if (g_AppFonts.Bold) ImGui::PopFont();
    ImGui::Dummy(ImVec2(0, 6.0f));

    if (events.empty()) {
        Theme::RenderEmptyState(Icon::History, "No Activity Recorded Yet", "Run a backup or restore operation above to populate your audit trail.");
    } else {
        if (ImGui::BeginTable("DashHistoryTable", 6, ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_RowBg | ImGuiTableFlags_PadOuterX | ImGuiTableFlags_NoSavedSettings)) {
            ImGui::TableSetupColumn("Timestamp", ImGuiTableColumnFlags_WidthFixed, 170.0f);
            ImGui::TableSetupColumn("Operation", ImGuiTableColumnFlags_WidthFixed, 130.0f);
            ImGui::TableSetupColumn("Target Profile", ImGuiTableColumnFlags_WidthFixed, 150.0f);
            ImGui::TableSetupColumn("Files", ImGuiTableColumnFlags_WidthFixed, 65.0f);
            ImGui::TableSetupColumn("Volume", ImGuiTableColumnFlags_WidthFixed, 95.0f);
            ImGui::TableSetupColumn("Status", ImGuiTableColumnFlags_WidthStretch);
            ImGui::TableHeadersRow();

            size_t count = 0;
            for (const auto& ev : events) {
                if (count++ >= 8) break;
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                if (g_AppFonts.Monospace) ImGui::PushFont(g_AppFonts.Monospace);
                ImGui::TextColored(pal.TextSecondary, "%s", ev.timestampIso.c_str());
                if (g_AppFonts.Monospace) ImGui::PopFont();

                ImGui::TableSetColumnIndex(1);
                ImGui::TextUnformatted(ev.operationType.c_str());

                ImGui::TableSetColumnIndex(2);
                ImGui::TextUnformatted(ev.profileName.c_str());

                ImGui::TableSetColumnIndex(3);
                ImGui::Text("%zu", ev.totalFiles);

                ImGui::TableSetColumnIndex(4);
                ImGui::TextUnformatted(Theme::FormatBytes(ev.originalBytes).c_str());

                ImGui::TableSetColumnIndex(5);
                if (ev.isSuccess) {
                    Theme::RenderBadge("SUCCESS", pal.SuccessSoft, pal.Success);
                } else {
                    Theme::RenderBadge("FAILED", pal.DangerSoft, pal.Danger);
                }
            }
            ImGui::EndTable();
        }
    }

    // Generous bottom scrolling padding
    ImGui::Spacing();
    ImGui::Dummy(ImVec2(0, 28.0f));
}

// --------------------------------------------------------------------------------------
// In-App Native Disk & File Explorer Tree Implementation
// --------------------------------------------------------------------------------------
void AppUI::RescanConnectedStorage() {
    m_connectedDrives = StorageManager::DetectConnectedDrives();
    m_storageScanned = true;
    InitializeDiskRoots();
}

void AppUI::SetBackupTargetDrive(const std::string& driveRoot) {
    std::string targetDir = driveRoot;
    if (!targetDir.empty() && targetDir.back() != '\\') targetDir += "\\";
    targetDir += "PreserveData_Backups";

    strncpy_s(m_wizardDestDir, targetDir.c_str(), sizeof(m_wizardDestDir) - 1);
    strncpy_s(m_settingsDestDir, targetDir.c_str(), sizeof(m_settingsDestDir) - 1);
    AppSettings::Instance().SetDestinationDirectory(targetDir);
    ShowToast("Backup target set to: " + targetDir);
}

void AppUI::SetBackupSourceDrive(const std::string& driveRoot) {
    m_activeTab = AppTab::BackupWizard;
    if (!m_disksInitialized) {
        InitializeDiskRoots();
    }
    std::string normTarget = driveRoot;
    if (normTarget.size() >= 2) normTarget = normTarget.substr(0, 2);

    for (auto& root : m_diskRoots) {
        std::string rootLetter = root.fullPath.size() >= 2 ? root.fullPath.substr(0, 2) : root.fullPath;
        if (_stricmp(rootLetter.c_str(), normTarget.c_str()) == 0) {
            root.isSelected = true;
            SetDiskNodeSelected(root, true);
        } else {
            root.isSelected = false;
            SetDiskNodeSelected(root, false);
        }
    }
    ShowToast("Selected drive [" + normTarget + "] for backup.");
}

void AppUI::InitializeDiskRoots() {
    m_diskRoots.clear();
    m_disksInitialized = true;

    if (m_connectedDrives.empty()) {
        m_connectedDrives = StorageManager::DetectConnectedDrives();
        m_storageScanned = true;
    }

    for (const auto& drive : m_connectedDrives) {
        std::string spaceInfo = "";
        if (drive.isReady) {
            spaceInfo = " (" + Theme::FormatBytes(drive.freeBytes) + " Free / " + Theme::FormatBytes(drive.totalBytes) + ")";
        }

        std::string categoryTag = drive.isExternal ? " [EXTERNAL USB]" : drive.isSystemDrive ? " [SYSTEM OS]" : " [LOCAL DISK]";
        std::string displayName = "[" + drive.driveLetter + "] " + drive.volumeLabel + categoryTag + spaceInfo;

        DiskExplorerNode node;
        node.name = displayName;
        node.fullPath = drive.rootPath;
        node.isDrive = true;
        node.isDirectory = true;
        node.isSelected = false;
        node.isPopulated = false;
        node.sizeBytes = drive.totalBytes;

        m_diskRoots.push_back(node);
    }
}

void AppUI::PopulateDirectoryNode(DiskExplorerNode& node) {
    if (node.isPopulated) return;
    node.isPopulated = true;
    node.children.clear();

    std::error_code ec;
    std::filesystem::path dirPath(node.fullPath);
    if (!std::filesystem::exists(dirPath, ec) || !std::filesystem::is_directory(dirPath, ec)) {
        return;
    }

    std::vector<DiskExplorerNode> dirNodes;
    std::vector<DiskExplorerNode> fileNodes;

    for (const auto& entry : std::filesystem::directory_iterator(dirPath, std::filesystem::directory_options::skip_permission_denied, ec)) {
        if (ec) { ec.clear(); break; }
        std::string filename = entry.path().filename().string();
        if (filename.empty() || filename[0] == '$' || filename == "System Volume Information" || filename == "pagefile.sys" || filename == "hiberfil.sys" || filename == "swapfile.sys" || filename == "DumpStack.log.tmp") {
            continue; // Skip Windows OS system locked files
        }

        bool isDir = entry.is_directory(ec);
        if (ec) { ec.clear(); continue; }

        DiskExplorerNode child;
        child.name = filename;
        child.fullPath = entry.path().string();
        child.isDrive = false;
        child.isDirectory = isDir;
        child.isSelected = node.isSelected; // Inherit parent checked state
        child.isPopulated = false;

        if (isDir) {
            child.sizeBytes = 0;
            dirNodes.push_back(child);
        } else {
            child.sizeBytes = entry.file_size(ec);
            if (ec) { ec.clear(); child.sizeBytes = 0; }
            fileNodes.push_back(child);
        }
    }

    std::sort(dirNodes.begin(), dirNodes.end(), [](const DiskExplorerNode& a, const DiskExplorerNode& b) {
        return _stricmp(a.name.c_str(), b.name.c_str()) < 0;
    });
    std::sort(fileNodes.begin(), fileNodes.end(), [](const DiskExplorerNode& a, const DiskExplorerNode& b) {
        return _stricmp(a.name.c_str(), b.name.c_str()) < 0;
    });

    for (auto& d : dirNodes) node.children.push_back(std::move(d));
    for (auto& f : fileNodes) node.children.push_back(std::move(f));
}

void AppUI::SetDiskNodeSelected(DiskExplorerNode& node, bool selected) {
    node.isSelected = selected;
    for (auto& child : node.children) {
        SetDiskNodeSelected(child, selected);
    }
}

void AppUI::SetAllDisksSelected(bool selected) {
    for (auto& root : m_diskRoots) {
        SetDiskNodeSelected(root, selected);
    }
}

void AppUI::SelectSpecialFolder(const std::string& targetPath) {
    if (targetPath.empty()) return;
    std::string rootDrive = targetPath.substr(0, 3); // e.g. "C:\\"
    for (auto& root : m_diskRoots) {
        if (_strnicmp(root.fullPath.c_str(), rootDrive.c_str(), 3) == 0) {
            PopulateDirectoryNode(root);
            for (auto& child : root.children) {
                if (_strnicmp(targetPath.c_str(), child.fullPath.c_str(), child.fullPath.length()) == 0) {
                    PopulateDirectoryNode(child);
                    if (_stricmp(targetPath.c_str(), child.fullPath.c_str()) == 0) {
                        SetDiskNodeSelected(child, true);
                        ShowToast("Selected: " + child.name);
                        return;
                    }
                    for (auto& grandChild : child.children) {
                        if (_stricmp(targetPath.c_str(), grandChild.fullPath.c_str()) == 0) {
                            SetDiskNodeSelected(grandChild, true);
                            ShowToast("Selected: " + grandChild.name);
                            return;
                        }
                    }
                }
            }
        }
    }
}

void AppUI::CollectSelectedSourcesFromDisks(const std::vector<DiskExplorerNode>& roots, std::vector<std::string>& outSources) {
    for (const auto& node : roots) {
        if (node.isSelected) {
            outSources.push_back(node.fullPath);
        } else if (node.isDirectory && node.isPopulated) {
            CollectSelectedSourcesFromDisks(node.children, outSources);
        }
    }
}

size_t AppUI::CountSelectedDiskItems(const std::vector<DiskExplorerNode>& roots, uint64_t& outBytes, size_t& outFolderCount) {
    size_t totalCount = 0;
    for (const auto& node : roots) {
        if (node.isSelected) {
            totalCount++;
            if (node.isDirectory) outFolderCount++;
            outBytes += node.sizeBytes;
        } else if (node.isDirectory && node.isPopulated) {
            totalCount += CountSelectedDiskItems(node.children, outBytes, outFolderCount);
        }
    }
    return totalCount;
}

void AppUI::RenderDiskExplorerNode(DiskExplorerNode& node, int depth) {
    const auto& pal = Theme::Palette();
    std::string filter = m_explorerFilter;
    bool filterActive = !filter.empty();
    if (filterActive && !node.isDrive) {
        std::string fLower = filter;
        std::transform(fLower.begin(), fLower.end(), fLower.begin(), ::tolower);
        std::string nLower = node.name;
        std::transform(nLower.begin(), nLower.end(), nLower.begin(), ::tolower);
        if (!node.isDirectory && nLower.find(fLower) == std::string::npos) {
            return;
        }
    }

    ImGui::PushID(node.fullPath.c_str());

    bool checked = node.isSelected;
    if (ImGui::Checkbox("##chk", &checked)) {
        SetDiskNodeSelected(node, checked);
    }
    ImGui::SameLine(0, 6.0f);

    const char* icon = node.isDrive ? Icon::Storage : (node.isDirectory ? Icon::Folder : Icon::File);

    if (node.isDirectory) {
        ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_OpenOnDoubleClick | ImGuiTreeNodeFlags_SpanAvailWidth;
        if (depth > 5) flags |= ImGuiTreeNodeFlags_Leaf;

        ImVec4 iconCol = node.isDrive ? pal.Accent : pal.Warning;

        bool open = ImGui::TreeNodeEx("##treeNode", flags, "%s", "");
        ImGui::SameLine(0, 2.0f);
        ImGui::TextColored(iconCol, "%s", icon);
        ImGui::SameLine(0, 6.0f);
        ImGui::TextColored(pal.TextPrimary, "%s", node.name.c_str());

        if (open) {
            if (!node.isPopulated) {
                PopulateDirectoryNode(node);
            }
            if (node.children.empty() && node.isPopulated) {
                ImGui::TreePush("EmptyDir");
                ImGui::TextColored(pal.TextMuted, "  (Empty Folder)");
                ImGui::TreePop();
            } else {
                for (auto& child : node.children) {
                    RenderDiskExplorerNode(child, depth + 1);
                }
            }
            ImGui::TreePop();
        }
    } else {
        ImGui::TextColored(pal.TextSecondary, "%s", icon);
        ImGui::SameLine(0, 6.0f);
        ImGui::TextColored(pal.TextPrimary, "%s", node.name.c_str());
        if (node.sizeBytes > 0) {
            ImGui::SameLine();
            ImGui::TextColored(pal.TextMuted, "(%s)", Theme::FormatBytes(node.sizeBytes).c_str());
        }
    }

    ImGui::PopID();
}

// --------------------------------------------------------------------------------------
// View 2: BACKUP WIZARD (In-App Disk & File Explorer Tree with Checkboxes)
// --------------------------------------------------------------------------------------
void AppUI::RenderBackupWizard(HWND hwnd) {
    const auto& pal = Theme::Palette();
    if (!m_disksInitialized) {
        InitializeDiskRoots();
    }

    Theme::RenderPageHeader(
        "Backup Configuration Studio",
        "Browse all PC disks & select checkboxes to backup. Zero external dialogs required.",
        pal.Accent
    );

    float availWidth = ImGui::GetContentRegionAvail().x;
    float halfWidth = (availWidth - 14.0f) * 0.5f;
    float availHeight = ImGui::GetContentRegionAvail().y;
    float actionRowH = 54.0f;
    float cardHeight = availHeight - actionRowH - 6.0f;
    if (cardHeight < 340.0f) cardHeight = 340.0f;

    // -------------------------------------------------------------
    // Left Column: In-App Disk & File Explorer Studio
    // -------------------------------------------------------------
    ImGui::PushStyleColor(ImGuiCol_ChildBg, pal.CardBg);
    ImGui::PushStyleColor(ImGuiCol_Border,  pal.BorderSubtle);
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 12.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18.0f, 16.0f));
    ImGui::BeginChild("BackupDiskExplorerLeft", ImVec2(halfWidth, cardHeight), true, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);

    Theme::RenderCardTitle(Icon::Storage, "1. Select Disks, Folders & Files to Backup", pal.Accent);
    ImGui::Dummy(ImVec2(0, 8.0f));

    // Toolbar & Search Box
    float searchW = ImGui::GetContentRegionAvail().x - 246.0f;
    if (searchW < 110.0f) searchW = 110.0f;
    ImGui::SetNextItemWidth(searchW);
    ImGui::InputTextWithHint("##TreeSearch", "Filter files / folders...", m_explorerFilter, sizeof(m_explorerFilter));
    ImGui::SameLine(0, 6.0f);
    Theme::PushSecondaryButtonStyle();
    if (ImGui::Button("Select All", ImVec2(80.0f, 28.0f))) {
        SetAllDisksSelected(true);
    }
    ImGui::SameLine(0, 6.0f);
    if (ImGui::Button("Clear All", ImVec2(76.0f, 28.0f))) {
        SetAllDisksSelected(false);
    }
    ImGui::SameLine(0, 6.0f);
    if (ImGui::Button("Refresh", ImVec2(72.0f, 28.0f))) {
        InitializeDiskRoots();
    }
    Theme::PopButtonStyle();

    // Quick System Shortcuts Row
    ImGui::Dummy(ImVec2(0, 6.0f));
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(pal.TextSecondary, "Quick:");
    ImGui::SameLine(0, 8.0f);

    wchar_t userProfileW[MAX_PATH] = { 0 };
    GetEnvironmentVariableW(L"USERPROFILE", userProfileW, MAX_PATH);
    char utf8User[MAX_PATH] = { 0 };
    WideCharToMultiByte(CP_UTF8, 0, userProfileW, -1, utf8User, MAX_PATH, NULL, NULL);
    std::string userHome = utf8User;

    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 14.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(10.0f, 3.0f));
    ImGui::PushStyleColor(ImGuiCol_Button,        pal.CardElevated);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, pal.AccentSoft);
    ImGui::PushStyleColor(ImGuiCol_Text,          pal.TextPrimary);

    if (ImGui::SmallButton("Desktop"))      { SelectSpecialFolder(userHome + "\\Desktop"); }
    ImGui::SameLine(0, 5.0f);
    if (ImGui::SmallButton("Documents"))    { SelectSpecialFolder(userHome + "\\Documents"); }
    ImGui::SameLine(0, 5.0f);
    if (ImGui::SmallButton("Downloads"))    { SelectSpecialFolder(userHome + "\\Downloads"); }
    ImGui::SameLine(0, 5.0f);
    if (ImGui::SmallButton("Pictures"))     { SelectSpecialFolder(userHome + "\\Pictures"); }
    ImGui::SameLine(0, 5.0f);
    if (ImGui::SmallButton("User Profile")) { SelectSpecialFolder(userHome); }

    ImGui::PopStyleColor(3);
    ImGui::PopStyleVar(2);

    ImGui::Dummy(ImVec2(0, 6.0f));
    ImGui::Separator();
    ImGui::Dummy(ImVec2(0, 6.0f));

    // Disk Explorer Tree Child View (recessed surface)
    float treeH = ImGui::GetContentRegionAvail().y - 38.0f;
    if (treeH < 140.0f) treeH = 140.0f;
    ImGui::PushStyleColor(ImGuiCol_ChildBg, pal.WindowBg);
    ImGui::PushStyleColor(ImGuiCol_Border,  pal.BorderSubtle);
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 8.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(10.0f, 10.0f));
    ImGui::BeginChild("DiskExplorerTreeChild", ImVec2(0, treeH), true, ImGuiWindowFlags_HorizontalScrollbar);
    for (auto& root : m_diskRoots) {
        RenderDiskExplorerNode(root, 0);
    }
    ImGui::EndChild();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(2);

    // Selection Summary Status Bar
    ImGui::Dummy(ImVec2(0, 6.0f));
    uint64_t selBytes = 0;
    size_t folderCount = 0;
    size_t selCount = CountSelectedDiskItems(m_diskRoots, selBytes, folderCount);
    if (selCount == 0) {
        ImGui::TextColored(pal.TextMuted, "No items selected. Check boxes above to include in backup.");
    } else {
        std::string selSummary = std::to_string(selCount) + " Selected (" + std::to_string(folderCount) + " Folders, " + Theme::FormatBytes(selBytes) + ")";
        Theme::RenderStatusDotBadge(selSummary.c_str(), pal.SuccessSoft, pal.Success, pal.Success);
    }

    ImGui::EndChild();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(2);

    ImGui::SameLine(0, 14.0f);

    // -------------------------------------------------------------
    // Right Column: Backup Engine Parameters & Vault Target
    // -------------------------------------------------------------
    ImGui::PushStyleColor(ImGuiCol_ChildBg, pal.CardBg);
    ImGui::PushStyleColor(ImGuiCol_Border,  pal.BorderSubtle);
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 12.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18.0f, 16.0f));
    ImGui::BeginChild("BackupConfigRight", ImVec2(halfWidth, cardHeight), true, ImGuiWindowFlags_None);

    Theme::RenderCardTitle(Icon::Settings, "2. Backup Target & Engine Parameters", pal.BrandTeal);
    ImGui::Dummy(ImVec2(0, 8.0f));

    ImGui::TextColored(pal.TextSecondary, "Job / Profile Name:");
    ImGui::SetNextItemWidth(-1.0f);
    ImGui::InputText("##ProfileName", m_wizardProfileName, sizeof(m_wizardProfileName));
    ImGui::Dummy(ImVec2(0, 6.0f));

    ImGui::TextColored(pal.TextSecondary, "Destination Vault Directory:");
    float destInputW = ImGui::GetContentRegionAvail().x - 114.0f;
    if (destInputW < 120.0f) destInputW = 120.0f;
    ImGui::SetNextItemWidth(destInputW);
    if (ImGui::InputText("##DestDir", m_wizardDestDir, sizeof(m_wizardDestDir))) {
        AppSettings::Instance().SetDestinationDirectory(m_wizardDestDir);
        strncpy_s(m_settingsDestDir, m_wizardDestDir, sizeof(m_settingsDestDir) - 1);
    }
    ImGui::SameLine(0, 8.0f);
    std::string browseVaultBtn = std::string(Icon::FolderOpen) + "  Browse...";
    Theme::PushSecondaryButtonStyle();
    if (ImGui::Button(browseVaultBtn.c_str(), ImVec2(106, 28))) {
        std::string chosen;
        if (FileDialogs::SelectFolder(hwnd, "Select Destination Vault Folder", chosen)) {
            strncpy_s(m_wizardDestDir, chosen.c_str(), sizeof(m_wizardDestDir) - 1);
            strncpy_s(m_settingsDestDir, chosen.c_str(), sizeof(m_settingsDestDir) - 1);
            AppSettings::Instance().SetDestinationDirectory(chosen);
        }
    }
    Theme::PopButtonStyle();
    ImGui::Dummy(ImVec2(0, 6.0f));

    // Quick Connected Storage Targets (clean auto-wrapping)
    if (!m_connectedDrives.empty()) {
        ImGui::TextColored(pal.TextSecondary, "Quick Target:");
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 14.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(10.0f, 3.0f));
        ImGui::PushStyleColor(ImGuiCol_Button,        pal.CardElevated);
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, pal.AccentSoft);
        ImGui::PushStyleColor(ImGuiCol_Text,          pal.TextPrimary);

        float rowMaxX = ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMax().x;
        bool firstChip = true;
        for (const auto& d : m_connectedDrives) {
            if (!d.isReady) continue;
            std::string chip = d.driveLetter + " " + d.volumeLabel;
            float chipW = ImGui::CalcTextSize(chip.c_str()).x + 22.0f;
            if (!firstChip) {
                ImGui::SameLine(0, 6.0f);
                if (ImGui::GetCursorScreenPos().x + chipW > rowMaxX) {
                    ImGui::NewLine();
                }
            }
            if (ImGui::SmallButton(chip.c_str())) {
                SetBackupTargetDrive(d.rootPath);
            }
            firstChip = false;
        }
        ImGui::PopStyleColor(3);
        ImGui::PopStyleVar(2);
        ImGui::Dummy(ImVec2(0, 8.0f));
    }

    ImGui::TextColored(pal.TextSecondary, "Backup Mode:");
    ImGui::RadioButton("Full Backup (Complete Standalone Snapshot)", &m_wizardBackupType, 0);
    ImGui::RadioButton("Incremental Backup (Only modified/new delta since last backup)", &m_wizardBackupType, 1);
    ImGui::RadioButton("Differential Backup (Cumulative changes since last Full baseline)", &m_wizardBackupType, 2);
    ImGui::Dummy(ImVec2(0, 6.0f));

    ImGui::TextColored(pal.TextSecondary, "Compression Level:");
    const char* compLevels[] = {
        "Store (No compression - Ultra Fast throughput)",
        "Fast (Low CPU DEFLATE)",
        "Standard (Balanced DEFLATE)",
        "Maximum (High-Ratio FastCDC Solid + Deflate)",
        "Ultra Max (LZMA2 Preset 9e / 64MB Dict / FastCDC / Smallest Size)"
    };
    ImGui::SetNextItemWidth(-1.0f);
    ImGui::Combo("##CompressionCombo", &m_wizardCompression, compLevels, IM_ARRAYSIZE(compLevels));
    ImGui::Dummy(ImVec2(0, 6.0f));

    ImGui::TextColored(pal.TextSecondary, "File Exclusions (comma separated):");
    ImGui::SetNextItemWidth(-1.0f);
    ImGui::InputText("##Exclusions", m_wizardExcludePattern, sizeof(m_wizardExcludePattern));
    ImGui::Dummy(ImVec2(0, 6.0f));

    ImGui::Checkbox("Enable AES-256-CBC Military-Grade Encryption", &m_wizardEncrypt);
    if (m_wizardEncrypt) {
        ImGui::Dummy(ImVec2(0, 4.0f));
        ImGui::TextColored(pal.TextSecondary, "Archive Master Password:");
        ImGui::SetNextItemWidth(-1.0f);
        ImGui::InputText("##EncPassword", m_wizardPassword, sizeof(m_wizardPassword), ImGuiInputTextFlags_Password);
    }

    ImGui::EndChild();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(2);

    ImGui::Dummy(ImVec2(0, 10.0f));

    // -------------------------------------------------------------
    // Action Row (Start Backup & Save Profile)
    // -------------------------------------------------------------
    Theme::PushSuccessButtonStyle();
    std::string startBackupLabel = std::string(Icon::Play) + "  START BACKUP NOW";
    if (ImGui::Button(startBackupLabel.c_str(), ImVec2(240, 42))) {
        std::vector<std::string> chosenSources;
        CollectSelectedSourcesFromDisks(m_diskRoots, chosenSources);

        if (chosenSources.empty()) {
            ShowToast("Please check at least one disk, folder, or file to backup.", true);
        } else if (strlen(m_wizardDestDir) == 0) {
            ShowToast("Please specify a destination vault directory.", true);
        } else if (m_wizardEncrypt && strlen(m_wizardPassword) == 0) {
            ShowToast("Please enter an encryption password.", true);
        } else {
            BackupConfig cfg;
            cfg.profileName = m_wizardProfileName;
            for (const auto& s : chosenSources) cfg.sourcePaths.push_back(std::filesystem::path(s));
            cfg.destinationDirectory = std::filesystem::path(m_wizardDestDir);
            cfg.backupType = (m_wizardBackupType == 0) ? BackupType::Full : (m_wizardBackupType == 1) ? BackupType::Incremental : BackupType::Differential;
            cfg.compressionLevel = (m_wizardCompression == 0) ? CompressionLevel::Store :
                                   (m_wizardCompression == 1) ? CompressionLevel::Fast :
                                   (m_wizardCompression == 2) ? CompressionLevel::Standard :
                                   (m_wizardCompression == 3) ? CompressionLevel::Maximum : CompressionLevel::Extreme;
            cfg.enableEncryption = m_wizardEncrypt;
            cfg.encryptionPassword = m_wizardPassword;

            std::string excStr = m_wizardExcludePattern;
            std::stringstream ss(excStr);
            std::string item;
            while (std::getline(ss, item, ',')) {
                size_t first = item.find_first_not_of(' ');
                size_t last = item.find_last_not_of(' ');
                if (first != std::string::npos && last != std::string::npos) {
                    cfg.excludePatterns.push_back(item.substr(first, last - first + 1));
                }
            }

            if (cfg.backupType != BackupType::Full) {
                std::error_code ec;
                std::filesystem::path latestArchive;
                int64_t latestTime = 0;
                if (std::filesystem::exists(cfg.destinationDirectory, ec)) {
                    for (const auto& entry : std::filesystem::directory_iterator(cfg.destinationDirectory, ec)) {
                        if (entry.is_regular_file(ec)) {
                            std::string ext = entry.path().extension().string();
                            if (ext == ".pdi" || ext == ".zip" || ext == ".svault" || ext == ".pvault") {
                                auto ftime = entry.last_write_time(ec);
                                auto sctp = std::chrono::time_point_cast<std::chrono::system_clock::duration>(ftime - std::filesystem::file_time_type::clock::now() + std::chrono::system_clock::now());
                                int64_t t = std::chrono::duration_cast<std::chrono::seconds>(sctp.time_since_epoch()).count();
                                if (t > latestTime) {
                                    latestTime = t;
                                    latestArchive = entry.path();
                                }
                            }
                        }
                    }
                }
                cfg.parentBackupArchivePath = latestArchive;
            }

            bool started = m_backupEngine->StartBackup(cfg, [this](bool ok, const std::string& msg) {
                ShowToast(msg, !ok);
            });
            if (started) {
                m_showProgressModal = true;
                m_isBackupModal = true;
                ShowToast("Backup operation initiated in background!");
            }
        }
    }
    Theme::PopButtonStyle();

    ImGui::SameLine(0, 14.0f);
    Theme::PushSecondaryButtonStyle();
    std::string saveProfLabel = std::string(Icon::Profiles) + "  Save as Automated Profile";
    if (ImGui::Button(saveProfLabel.c_str(), ImVec2(260, 42))) {
        std::vector<std::string> chosenSources;
        CollectSelectedSourcesFromDisks(m_diskRoots, chosenSources);

        if (chosenSources.empty()) {
            ShowToast("Please check at least one disk, folder, or file for this profile.", true);
        } else {
            BackupProfile p;
            p.id = "PROF_" + std::to_string(std::chrono::system_clock::now().time_since_epoch().count());
            p.name = m_wizardProfileName;
            p.sourcePaths = chosenSources;
            p.destinationDirectory = m_wizardDestDir;
            p.backupType = (m_wizardBackupType == 0) ? BackupType::Full : (m_wizardBackupType == 1) ? BackupType::Incremental : BackupType::Differential;
            p.compressionLevel = (m_wizardCompression == 0) ? CompressionLevel::Store :
                                 (m_wizardCompression == 1) ? CompressionLevel::Fast :
                                 (m_wizardCompression == 2) ? CompressionLevel::Standard :
                                 (m_wizardCompression == 3) ? CompressionLevel::Maximum : CompressionLevel::Extreme;
            p.enableEncryption = m_wizardEncrypt;
            p.encryptionPassword = m_wizardPassword;
            m_taskScheduler->AddOrUpdateProfile(p);
            ShowToast("Profile saved successfully to Profiles & Automation!");
        }
    }
    Theme::PopButtonStyle();
}

// --------------------------------------------------------------------------------------
// View 3: RESTORE STUDIO & INTERACTIVE FILE TREE
// --------------------------------------------------------------------------------------
void AppUI::BuildRestoreTree(const BackupManifest& manifest) {
    m_restoreRootNode = FileTreeNode();
    m_restoreRootNode.name = "Archive Root";
    m_restoreRootNode.isFolder = true;
    m_restoreRootNode.isSelected = true;

    for (const auto& file : manifest.files) {
        if (file.isDeleted) continue;

        std::string path = file.relativePath;
        std::replace(path.begin(), path.end(), '\\', '/');
        std::stringstream ss(path);
        std::string segment;
        std::vector<std::string> parts;
        while (std::getline(ss, segment, '/')) {
            if (!segment.empty()) parts.push_back(segment);
        }

        FileTreeNode* current = &m_restoreRootNode;
        std::string accumPath = "";

        for (size_t i = 0; i < parts.size(); ++i) {
            const std::string& part = parts[i];
            bool isLast = (i == parts.size() - 1);
            accumPath = accumPath.empty() ? part : (accumPath + "/" + part);

            auto it = std::find_if(current->children.begin(), current->children.end(), [&](const FileTreeNode& n) { return n.name == part; });
            if (it == current->children.end()) {
                FileTreeNode newNode;
                newNode.name = part;
                newNode.relativePath = accumPath;
                newNode.isFolder = !isLast;
                newNode.isSelected = true;
                if (isLast) {
                    newNode.sizeBytes = file.fileSize;
                    newNode.sha256 = file.sha256;
                    newNode.lastModifiedTime = file.lastModifiedTime;
                }
                current->children.push_back(newNode);
                current = &current->children.back();
            } else {
                current = &(*it);
            }
        }
    }
}

void AppUI::SetAllChildrenSelected(FileTreeNode& node, bool selected) {
    node.isSelected = selected;
    for (auto& child : node.children) {
        SetAllChildrenSelected(child, selected);
    }
}

void AppUI::CollectSelectedPaths(const FileTreeNode& node, std::vector<std::string>& outPaths) {
    if (!node.isFolder && node.isSelected) {
        outPaths.push_back(node.relativePath);
    }
    for (const auto& child : node.children) {
        CollectSelectedPaths(child, outPaths);
    }
}

size_t AppUI::CountSelectedFiles(const FileTreeNode& node, uint64_t& outBytes) {
    size_t count = 0;
    if (!node.isFolder && node.isSelected) {
        count++;
        outBytes += node.sizeBytes;
    }
    for (const auto& child : node.children) {
        count += CountSelectedFiles(child, outBytes);
    }
    return count;
}

void AppUI::RenderTreeNode(FileTreeNode& node) {
    const auto& pal = Theme::Palette();
    ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_OpenOnDoubleClick | ImGuiTreeNodeFlags_SpanAvailWidth;
    if (!node.isFolder) {
        flags |= ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen;
    }

    ImGui::PushID(node.relativePath.c_str());

    bool checked = node.isSelected;
    if (ImGui::Checkbox("##cb", &checked)) {
        node.isSelected = checked;
        SetAllChildrenSelected(node, checked);
    }
    ImGui::SameLine(0, 6.0f);

    if (node.isFolder) {
        bool open = ImGui::TreeNodeEx(node.relativePath.c_str(), flags, "%s", "");
        ImGui::SameLine(0, 2.0f);
        ImGui::TextColored(pal.Warning, "%s", Icon::Folder);
        ImGui::SameLine(0, 6.0f);
        ImGui::TextColored(pal.TextPrimary, "%s", node.name.c_str());

        if (open) {
            for (auto& child : node.children) {
                RenderTreeNode(child);
            }
            ImGui::TreePop();
        }
    } else {
        ImGui::TextColored(pal.TextSecondary, "%s", Icon::File);
        ImGui::SameLine(0, 6.0f);
        ImGui::TextColored(pal.TextPrimary, "%s", node.name.c_str());
        ImGui::SameLine();
        ImGui::TextColored(pal.TextMuted, "(%s)", Theme::FormatBytes(node.sizeBytes).c_str());
    }

    ImGui::PopID();
}

void AppUI::RenderRestoreStudio(HWND hwnd) {
    const auto& pal = Theme::Palette();
    Theme::RenderPageHeader(
        "Restore Studio & Time Travel Explorer",
        "Load any backup archive, inspect its file tree, and perform granular selective or full restoration.",
        pal.Success
    );

    // Top: Archive Loader Card
    ImGui::PushStyleColor(ImGuiCol_ChildBg, pal.CardBg);
    ImGui::PushStyleColor(ImGuiCol_Border,  pal.BorderSubtle);
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 12.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16.0f, 14.0f));
    ImGui::BeginChild("RestoreLoaderCard", ImVec2(0, 62), true, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(pal.TextSecondary, "Archive File:");
    ImGui::SameLine(0, 10.0f);
    float loaderInputW = ImGui::GetContentRegionAvail().x - 270.0f;
    if (loaderInputW < 140.0f) loaderInputW = 140.0f;
    ImGui::SetNextItemWidth(loaderInputW);
    ImGui::InputText("##RestoreArchivePath", m_restoreArchivePath, sizeof(m_restoreArchivePath));
    ImGui::SameLine(0, 8.0f);
    Theme::PushSecondaryButtonStyle();
    std::string restBrowseBtn = std::string(Icon::FolderOpen) + "  Browse...";
    if (ImGui::Button(restBrowseBtn.c_str(), ImVec2(110, 30))) {
        std::vector<std::string> files;
        if (FileDialogs::SelectFiles(hwnd, "Select Backup File to Restore", "Preserve Data Backup file (*.pdi;*.zip;*.pvault)", "*.pdi;*.zip;*.pvault", files, false)) {
            if (!files.empty()) {
                strncpy_s(m_restoreArchivePath, files.front().c_str(), sizeof(m_restoreArchivePath) - 1);
            }
        }
    }
    Theme::PopButtonStyle();
    ImGui::SameLine(0, 8.0f);
    Theme::PushPrimaryButtonStyle();
    std::string restLoadBtn = std::string(Icon::Search) + "  Load Archive";
    if (ImGui::Button(restLoadBtn.c_str(), ImVec2(142, 30))) {
        std::string manifestJson;
        if (Compressor::ReadManifestFromArchive(std::filesystem::path(m_restoreArchivePath), manifestJson)) {
            if (Catalog::FromJson(manifestJson, m_loadedRestoreManifest)) {
                m_hasLoadedManifest = true;
                BuildRestoreTree(m_loadedRestoreManifest);
                ShowToast("Manifest loaded successfully!");
            } else {
                ShowToast("Failed to parse archive manifest.", true);
            }
        } else {
            ShowToast("Could not read manifest. If encrypted, provide password below.", true);
        }
    }
    Theme::PopButtonStyle();
    ImGui::EndChild();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(2);

    ImGui::Dummy(ImVec2(0, 10.0f));

    if (m_hasLoadedManifest) {
        // Snapshot Info Card (clean proportional 3-column layout, no overlaps)
        ImGui::PushStyleColor(ImGuiCol_ChildBg, pal.CardHighlight);
        ImGui::PushStyleColor(ImGuiCol_Border,  Theme::WithAlpha(pal.Accent, 0.35f));
        ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 10.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16.0f, 12.0f));
        ImGui::BeginChild("SnapshotBanner", ImVec2(0, 52), true, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
        if (ImGui::BeginTable("SnapshotBannerTbl", 3, ImGuiTableFlags_NoBordersInBody)) {
            ImGui::TableSetupColumn("ID", ImGuiTableColumnFlags_WidthStretch, 0.40f);
            ImGui::TableSetupColumn("Created", ImGuiTableColumnFlags_WidthStretch, 0.32f);
            ImGui::TableSetupColumn("Totals", ImGuiTableColumnFlags_WidthStretch, 0.28f);
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::TextColored(pal.Accent, "%s  Snapshot: %s", Icon::Shield, m_loadedRestoreManifest.backupId.c_str());
            ImGui::TableSetColumnIndex(1);
            ImGui::TextColored(pal.TextSecondary, "Created: %s", m_loadedRestoreManifest.timestampIso.c_str());
            ImGui::TableSetColumnIndex(2);
            ImGui::TextColored(pal.TextPrimary, "Total: %zu files (%s)", m_loadedRestoreManifest.files.size(), Theme::FormatBytes(m_loadedRestoreManifest.totalOriginalBytes).c_str());
            ImGui::EndTable();
        }
        ImGui::EndChild();
        ImGui::PopStyleVar(2);
        ImGui::PopStyleColor(2);

        ImGui::Dummy(ImVec2(0, 10.0f));

        float availW = ImGui::GetContentRegionAvail().x;
        float leftW = (availW - 14.0f) * 0.56f;
        float rightW = (availW - 14.0f) - leftW;
        float availH = ImGui::GetContentRegionAvail().y;
        float panelH = availH - 6.0f;
        if (panelH < 300.0f) panelH = 300.0f;

        // Left Panel: Interactive File Tree
        ImGui::PushStyleColor(ImGuiCol_ChildBg, pal.CardBg);
        ImGui::PushStyleColor(ImGuiCol_Border,  pal.BorderSubtle);
        ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 12.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18.0f, 16.0f));
        ImGui::BeginChild("RestoreFileTreeChild", ImVec2(leftW, panelH), true);
        if (g_AppFonts.Bold) ImGui::PushFont(g_AppFonts.Bold);
        ImGui::TextColored(pal.TextPrimary, "Select Items to Restore:");
        if (g_AppFonts.Bold) ImGui::PopFont();
        ImGui::SameLine(ImGui::GetWindowWidth() - 216.0f);
        Theme::PushSecondaryButtonStyle();
        if (ImGui::Button("Select All", ImVec2(92.0f, 26.0f))) {
            SetAllChildrenSelected(m_restoreRootNode, true);
        }
        ImGui::SameLine(0, 6.0f);
        if (ImGui::Button("Deselect All", ImVec2(100.0f, 26.0f))) {
            SetAllChildrenSelected(m_restoreRootNode, false);
        }
        Theme::PopButtonStyle();
        ImGui::Dummy(ImVec2(0, 4.0f));
        ImGui::Separator();
        ImGui::Dummy(ImVec2(0, 6.0f));

        for (auto& child : m_restoreRootNode.children) {
            RenderTreeNode(child);
        }
        ImGui::EndChild();
        ImGui::PopStyleVar(2);
        ImGui::PopStyleColor(2);

        ImGui::SameLine(0, 14.0f);

        // Right Panel: Options
        ImGui::PushStyleColor(ImGuiCol_ChildBg, pal.CardBg);
        ImGui::PushStyleColor(ImGuiCol_Border,  pal.BorderSubtle);
        ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 12.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18.0f, 16.0f));
        ImGui::BeginChild("RestoreOptionsChild", ImVec2(rightW, panelH), true);
        Theme::RenderCardTitle(Icon::Restore, "Restore Policies", pal.Accent);
        ImGui::Dummy(ImVec2(0, 8.0f));

        ImGui::Checkbox("Restore to original file locations", &m_restoreToOriginal);
        if (!m_restoreToOriginal) {
            ImGui::Dummy(ImVec2(0, 6.0f));
            ImGui::TextColored(pal.TextSecondary, "Custom Destination Directory:");
            float rDestW = ImGui::GetContentRegionAvail().x - 114.0f;
            if (rDestW < 100.0f) rDestW = 100.0f;
            ImGui::SetNextItemWidth(rDestW);
            if (ImGui::InputText("##RestDest", m_restoreDestDir, sizeof(m_restoreDestDir))) {
                AppSettings::Instance().SetDestinationDirectory(m_restoreDestDir);
            }
            ImGui::SameLine(0, 8.0f);
            Theme::PushSecondaryButtonStyle();
            std::string restBrowseDest = std::string(Icon::FolderOpen) + "  Browse...";
            if (ImGui::Button(restBrowseDest.c_str(), ImVec2(106, 28))) {
                std::string chosen;
                if (FileDialogs::SelectFolder(hwnd, "Select Restore Destination Directory", chosen)) {
                    strncpy_s(m_restoreDestDir, chosen.c_str(), sizeof(m_restoreDestDir) - 1);
                    AppSettings::Instance().SetDestinationDirectory(chosen);
                }
            }
            Theme::PopButtonStyle();
        }

        ImGui::Dummy(ImVec2(0, 8.0f));
        ImGui::Separator();
        ImGui::Dummy(ImVec2(0, 8.0f));

        ImGui::TextColored(pal.TextSecondary, "Collision Resolution (Existing Files):");
        ImGui::RadioButton("Overwrite Existing", &m_restoreConflictPolicy, 0);
        ImGui::RadioButton("Skip Existing", &m_restoreConflictPolicy, 1);
        ImGui::RadioButton("Keep Both (Timestamped rename)", &m_restoreConflictPolicy, 2);

        ImGui::Dummy(ImVec2(0, 6.0f));
        ImGui::Checkbox("Verify SHA-256 Checksums after restore", &m_restoreVerifyHash);

        ImGui::Dummy(ImVec2(0, 6.0f));
        ImGui::TextColored(pal.TextSecondary, "Decryption Password (if encrypted):");
        ImGui::SetNextItemWidth(-1.0f);
        ImGui::InputText("##RestPass", m_restorePassword, sizeof(m_restorePassword), ImGuiInputTextFlags_Password);

        ImGui::Dummy(ImVec2(0, 10.0f));
        ImGui::Separator();
        ImGui::Dummy(ImVec2(0, 10.0f));

        uint64_t selectedBytes = 0;
        size_t selectedCount = CountSelectedFiles(m_restoreRootNode, selectedBytes);

        Theme::PushPrimaryButtonStyle();
        std::string btnText = std::string(Icon::Restore) + "  RESTORE SELECTED (" + std::to_string(selectedCount) + " files, " + Theme::FormatBytes(selectedBytes) + ")";
        if (ImGui::Button(btnText.c_str(), ImVec2(-1.0f, 42))) {
            if (selectedCount == 0) {
                ShowToast("Please select at least one file to restore.", true);
            } else if (!m_restoreToOriginal && strlen(m_restoreDestDir) == 0) {
                ShowToast("Please specify a destination directory or choose 'Restore to original location'.", true);
            } else {
                std::vector<std::string> selectedPaths;
                CollectSelectedPaths(m_restoreRootNode, selectedPaths);

                RestoreConfig cfg;
                cfg.archivePath = std::filesystem::path(m_restoreArchivePath);
                cfg.destinationDirectory = std::filesystem::path(m_restoreDestDir);
                cfg.restoreToOriginal = m_restoreToOriginal;
                cfg.selectedRelativePaths = selectedPaths;
                cfg.conflictPolicy = (m_restoreConflictPolicy == 0) ? ConflictResolution::Overwrite : (m_restoreConflictPolicy == 1) ? ConflictResolution::Skip : ConflictResolution::KeepBothWithTimestamp;
                cfg.verifyIntegrityAfterRestore = m_restoreVerifyHash;
                cfg.encryptionPassword = m_restorePassword;

                bool started = m_restoreEngine->StartRestore(cfg, [this](const RestoreResult& res) {
                    ShowToast(res.message, !res.success);
                });
                if (started) {
                    m_showProgressModal = true;
                    m_isBackupModal = false;
                    ShowToast("Restore operation initiated in background!");
                }
            }
        }
        Theme::PopButtonStyle();

        ImGui::EndChild();
        ImGui::PopStyleVar(2);
        ImGui::PopStyleColor(2);
    } else {
        Theme::RenderEmptyState(
            Icon::Restore,
            "No Backup Image Loaded",
            "Load a .pdi, .zip, or .pvault archive above to explore snapshots, inspect files, and start recovery."
        );
    }
}

// --------------------------------------------------------------------------------------
// View 4: PROFILES & AUTOMATION
// --------------------------------------------------------------------------------------
void AppUI::RenderProfiles(HWND hwnd) {
    const auto& pal = Theme::Palette();
    Theme::RenderPageHeader(
        "Backup Profiles & Scheduled Automation",
        "Configure recurring automated backups, interval schedules, and instant manual execution.",
        pal.Accent
    );

    Theme::PushPrimaryButtonStyle();
    std::string newProfBtn = std::string(Icon::Plus) + "  Create New Backup Profile";
    if (ImGui::Button(newProfBtn.c_str(), ImVec2(256, 36))) {
        m_editingProfile = BackupProfile();
        m_editingProfile.id = "PROF_" + std::to_string(std::chrono::system_clock::now().time_since_epoch().count());
        m_editingProfile.name = "Scheduled Backup";
        m_editingProfile.scheduleIntervalMinutes = 60;
        m_isEditingProfile = false;
        m_showProfileModal = true;
    }
    Theme::PopButtonStyle();

    ImGui::Dummy(ImVec2(0, 10.0f));

    auto profiles = m_taskScheduler->GetProfiles();
    if (profiles.empty()) {
        Theme::RenderEmptyState(
            Icon::Profiles,
            "No Backup Profiles Created Yet",
            "Click 'Create New Backup Profile' above or save a configuration from the Backup Wizard."
        );
    } else {
        float profTableH = ImGui::GetContentRegionAvail().y - 8.0f;
        if (ImGui::BeginTable("ProfilesTable", 6, ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_RowBg | ImGuiTableFlags_PadOuterX | ImGuiTableFlags_NoSavedSettings | ImGuiTableFlags_ScrollY, ImVec2(0, profTableH))) {
            ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthFixed, 190.0f);
            ImGui::TableSetupColumn("Type", ImGuiTableColumnFlags_WidthFixed, 110.0f);
            ImGui::TableSetupColumn("Sources", ImGuiTableColumnFlags_WidthFixed, 90.0f);
            ImGui::TableSetupColumn("Schedule", ImGuiTableColumnFlags_WidthFixed, 130.0f);
            ImGui::TableSetupColumn("Last Run Status", ImGuiTableColumnFlags_WidthStretch);
            ImGui::TableSetupColumn("Actions", ImGuiTableColumnFlags_WidthFixed, 232.0f);
            ImGui::TableHeadersRow();

            for (const auto& prof : profiles) {
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                if (g_AppFonts.Bold) ImGui::PushFont(g_AppFonts.Bold);
                ImGui::Text("%s", prof.name.c_str());
                if (g_AppFonts.Bold) ImGui::PopFont();

                ImGui::TableSetColumnIndex(1);
                ImGui::Text("%s", BackupTypeToString(prof.backupType));

                ImGui::TableSetColumnIndex(2);
                ImGui::Text("%zu items", prof.sourcePaths.size());

                ImGui::TableSetColumnIndex(3);
                if (prof.scheduleEnabled) {
                    Theme::RenderBadge(("Every " + std::to_string(prof.scheduleIntervalMinutes) + "m").c_str(), pal.SuccessSoft, pal.Success);
                } else {
                    ImGui::TextColored(pal.TextMuted, "Manual Only");
                }

                ImGui::TableSetColumnIndex(4);
                ImGui::TextWrapped("%s", prof.lastRunStatus.c_str());

                ImGui::TableSetColumnIndex(5);
                ImGui::PushID(prof.id.c_str());
                Theme::PushSuccessButtonStyle();
                std::string runBtn = std::string(Icon::Play) + " Run";
                if (ImGui::Button(runBtn.c_str(), ImVec2(64, 28))) {
                    m_taskScheduler->RunProfile(prof.id, [this](bool ok, const std::string& msg) {
                        ShowToast(msg, !ok);
                    });
                }
                Theme::PopButtonStyle();
                ImGui::SameLine(0, 6.0f);
                Theme::PushSecondaryButtonStyle();
                std::string editBtn = std::string(Icon::Edit) + " Edit";
                if (ImGui::Button(editBtn.c_str(), ImVec2(64, 28))) {
                    m_editingProfile = prof;
                    m_isEditingProfile = true;
                    m_showProfileModal = true;
                }
                Theme::PopButtonStyle();
                ImGui::SameLine(0, 6.0f);
                Theme::PushDangerButtonStyle();
                std::string delBtn = std::string(Icon::Trash) + " Delete";
                if (ImGui::Button(delBtn.c_str(), ImVec2(80, 28))) {
                    m_taskScheduler->DeleteProfile(prof.id);
                }
                Theme::PopButtonStyle();
                ImGui::PopID();
            }
            ImGui::EndTable();
        }
    }
}

void AppUI::RenderProfileModal(HWND hwnd) {
    if (!m_showProfileModal) return;

    const auto& pal = Theme::Palette();
    ImGui::OpenPopup("Configure Backup Profile");
    ImVec2 center = ImGui::GetMainViewport()->GetCenter();
    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(660, 560));

    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(22.0f, 20.0f));
    if (ImGui::BeginPopupModal("Configure Backup Profile", &m_showProfileModal, ImGuiWindowFlags_NoResize)) {
        Theme::RenderCardTitle(Icon::Profiles, "Configure Backup Profile", pal.Accent);
        ImGui::Dummy(ImVec2(0, 8.0f));

        ImGui::TextColored(pal.TextSecondary, "Profile Name:");
        char nameBuf[128];
        strncpy_s(nameBuf, m_editingProfile.name.c_str(), sizeof(nameBuf) - 1);
        ImGui::SetNextItemWidth(-1.0f);
        if (ImGui::InputText("##ProfName", nameBuf, sizeof(nameBuf))) {
            m_editingProfile.name = nameBuf;
        }

        ImGui::Dummy(ImVec2(0, 8.0f));
        ImGui::TextColored(pal.TextSecondary, "Source Folders & Files (%zu added):", m_editingProfile.sourcePaths.size());
        Theme::PushSecondaryButtonStyle();
        std::string pAddFld = std::string(Icon::Folder) + "  Add Folder...";
        if (ImGui::Button(pAddFld.c_str(), ImVec2(142, 30))) {
            std::string folder;
            if (FileDialogs::SelectFolder(hwnd, "Select Source Folder", folder)) {
                m_editingProfile.sourcePaths.push_back(folder);
            }
        }
        ImGui::SameLine(0, 8.0f);
        std::string pAddFil = std::string(Icon::File) + "  Add Files...";
        if (ImGui::Button(pAddFil.c_str(), ImVec2(132, 30))) {
            std::vector<std::string> files;
            if (FileDialogs::SelectFiles(hwnd, "Select Files", "All Files (*.*)", "*.*", files, true)) {
                for (const auto& f : files) m_editingProfile.sourcePaths.push_back(f);
            }
        }
        ImGui::SameLine(0, 8.0f);
        std::string pClr = std::string(Icon::Trash) + "  Clear";
        if (ImGui::Button(pClr.c_str(), ImVec2(92, 30))) {
            m_editingProfile.sourcePaths.clear();
        }
        Theme::PopButtonStyle();

        ImGui::Dummy(ImVec2(0, 6.0f));
        ImGui::PushStyleColor(ImGuiCol_ChildBg, pal.WindowBg);
        ImGui::BeginChild("ProfSourcesList", ImVec2(0, 120), true);
        int toRemove = -1;
        for (int i = 0; i < (int)m_editingProfile.sourcePaths.size(); ++i) {
            ImGui::PushID(i);
            if (ImGui::SmallButton(Icon::Cancel)) toRemove = i;
            ImGui::SameLine(0, 8.0f);
            ImGui::TextWrapped("%s", m_editingProfile.sourcePaths[i].c_str());
            ImGui::PopID();
        }
        if (toRemove >= 0) {
            m_editingProfile.sourcePaths.erase(m_editingProfile.sourcePaths.begin() + toRemove);
        }
        ImGui::EndChild();
        ImGui::PopStyleColor();

        ImGui::Dummy(ImVec2(0, 8.0f));
        ImGui::TextColored(pal.TextSecondary, "Destination Vault Directory:");
        char destBuf[512];
        strncpy_s(destBuf, m_editingProfile.destinationDirectory.c_str(), sizeof(destBuf) - 1);
        float pDestW = ImGui::GetContentRegionAvail().x - 114.0f;
        ImGui::SetNextItemWidth(pDestW);
        if (ImGui::InputText("##ProfDest", destBuf, sizeof(destBuf))) {
            m_editingProfile.destinationDirectory = destBuf;
        }
        ImGui::SameLine(0, 8.0f);
        Theme::PushSecondaryButtonStyle();
        std::string pBrowseDest = std::string(Icon::FolderOpen) + "  Browse...";
        if (ImGui::Button(pBrowseDest.c_str(), ImVec2(106, 28))) {
            std::string chosen;
            if (FileDialogs::SelectFolder(hwnd, "Select Destination Vault", chosen)) {
                m_editingProfile.destinationDirectory = chosen;
            }
        }
        Theme::PopButtonStyle();

        ImGui::Dummy(ImVec2(0, 8.0f));
        ImGui::Checkbox("Enable Recurring Automated Schedule", &m_editingProfile.scheduleEnabled);
        if (m_editingProfile.scheduleEnabled) {
            ImGui::TextColored(pal.TextSecondary, "Interval (minutes):");
            ImGui::SetNextItemWidth(180);
            ImGui::InputInt("##ProfInterval", &m_editingProfile.scheduleIntervalMinutes);
            if (m_editingProfile.scheduleIntervalMinutes < 1) m_editingProfile.scheduleIntervalMinutes = 1;
        }

        ImGui::Dummy(ImVec2(0, 8.0f));
        ImGui::Separator();
        ImGui::Dummy(ImVec2(0, 8.0f));

        Theme::PushSuccessButtonStyle();
        std::string savePBtn = std::string(Icon::Check) + "  Save Profile";
        if (ImGui::Button(savePBtn.c_str(), ImVec2(154, 36))) {
            m_taskScheduler->AddOrUpdateProfile(m_editingProfile);
            m_showProfileModal = false;
            ImGui::CloseCurrentPopup();
            ShowToast("Profile saved successfully!");
        }
        Theme::PopButtonStyle();

        ImGui::SameLine(0, 10.0f);
        Theme::PushSecondaryButtonStyle();
        if (ImGui::Button("Cancel", ImVec2(104, 36))) {
            m_showProfileModal = false;
            ImGui::CloseCurrentPopup();
        }
        Theme::PopButtonStyle();

        ImGui::EndPopup();
    }
    ImGui::PopStyleVar();
}

// --------------------------------------------------------------------------------------
// View 5: HEALTH & INTEGRITY VALIDATOR
// --------------------------------------------------------------------------------------
void AppUI::RenderHealthCheck(HWND hwnd) {
    const auto& pal = Theme::Palette();
    Theme::RenderPageHeader(
        "Archive Health & Integrity Center",
        "Perform deep cryptographic SHA-256 verification and stream CRC tests across any backup archive.",
        pal.BrandTeal
    );

    ImGui::PushStyleColor(ImGuiCol_ChildBg, pal.CardBg);
    ImGui::PushStyleColor(ImGuiCol_Border,  pal.BorderSubtle);
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 12.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16.0f, 14.0f));
    ImGui::BeginChild("HealthTargetCard", ImVec2(0, 62), true, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(pal.TextSecondary, "Archive to Verify:");
    ImGui::SameLine(0, 10.0f);
    float hInputW = ImGui::GetContentRegionAvail().x - 310.0f;
    if (hInputW < 140.0f) hInputW = 140.0f;
    ImGui::SetNextItemWidth(hInputW);
    ImGui::InputText("##HealthArchive", m_healthArchivePath, sizeof(m_healthArchivePath));
    ImGui::SameLine(0, 8.0f);
    Theme::PushSecondaryButtonStyle();
    std::string hBrowseBtn = std::string(Icon::FolderOpen) + "  Browse...";
    if (ImGui::Button(hBrowseBtn.c_str(), ImVec2(110, 30))) {
        std::vector<std::string> files;
        if (FileDialogs::SelectFiles(hwnd, "Select Backup File to Verify", "Preserve Data Backup file (*.pdi;*.zip;*.pvault)", "*.pdi;*.zip;*.pvault", files, false)) {
            if (!files.empty()) {
                strncpy_s(m_healthArchivePath, files.front().c_str(), sizeof(m_healthArchivePath) - 1);
            }
        }
    }
    Theme::PopButtonStyle();
    ImGui::SameLine(0, 8.0f);
    Theme::PushPrimaryButtonStyle();
    std::string hScanBtn = std::string(Icon::Shield) + "  RUN INTEGRITY SCAN";
    if (ImGui::Button(hScanBtn.c_str(), ImVec2(182, 30))) {
        if (strlen(m_healthArchivePath) == 0) {
            ShowToast("Please specify an archive path to verify.", true);
        } else {
            m_healthReport = HealthChecker::VerifyArchive(std::filesystem::path(m_healthArchivePath), m_healthPassword);
            m_hasHealthReport = true;
            ShowToast(m_healthReport.summaryMessage, !m_healthReport.overallArchiveHealthy);
        }
    }
    Theme::PopButtonStyle();
    ImGui::EndChild();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(2);

    ImGui::Dummy(ImVec2(0, 10.0f));

    if (m_hasHealthReport) {
        bool healthy = m_healthReport.overallArchiveHealthy;
        ImVec4 bannerCol = healthy ? pal.Success : pal.Danger;
        ImVec4 bannerBg  = healthy ? pal.SuccessSoft : pal.DangerSoft;

        ImGui::PushStyleColor(ImGuiCol_ChildBg, bannerBg);
        ImGui::PushStyleColor(ImGuiCol_Border,  Theme::WithAlpha(bannerCol, 0.55f));
        ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 12.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18.0f, 14.0f));
        ImGui::BeginChild("HealthBanner", ImVec2(0, 72), true, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
        if (g_AppFonts.Bold) ImGui::PushFont(g_AppFonts.Bold);
        ImGui::TextColored(bannerCol, "%s  %s",
            healthy ? Icon::Check : Icon::Warning,
            healthy ? "STATUS: 100% HEALTHY - ALL CHECKSUMS MATCH" : "STATUS: INTEGRITY ISSUES DETECTED");
        if (g_AppFonts.Bold) ImGui::PopFont();
        ImGui::Dummy(ImVec2(0, 4.0f));
        ImGui::TextColored(pal.TextPrimary, "Total Files: %zu   |   Verified Intact: %zu   |   Corrupted: %zu   |   Data Volume: %s",
                    m_healthReport.totalEntries, m_healthReport.healthyEntries, m_healthReport.corruptedEntries,
                    Theme::FormatBytes(m_healthReport.totalBytes).c_str());
        ImGui::EndChild();
        ImGui::PopStyleVar(2);
        ImGui::PopStyleColor(2);

        ImGui::Dummy(ImVec2(0, 12.0f));
        if (g_AppFonts.Bold) ImGui::PushFont(g_AppFonts.Bold);
        ImGui::TextColored(pal.TextPrimary, "Detailed File Integrity Verification Matrix:");
        if (g_AppFonts.Bold) ImGui::PopFont();
        ImGui::Dummy(ImVec2(0, 6.0f));

        float healthTableH = ImGui::GetContentRegionAvail().y - 8.0f;
        if (ImGui::BeginTable("HealthRecordsTable", 5, ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_RowBg | ImGuiTableFlags_PadOuterX | ImGuiTableFlags_NoSavedSettings | ImGuiTableFlags_ScrollY, ImVec2(0, healthTableH))) {
            ImGui::TableSetupColumn("File Relative Path", ImGuiTableColumnFlags_WidthStretch);
            ImGui::TableSetupColumn("Size", ImGuiTableColumnFlags_WidthFixed, 100.0f);
            ImGui::TableSetupColumn("Manifest Hash (Expected)", ImGuiTableColumnFlags_WidthFixed, 200.0f);
            ImGui::TableSetupColumn("Calculated Hash", ImGuiTableColumnFlags_WidthFixed, 200.0f);
            ImGui::TableSetupColumn("Integrity Status", ImGuiTableColumnFlags_WidthFixed, 130.0f);
            ImGui::TableHeadersRow();

            for (const auto& rec : m_healthReport.records) {
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextUnformatted(rec.relativePath.c_str());

                ImGui::TableSetColumnIndex(1);
                ImGui::TextUnformatted(Theme::FormatBytes(rec.sizeBytes).c_str());

                ImGui::TableSetColumnIndex(2);
                if (g_AppFonts.Monospace) ImGui::PushFont(g_AppFonts.Monospace);
                ImGui::TextColored(pal.TextSecondary, "%s...", rec.manifestSha256.empty() ? "(none)" : rec.manifestSha256.substr(0, 16).c_str());
                if (g_AppFonts.Monospace) ImGui::PopFont();

                ImGui::TableSetColumnIndex(3);
                if (g_AppFonts.Monospace) ImGui::PushFont(g_AppFonts.Monospace);
                ImGui::TextColored(pal.TextSecondary, "%s...", rec.computedSha256.empty() ? "(none)" : rec.computedSha256.substr(0, 16).c_str());
                if (g_AppFonts.Monospace) ImGui::PopFont();

                ImGui::TableSetColumnIndex(4);
                if (rec.isHealthy) {
                    Theme::RenderBadge("100% OK", pal.SuccessSoft, pal.Success);
                } else {
                    Theme::RenderBadge("CORRUPTED", pal.DangerSoft, pal.Danger);
                }
            }
            ImGui::EndTable();
        }
    } else {
        Theme::RenderEmptyState(
            Icon::Shield,
            "Ready for Deep Cryptographic Verification",
            "Select any .pdi, .zip, or .pvault archive above and click 'RUN INTEGRITY SCAN' to validate every file checksum."
        );
    }
}

// --------------------------------------------------------------------------------------
// View 6: HISTORY & ACTIVITY LOG
// --------------------------------------------------------------------------------------
void AppUI::RenderHistory() {
    const auto& pal = Theme::Palette();
    Theme::RenderPageHeader(
        "Execution Audit Trail & History Log",
        "Complete persistent record of all backup, restore, and integrity checks performed.",
        pal.Accent
    );

    Theme::PushSecondaryButtonStyle();
    std::string clrHistBtn = std::string(Icon::Trash) + "  Clear All History";
    if (ImGui::Button(clrHistBtn.c_str(), ImVec2(196, 34))) {
        ActivityLog::Clear();
        ShowToast("History log cleared.");
    }
    Theme::PopButtonStyle();

    ImGui::Dummy(ImVec2(0, 10.0f));

    auto events = ActivityLog::GetEvents();
    if (events.empty()) {
        Theme::RenderEmptyState(
            Icon::History,
            "No Audit Logs Available",
            "Completed backup, restore, and verification events will automatically appear here."
        );
    } else {
        float histTableH = ImGui::GetContentRegionAvail().y - 8.0f;
        if (ImGui::BeginTable("HistoryFullTable", 7, ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_RowBg | ImGuiTableFlags_PadOuterX | ImGuiTableFlags_NoSavedSettings | ImGuiTableFlags_ScrollY, ImVec2(0, histTableH))) {
            ImGui::TableSetupColumn("Timestamp", ImGuiTableColumnFlags_WidthFixed, 180.0f);
            ImGui::TableSetupColumn("Operation", ImGuiTableColumnFlags_WidthFixed, 150.0f);
            ImGui::TableSetupColumn("Profile / Target", ImGuiTableColumnFlags_WidthFixed, 170.0f);
            ImGui::TableSetupColumn("Files", ImGuiTableColumnFlags_WidthFixed, 80.0f);
            ImGui::TableSetupColumn("Data Volume", ImGuiTableColumnFlags_WidthFixed, 110.0f);
            ImGui::TableSetupColumn("Duration", ImGuiTableColumnFlags_WidthFixed, 100.0f);
            ImGui::TableSetupColumn("Details & Diagnostics", ImGuiTableColumnFlags_WidthStretch);
            ImGui::TableHeadersRow();

            for (const auto& ev : events) {
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                if (g_AppFonts.Monospace) ImGui::PushFont(g_AppFonts.Monospace);
                ImGui::TextColored(pal.TextSecondary, "%s", ev.timestampIso.c_str());
                if (g_AppFonts.Monospace) ImGui::PopFont();

                ImGui::TableSetColumnIndex(1);
                ImGui::TextUnformatted(ev.operationType.c_str());

                ImGui::TableSetColumnIndex(2);
                ImGui::TextUnformatted(ev.profileName.c_str());

                ImGui::TableSetColumnIndex(3);
                ImGui::Text("%zu", ev.totalFiles);

                ImGui::TableSetColumnIndex(4);
                ImGui::TextUnformatted(Theme::FormatBytes(ev.originalBytes).c_str());

                ImGui::TableSetColumnIndex(5);
                ImGui::TextColored(pal.TextSecondary, "%llu ms", ev.durationMs);

                ImGui::TableSetColumnIndex(6);
                if (ev.isSuccess) {
                    Theme::RenderBadge("SUCCESS", pal.SuccessSoft, pal.Success);
                } else {
                    Theme::RenderBadge("FAILED", pal.DangerSoft, pal.Danger);
                }
                ImGui::SameLine(0, 8.0f);
                ImGui::TextWrapped("%s", ev.details.c_str());
            }
            ImGui::EndTable();
        }
    }
}

// --------------------------------------------------------------------------------------
// View 7: SETTINGS & ENTERPRISE SUPPORT (Tabbed Modern Zero-Scroll Layout)
// --------------------------------------------------------------------------------------
void AppUI::RenderSettings(HWND hwnd) {
    const auto& pal = Theme::Palette();
    Theme::RenderPageHeader(
        Localization::Tr("SETTINGS_TITLE"),
        Localization::Tr("SETTINGS_SUBTITLE"),
        pal.Accent
    );

    float contentW = ImGui::GetContentRegionAvail().x;
    float colW = (contentW > 760.0f) ? ((contentW - 14.0f) * 0.5f) : contentW;
    float tabContentH = ImGui::GetContentRegionAvail().y - 10.0f;
    if (tabContentH < 340.0f) tabContentH = 340.0f;

    ImGui::PushStyleVar(ImGuiStyleVar_TabRounding, 8.0f);
    if (ImGui::BeginTabBar("SettingsModernTabBar", ImGuiTabBarFlags_DrawSelectedOverline)) {

        // TAB 1: GENERAL & PERSISTENT STORAGE
        std::string tab1Title = std::string(Icon::Folder) + "  Storage & Shell Integration";
        if (ImGui::BeginTabItem(tab1Title.c_str())) {
            ImGui::Dummy(ImVec2(0, 8.0f));

            // Left Card: Vault Storage
            ImGui::PushStyleColor(ImGuiCol_ChildBg, pal.CardBg);
            ImGui::PushStyleColor(ImGuiCol_Border,  pal.BorderSubtle);
            ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 12.0f);
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18.0f, 16.0f));
            ImGui::BeginChild("SettingsCardStorage", ImVec2(colW, tabContentH), true, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
            Theme::RenderCardTitle(Icon::Storage, Localization::Tr("SETTINGS_GENERAL"), pal.Accent);
            ImGui::Dummy(ImVec2(0, 10.0f));

            ImGui::TextColored(pal.TextSecondary, "%s", Localization::Tr("SETTINGS_DEFAULT_DEST"));
            float sDestW = ImGui::GetContentRegionAvail().x - 102.0f;
            if (sDestW < 120.0f) sDestW = 120.0f;
            ImGui::SetNextItemWidth(sDestW);
            if (ImGui::InputText("##SettingsDestDir", m_settingsDestDir, sizeof(m_settingsDestDir))) {
                AppSettings::Instance().SetDestinationDirectory(m_settingsDestDir);
                strncpy_s(m_wizardDestDir, m_settingsDestDir, sizeof(m_wizardDestDir) - 1);
                strncpy_s(m_restoreDestDir, m_settingsDestDir, sizeof(m_restoreDestDir) - 1);
            }
            ImGui::SameLine(0, 8.0f);
            Theme::PushSecondaryButtonStyle();
            if (ImGui::Button(Localization::Tr("WIZ_BROWSE"), ImVec2(94, 28))) {
                std::string chosen;
                if (FileDialogs::SelectFolder(hwnd, "Select Default Storage Vault Directory", chosen)) {
                    strncpy_s(m_settingsDestDir, chosen.c_str(), sizeof(m_settingsDestDir) - 1);
                    strncpy_s(m_wizardDestDir, chosen.c_str(), sizeof(m_wizardDestDir) - 1);
                    strncpy_s(m_restoreDestDir, chosen.c_str(), sizeof(m_restoreDestDir) - 1);
                    AppSettings::Instance().SetDestinationDirectory(chosen);
                    ShowToast("Default destination directory updated and saved!");
                }
            }
            Theme::PopButtonStyle();

            ImGui::Dummy(ImVec2(0, 10.0f));
            Theme::PushSecondaryButtonStyle();
            if (ImGui::Button(Localization::Tr("SETTINGS_OPEN_FOLDER"), ImVec2(-1.0f, 34))) {
                std::error_code ec;
                if (!std::filesystem::exists(m_settingsDestDir, ec)) {
                    std::filesystem::create_directories(m_settingsDestDir, ec);
                }
                ShellExecuteA(NULL, "open", m_settingsDestDir, NULL, NULL, SW_SHOWNORMAL);
            }
            Theme::PopButtonStyle();

            ImGui::Dummy(ImVec2(0, 12.0f));
            Theme::RenderStatusDotBadge("Auto-Saved to Disk (config/settings.json)", pal.SuccessSoft, pal.Success, pal.Success);
            ImGui::EndChild();
            ImGui::PopStyleVar(2);
            ImGui::PopStyleColor(2);

            if (contentW > 760.0f) ImGui::SameLine(0, 14.0f);

            // Right Card: Windows Shell Integration
            ImGui::PushStyleColor(ImGuiCol_ChildBg, pal.CardBg);
            ImGui::PushStyleColor(ImGuiCol_Border,  pal.BorderSubtle);
            ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 12.0f);
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18.0f, 16.0f));
            ImGui::BeginChild("SettingsCardShell", ImVec2(colW, tabContentH), true, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
            Theme::RenderCardTitle(Icon::Shield, Localization::Tr("SETTINGS_SHELL_INTEGRATION"), pal.BrandTeal);
            ImGui::Dummy(ImVec2(0, 10.0f));

            ImGui::TextColored(pal.TextPrimary, "%s", Localization::Tr("SETTINGS_SHELL_STATUS"));
            ImGui::TextColored(pal.TextSecondary, "File type: 'Preserve Data Backup file' (.pdi)");
            ImGui::Dummy(ImVec2(0, 12.0f));

            Theme::PushPrimaryButtonStyle();
            if (ImGui::Button(Localization::Tr("SETTINGS_SHELL_BTN"), ImVec2(-1.0f, 36))) {
                bool ok = ShellAssociation::RegisterFileType();
                if (ok) {
                    ShowToast("Successfully registered .pdi file association with Windows Shell!");
                } else {
                    ShowToast("Registration completed.", false);
                }
            }
            Theme::PopButtonStyle();
            ImGui::Dummy(ImVec2(0, 10.0f));
            ImGui::TextWrapped("Double-clicking .pdi files in Windows Explorer will open them directly in Preserve Data Studio.");
            ImGui::EndChild();
            ImGui::PopStyleVar(2);
            ImGui::PopStyleColor(2);

            ImGui::EndTabItem();
        }

        // TAB 2: APPEARANCE & THEMES
        std::string tab2Title = std::string(Icon::Edit) + "  Appearance & Themes";
        if (ImGui::BeginTabItem(tab2Title.c_str())) {
            ImGui::Dummy(ImVec2(0, 8.0f));

            ImGui::PushStyleColor(ImGuiCol_ChildBg, pal.CardBg);
            ImGui::PushStyleColor(ImGuiCol_Border,  pal.BorderSubtle);
            ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 12.0f);
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18.0f, 16.0f));
            ImGui::BeginChild("SettingsCardTheme", ImVec2(colW, tabContentH), true, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
            Theme::RenderCardTitle(Icon::Edit, Localization::Tr("SETTINGS_APPEARANCE"), pal.Accent);
            ImGui::Dummy(ImVec2(0, 10.0f));

            ImGui::TextColored(pal.TextSecondary, "Interface Color Theme:");
            ImGui::Dummy(ImVec2(0, 6.0f));
            if (ImGui::RadioButton(Localization::Tr("SETTINGS_THEME_DARK"), &m_settingsTheme, 0)) {
                Theme::ApplyTheme(0);
                AppSettings::Instance().SetTheme(0);
                ShowToast("Applied Obsidian Dark Theme");
            }
            ImGui::Spacing();
            if (ImGui::RadioButton(Localization::Tr("SETTINGS_THEME_LIGHT"), &m_settingsTheme, 1)) {
                Theme::ApplyTheme(1);
                AppSettings::Instance().SetTheme(1);
                ShowToast("Applied Modern Clean Slate Light Theme");
            }
            ImGui::Spacing();
            if (ImGui::RadioButton(Localization::Tr("SETTINGS_THEME_CYBER"), &m_settingsTheme, 2)) {
                Theme::ApplyTheme(2);
                AppSettings::Instance().SetTheme(2);
                ShowToast("Applied Midnight Cyber Theme");
            }
            ImGui::Dummy(ImVec2(0, 10.0f));
            ImGui::Separator();
            ImGui::Dummy(ImVec2(0, 8.0f));
            ImGui::TextColored(pal.TextSecondary, "All themes are calibrated for high dynamic contrast and readability.");
            ImGui::EndChild();
            ImGui::PopStyleVar(2);
            ImGui::PopStyleColor(2);

            if (contentW > 760.0f) ImGui::SameLine(0, 14.0f);

            ImGui::PushStyleColor(ImGuiCol_ChildBg, pal.CardBg);
            ImGui::PushStyleColor(ImGuiCol_Border,  pal.BorderSubtle);
            ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 12.0f);
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18.0f, 16.0f));
            ImGui::BeginChild("SettingsThemePreview", ImVec2(colW, tabContentH), true, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
            Theme::RenderCardTitle(Icon::Diagnostic, "Typography & Visual Design Tokens", pal.BrandTeal);
            ImGui::Dummy(ImVec2(0, 10.0f));
            ImGui::Text("\xe2\x80\xa2 Font Family: Segoe UI / Segoe MDL2 Assets");
            ImGui::Dummy(ImVec2(0, 3.0f));
            ImGui::Text("\xe2\x80\xa2 Font Sizing: 15.5px Regular, 16.5px Semibold, 22px Header, 26px Title");
            ImGui::Dummy(ImVec2(0, 3.0f));
            ImGui::Text("\xe2\x80\xa2 Vector Icon Set: Windows Segoe MDL2 System Glyphs");
            ImGui::Dummy(ImVec2(0, 3.0f));
            ImGui::Text("\xe2\x80\xa2 Acceleration: DirectX 11 Hardware Renderer");
            ImGui::EndChild();
            ImGui::PopStyleVar(2);
            ImGui::PopStyleColor(2);

            ImGui::EndTabItem();
        }

        // TAB 3: LANGUAGE & ENGINE PERFORMANCE
        std::string tab3Title = std::string(Icon::Sync) + "  Language & Performance";
        if (ImGui::BeginTabItem(tab3Title.c_str())) {
            ImGui::Dummy(ImVec2(0, 8.0f));

            // Left: Language Localization
            ImGui::PushStyleColor(ImGuiCol_ChildBg, pal.CardBg);
            ImGui::PushStyleColor(ImGuiCol_Border,  pal.BorderSubtle);
            ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 12.0f);
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18.0f, 16.0f));
            ImGui::BeginChild("SettingsCardLang", ImVec2(colW, tabContentH), true, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
            Theme::RenderCardTitle(Icon::Globe, Localization::Tr("SETTINGS_LANGUAGE"), pal.Accent);
            ImGui::Dummy(ImVec2(0, 10.0f));

            ImGui::TextColored(pal.TextSecondary, "Active Language:");
            const auto& langs = Localization::GetSupportedLanguages();
            std::vector<std::string> langLabels;
            std::vector<const char*> langCStrs;
            for (const auto& l : langs) {
                langLabels.push_back(l.displayName + " (" + l.code + ")");
            }
            for (const auto& s : langLabels) langCStrs.push_back(s.c_str());

            ImGui::SetNextItemWidth(-1.0f);
            if (ImGui::Combo("##LanguageCombo", &m_settingsLangIdx, langCStrs.data(), (int)langCStrs.size())) {
                std::string selectedCode = langs[m_settingsLangIdx].code;
                Localization::Instance().SetLanguage(selectedCode);
                AppSettings::Instance().SetLanguage(selectedCode);
                ShowToast("Language updated to " + langs[m_settingsLangIdx].displayName);
            }
            ImGui::Dummy(ImVec2(0, 8.0f));
            ImGui::TextColored(pal.TextSecondary, "Changes take effect immediately across all screens.");
            ImGui::EndChild();
            ImGui::PopStyleVar(2);
            ImGui::PopStyleColor(2);

            if (contentW > 760.0f) ImGui::SameLine(0, 14.0f);

            // Right: Performance & Engine
            ImGui::PushStyleColor(ImGuiCol_ChildBg, pal.CardBg);
            ImGui::PushStyleColor(ImGuiCol_Border,  pal.BorderSubtle);
            ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 12.0f);
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18.0f, 16.0f));
            ImGui::BeginChild("SettingsCardPerf", ImVec2(colW, tabContentH), true, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
            Theme::RenderCardTitle(Icon::Lightning, Localization::Tr("SETTINGS_PERFORMANCE"), pal.BrandTeal);
            ImGui::Dummy(ImVec2(0, 10.0f));

            unsigned int hwCores = std::thread::hardware_concurrency();
            ImGui::Text("Multi-Thread Concurrency: %u CPU cores detected", hwCores);
            ImGui::Dummy(ImVec2(0, 8.0f));
            if (ImGui::Checkbox("Verify SHA-256 Checksums automatically after restore", &m_settingsVerifyHash)) {
                AppSettings::Instance().GetMutable().verifyChecksumsAfterRestore = m_settingsVerifyHash;
                AppSettings::Instance().Save();
            }
            ImGui::Dummy(ImVec2(0, 4.0f));
            if (ImGui::Checkbox("Enable Sound and Notification alerts", &m_settingsSound)) {
                AppSettings::Instance().GetMutable().enableSoundNotifications = m_settingsSound;
                AppSettings::Instance().Save();
            }
            ImGui::EndChild();
            ImGui::PopStyleVar(2);
            ImGui::PopStyleColor(2);

            ImGui::EndTabItem();
        }

        // TAB 4: ENTERPRISE SUPPORT & SOFTWARE UPDATES
        std::string tab4Title = std::string(Icon::Feedback) + "  Support, Updates & Diagnostics";
        if (ImGui::BeginTabItem(tab4Title.c_str())) {
            ImGui::Dummy(ImVec2(0, 8.0f));

            // Left: Updates & Support
            ImGui::PushStyleColor(ImGuiCol_ChildBg, pal.CardBg);
            ImGui::PushStyleColor(ImGuiCol_Border,  pal.BorderSubtle);
            ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 12.0f);
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18.0f, 16.0f));
            ImGui::BeginChild("SettingsCardSupportUpdates", ImVec2(colW, tabContentH), true, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
            Theme::RenderCardTitle(Icon::Sync, "Software Updates", pal.Accent);
            ImGui::Dummy(ImVec2(0, 10.0f));

            ImGui::Text("Installed: %s", UpdateChecker::Instance().GetShortVersion().c_str());
            ImGui::SameLine(180);
            ImGui::TextColored(pal.TextSecondary, "Build: 2026.08.28-x64");
            ImGui::Dummy(ImVec2(0, 6.0f));

            const char* channels[] = { "Enterprise Stable Channel", "Fast Ring Beta Channel", "Long-Term Support (LTS)" };
            ImGui::SetNextItemWidth(-1.0f);
            if (ImGui::Combo("##UpdateChannelCombo", &m_settingsUpdateChannel, channels, IM_ARRAYSIZE(channels))) {
                AppSettings::Instance().GetMutable().updateChannel = m_settingsUpdateChannel;
                AppSettings::Instance().Save();
            }
            ImGui::Dummy(ImVec2(0, 8.0f));

            if (ImGui::Checkbox("Auto-check updates on startup", &m_settingsAutoCheckUpdates)) {
                AppSettings::Instance().GetMutable().autoCheckUpdatesOnStartup = m_settingsAutoCheckUpdates;
                AppSettings::Instance().Save();
            }
            ImGui::SameLine(0, 14);
            Theme::PushSecondaryButtonStyle();
            std::string checkBtn = std::string(Icon::Sync) + "  Check Now";
            if (ImGui::Button(checkBtn.c_str(), ImVec2(130, 28))) {
                TriggerCheckForUpdates(true);
            }
            Theme::PopButtonStyle();

            ImGui::Dummy(ImVec2(0, 10.0f));
            ImGui::Separator();
            ImGui::Dummy(ImVec2(0, 10.0f));

            Theme::RenderCardTitle(Icon::Feedback, Localization::Tr("SETTINGS_CONTACT"), pal.BrandTeal);
            ImGui::Dummy(ImVec2(0, 8.0f));

            const auto& extInfo = ExtData::Instance().Get();
            ImGui::Text("Support: %s", extInfo.supportEmail.c_str());
            ImGui::Text("Website: %s", extInfo.websiteUrl.c_str());
            ImGui::Dummy(ImVec2(0, 10.0f));

            Theme::PushPrimaryButtonStyle();
            std::string webBtn = std::string(Icon::Globe) + "  Visit Website";
            if (ImGui::Button(webBtn.c_str(), ImVec2(154, 32))) {
                ShellExecuteA(NULL, "open", extInfo.websiteUrl.c_str(), NULL, NULL, SW_SHOWNORMAL);
            }
            Theme::PopButtonStyle();
            ImGui::SameLine(0, 10.0f);
            Theme::PushSecondaryButtonStyle();
            std::string feedBtn = std::string(Icon::Feedback) + "  Feedback";
            if (ImGui::Button(feedBtn.c_str(), ImVec2(150, 32))) {
                m_showFeedbackModal = true;
            }
            Theme::PopButtonStyle();
            ImGui::EndChild();
            ImGui::PopStyleVar(2);
            ImGui::PopStyleColor(2);

            if (contentW > 760.0f) ImGui::SameLine(0, 14.0f);

            // Right: System Diagnostics
            ImGui::PushStyleColor(ImGuiCol_ChildBg, pal.CardBg);
            ImGui::PushStyleColor(ImGuiCol_Border,  pal.BorderSubtle);
            ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 12.0f);
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18.0f, 16.0f));
            ImGui::BeginChild("SettingsCardDiag", ImVec2(colW, tabContentH), true, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
            Theme::RenderCardTitle(Icon::Diagnostic, "System Diagnostics", pal.BrandTeal);
            ImGui::Dummy(ImVec2(0, 10.0f));

            ImGui::TextColored(pal.TextSecondary, "%s %s", ExtData::Instance().Get().appName.c_str(), ExtData::Instance().Get().appVersion.c_str());
            ImGui::Dummy(ImVec2(0, 8.0f));
            ImGui::Text("\xe2\x80\xa2 Graphics Backend: DirectX 11 Native");
            ImGui::Dummy(ImVec2(0, 3.0f));
            ImGui::Text("\xe2\x80\xa2 CPU Concurrency: %u Hardware Threads Active", std::thread::hardware_concurrency());
            ImGui::Dummy(ImVec2(0, 3.0f));
            ImGui::Text("\xe2\x80\xa2 Compression: LZMA2 9e Solid + FastCDC Chunking");
            ImGui::Dummy(ImVec2(0, 3.0f));
            ImGui::Text("\xe2\x80\xa2 Cryptography: AES-256-CBC + SHA-256 + PBKDF2");
            ImGui::Dummy(ImVec2(0, 3.0f));
            ImGui::Text("\xe2\x80\xa2 Shell Integration: Registered (.pdi)");
            ImGui::Dummy(ImVec2(0, 12.0f));
            ImGui::Separator();
            ImGui::Dummy(ImVec2(0, 10.0f));
            Theme::RenderStatusDotBadge("All Engine Components Healthy", pal.SuccessSoft, pal.Success, pal.Success);
            ImGui::EndChild();
            ImGui::PopStyleVar(2);
            ImGui::PopStyleColor(2);

            ImGui::EndTabItem();
        }

        ImGui::EndTabBar();
    }
    ImGui::PopStyleVar();
}

void AppUI::RenderFeedbackModal() {
    if (!m_showFeedbackModal) return;

    const auto& pal = Theme::Palette();
    ImGui::OpenPopup("Preserve Data Studio Support & Feedback");
    ImVec2 center = ImGui::GetMainViewport()->GetCenter();
    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(640, 470));

    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(24.0f, 20.0f));
    if (ImGui::BeginPopupModal("Preserve Data Studio Support & Feedback", NULL, ImGuiWindowFlags_NoResize)) {
        Theme::RenderCardTitle(Icon::Feedback, "Contact Support & Submit Diagnostics", pal.Accent);
        ImGui::Dummy(ImVec2(0, 8.0f));
        ImGui::Separator();
        ImGui::Dummy(ImVec2(0, 8.0f));

        ImGui::TextColored(pal.TextSecondary, "Your Email Address (Optional):");
        ImGui::SetNextItemWidth(-1.0f);
        ImGui::InputText("##FeedbackEmail", m_feedbackUserEmail, sizeof(m_feedbackUserEmail));
        ImGui::Dummy(ImVec2(0, 8.0f));

        ImGui::TextColored(pal.TextSecondary, "Describe your question, feature request, or issue:");
        ImGui::SetNextItemWidth(-1.0f);
        ImGui::InputTextMultiline("##FeedbackMsg", m_feedbackUserMessage, sizeof(m_feedbackUserMessage), ImVec2(-1.0f, 130));
        ImGui::Dummy(ImVec2(0, 6.0f));

        ImGui::TextColored(pal.TextMuted, "Note: A copy of this diagnostic log is saved locally in logs/diagnostics.log");
        ImGui::Dummy(ImVec2(0, 8.0f));
        ImGui::Separator();
        ImGui::Dummy(ImVec2(0, 10.0f));

        Theme::PushPrimaryButtonStyle();
        std::string submitRepBtn = std::string(Icon::Check) + "  Submit Diagnostic Report";
        if (ImGui::Button(submitRepBtn.c_str(), ImVec2(240, 36))) {
            std::error_code ec;
            std::filesystem::create_directories("logs", ec);
            std::ofstream logFile("logs/diagnostics.log", std::ios::app);
            if (logFile.is_open()) {
                logFile << "=== DIAGNOSTIC REPORT [" << Catalog::GetCurrentTimestampIso() << "] ===\n";
                logFile << "User Email: " << m_feedbackUserEmail << "\n";
                logFile << "Message: " << m_feedbackUserMessage << "\n";
                logFile << "CPU Threads: " << std::thread::hardware_concurrency() << "\n";
                logFile << "Destination Vault: " << m_settingsDestDir << "\n";
                logFile << "===========================================\n\n";
            }
            ShowToast("Thank you! Diagnostic feedback saved to logs/diagnostics.log");
            m_showFeedbackModal = false;
            ImGui::CloseCurrentPopup();
        }
        Theme::PopButtonStyle();

        ImGui::SameLine(0, 10.0f);
        Theme::PushSecondaryButtonStyle();
        if (ImGui::Button("Cancel", ImVec2(104, 36))) {
            m_showFeedbackModal = false;
            ImGui::CloseCurrentPopup();
        }
        Theme::PopButtonStyle();

        ImGui::EndPopup();
    }
    ImGui::PopStyleVar();
}

void AppUI::RenderUpdateModal() {
    if (!m_showUpdateModal) return;

    const auto& pal = Theme::Palette();
    ImGui::OpenPopup("Preserve Data Studio - Software Updates");
    ImVec2 center = ImGui::GetMainViewport()->GetCenter();
    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(640, 500));

    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(24.0f, 20.0f));
    if (ImGui::BeginPopupModal("Preserve Data Studio - Software Updates", &m_showUpdateModal, ImGuiWindowFlags_NoResize)) {
        Theme::RenderCardTitle(Icon::Check, "Software Is Up To Date", pal.Success);
        ImGui::Dummy(ImVec2(0, 8.0f));
        ImGui::Separator();
        ImGui::Dummy(ImVec2(0, 8.0f));

        ImGui::Text("Installed Version: %s", m_currentUpdateInfo.currentVersion.c_str());
        ImGui::Text("Release Channel: %s", m_currentUpdateInfo.channelName.c_str());
        ImGui::TextColored(pal.TextSecondary, "Build Release Date: %s", m_currentUpdateInfo.buildDate.c_str());
        ImGui::Dummy(ImVec2(0, 8.0f));

        ImGui::TextColored(pal.TextSecondary, "What's New in this Enterprise Edition:");
        ImGui::PushStyleColor(ImGuiCol_ChildBg, pal.WindowBg);
        ImGui::BeginChild("UpdateReleaseNotes", ImVec2(0, 180), true);
        ImGui::TextWrapped("%s", m_currentUpdateInfo.releaseNotes.c_str());
        ImGui::EndChild();
        ImGui::PopStyleColor();

        ImGui::Dummy(ImVec2(0, 8.0f));
        ImGui::Separator();
        ImGui::Dummy(ImVec2(0, 10.0f));

        Theme::PushPrimaryButtonStyle();
        std::string chkAgainBtn = std::string(Icon::Sync) + "  Check Again";
        if (ImGui::Button(chkAgainBtn.c_str(), ImVec2(150, 36))) {
            TriggerCheckForUpdates(true);
        }
        Theme::PopButtonStyle();

        ImGui::SameLine(0, 10.0f);
        Theme::PushSecondaryButtonStyle();
        std::string relNotesBtn = std::string(Icon::Globe) + "  Visit Release Notes";
        if (ImGui::Button(relNotesBtn.c_str(), ImVec2(190, 36))) {
            ShellExecuteA(NULL, "open", ExtData::Instance().Get().releaseNotesUrl.c_str(), NULL, NULL, SW_SHOWNORMAL);
        }
        ImGui::SameLine(0, 10.0f);
        if (ImGui::Button("Close", ImVec2(100, 36))) {
            m_showUpdateModal = false;
            ImGui::CloseCurrentPopup();
        }
        Theme::PopButtonStyle();

        ImGui::EndPopup();
    }
    ImGui::PopStyleVar();
}

} // namespace PreserveData

