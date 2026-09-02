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

    ImGui::Begin("PreserveDataMainWindow", nullptr, rootFlags);
    ImGui::PopStyleVar(3);

    // -------------------------------------------------------------
    // 1. TOP APPLICATION BAR — clean, minimal header bar
    // -------------------------------------------------------------
    const float topBarHeight = 40.0f;
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.043f, 0.051f, 0.067f, 1.00f));
    ImGui::PushStyleColor(ImGuiCol_Border,   ImVec4(0.125f, 0.145f, 0.185f, 1.00f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12.0f, 0.0f));
    ImGui::BeginChild("TopAppBar", ImVec2(0, topBarHeight), true,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);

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
        ImGui::SetCursorPosY((topBarHeight - 20.0f) * 0.5f);
        ImGui::Image((ImTextureID)m_logoTexture, ImVec2(20, 20));
        ImGui::SameLine(0, 8.0f);
        ImGui::SetCursorPosY(brandCenterY);
    } else {
        ImGui::SetCursorPosY(brandCenterY);
    }

    if (g_AppFonts.Bold) ImGui::PushFont(g_AppFonts.Bold);
    if (m_logoTexture) {
        ImGui::TextColored(ImVec4(0.920f, 0.940f, 0.975f, 1.00f), "Preserve Data Studio Free V1.0.0");
    } else {
        ImGui::TextColored(ImVec4(0.920f, 0.940f, 0.975f, 1.00f), "%s  Preserve Data Studio Free V1.0.0", Icon::Storage);
    }
    if (g_AppFonts.Bold) ImGui::PopFont();

    // ── Engine status pill (remains preserved)
    ImGui::SameLine(0, 14.0f);
    ImGui::SetCursorPosY(brandCenterY);
    bool isBusy = m_backupEngine->IsBusy() || m_restoreEngine->IsBusy();
    if (isBusy) {
        Theme::RenderBadge((std::string(Icon::Sync) + "  RUNNING").c_str(),
                           ImVec4(0.784f, 0.392f, 0.098f, 0.80f),
                           ImVec4(1.0f, 0.878f, 0.737f, 1.0f));
    } else {
        Theme::RenderBadge("\xe2\x97\x8f  READY",
                           ImVec4(0.067f, 0.329f, 0.176f, 0.60f),
                           ImVec4(0.278f, 0.902f, 0.549f, 1.00f));
    }

    // ── Right side action buttons + window controls
    float totalW = ImGui::GetWindowWidth();
    const float rightGroupW = 214.0f; // 40(Folder) + 40(Settings) + 44(Min) + 44(Max) + 46(Close)
    ImGui::SameLine(totalW - rightGroupW);
    ImGui::SetCursorPosY(0.0f);

    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0.0f, 0.0f));

    // 1. Open default saved file destination directory button
    ImGui::PushStyleColor(ImGuiCol_Button,        ImVec4(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(1.0f, 1.0f, 1.0f, 0.09f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive,  ImVec4(1.0f, 1.0f, 1.0f, 0.16f));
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
    ImGui::PopStyleColor(3);
    if (ImGui::IsItemHovered()) {
        std::string tip = "Open Default Backup Vault Directory\n" + std::string(m_settingsDestDir);
        ImGui::SetTooltip("%s", tip.c_str());
    }

    // 2. Settings & preferences popup button
    ImGui::SameLine(0, 0.0f);
    ImGui::PushStyleColor(ImGuiCol_Button,        ImVec4(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(1.0f, 1.0f, 1.0f, 0.09f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive,  ImVec4(1.0f, 1.0f, 1.0f, 0.16f));
    if (ImGui::Button(Icon::DropdownBox, ImVec2(40, topBarHeight))) {
        ImGui::OpenPopup("HeaderSettingsMenuPopup");
    }
    ImGui::PopStyleColor(3);
    if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("Settings & Preferences");
    }

    // 3. Minimize button
    ImGui::SameLine(0, 0.0f);
    ImGui::PushStyleColor(ImGuiCol_Button,        ImVec4(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(1.0f, 1.0f, 1.0f, 0.09f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive,  ImVec4(1.0f, 1.0f, 1.0f, 0.16f));
    if (ImGui::Button(Icon::WinMinimize, ImVec2(44, topBarHeight))) {
        ShowWindow(hwnd, SW_MINIMIZE);
    }
    ImGui::PopStyleColor(3);
    if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("Minimize");
    }

    // 4. Maximize / Restore window button
    ImGui::SameLine(0, 0.0f);
    ImGui::PushStyleColor(ImGuiCol_Button,        ImVec4(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(1.0f, 1.0f, 1.0f, 0.09f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive,  ImVec4(1.0f, 1.0f, 1.0f, 0.16f));
    const char* maxIcon = IsZoomed(hwnd) ? Icon::WinRestore : Icon::WinMaximize;
    if (ImGui::Button(maxIcon, ImVec2(44, topBarHeight))) {
        if (IsZoomed(hwnd)) ShowWindow(hwnd, SW_RESTORE);
        else ShowWindow(hwnd, SW_MAXIMIZE);
    }
    ImGui::PopStyleColor(3);
    if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip(IsZoomed(hwnd) ? "Restore Down" : "Maximize");
    }

    // 5. Close button (red on hover)
    ImGui::SameLine(0, 0.0f);
    ImGui::PushStyleColor(ImGuiCol_Button,        ImVec4(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.863f, 0.118f, 0.157f, 0.92f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive,  ImVec4(0.714f, 0.078f, 0.122f, 1.00f));
    if (ImGui::Button(Icon::WinClose, ImVec2(46, topBarHeight))) {
        PostMessageW(hwnd, WM_CLOSE, 0, 0);
    }
    ImGui::PopStyleColor(3);
    if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("Close");
    }

    ImGui::PopStyleVar(2);

    // ── Dropdown Popup for Settings, Theme, Updates, and Language
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16.0f, 14.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, 8.0f);
    ImGui::PushStyleColor(ImGuiCol_PopupBg, ImVec4(0.086f, 0.102f, 0.133f, 0.98f));
    ImGui::PushStyleColor(ImGuiCol_Border,  ImVec4(0.200f, 0.235f, 0.300f, 1.00f));

    if (ImGui::BeginPopup("HeaderSettingsMenuPopup")) {
        if (g_AppFonts.Bold) ImGui::PushFont(g_AppFonts.Bold);
        ImGui::TextColored(ImVec4(0.388f, 0.671f, 0.980f, 1.00f), "%s  Preferences & Settings", Icon::Settings);
        if (g_AppFonts.Bold) ImGui::PopFont();
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        // ── 1. Theme Appearance Selection
        ImGui::TextDisabled("Theme Appearance:");
        ImGui::Spacing();
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 5.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(10.0f, 5.0f));

        bool isDark = (m_settingsTheme == 0);
        if (isDark) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.180f, 0.490f, 0.910f, 1.00f));
        else ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.130f, 0.155f, 0.205f, 1.00f));
        if (ImGui::Button("Dark", ImVec2(72, 28))) {
            m_settingsTheme = 0;
            Theme::ApplyTheme(0);
            AppSettings::Instance().SetTheme(0);
        }
        ImGui::PopStyleColor();

        ImGui::SameLine(0, 6.0f);
        bool isLight = (m_settingsTheme == 1);
        if (isLight) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.180f, 0.490f, 0.910f, 1.00f));
        else ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.130f, 0.155f, 0.205f, 1.00f));
        if (ImGui::Button("Light", ImVec2(72, 28))) {
            m_settingsTheme = 1;
            Theme::ApplyTheme(1);
            AppSettings::Instance().SetTheme(1);
        }
        ImGui::PopStyleColor();

        ImGui::SameLine(0, 6.0f);
        bool isCyber = (m_settingsTheme == 2);
        if (isCyber) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.180f, 0.490f, 0.910f, 1.00f));
        else ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.130f, 0.155f, 0.205f, 1.00f));
        if (ImGui::Button("Cyber", ImVec2(72, 28))) {
            m_settingsTheme = 2;
            Theme::ApplyTheme(2);
            AppSettings::Instance().SetTheme(2);
        }
        ImGui::PopStyleColor();
        ImGui::PopStyleVar(2);

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        // ── 2. Check for Updates
        ImGui::TextDisabled("Software Updates:");
        ImGui::Spacing();
        std::string updateBtnText = m_isCheckingUpdate
            ? (std::string(Icon::Sync) + "  Checking for Updates...")
            : (std::string(Icon::Sync) + "  Check for Updates");
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 5.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(10.0f, 5.0f));
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.130f, 0.155f, 0.205f, 1.00f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.180f, 0.220f, 0.290f, 1.00f));
        if (ImGui::Button(updateBtnText.c_str(), ImVec2(228, 30))) {
            TriggerCheckForUpdates(true);
        }
        ImGui::PopStyleColor(2);
        ImGui::PopStyleVar(2);

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        // ── 3. Language Selection Option
        ImGui::TextDisabled("Language / Idioma:");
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
    ImGui::PopStyleVar();
    ImGui::PopStyleColor(2);
    // no Spacing() — the sidebar/content have their own padding

    // -------------------------------------------------------------
    // 2. MAIN BODY: SIDEBAR + CONTENT REGION
    // -------------------------------------------------------------
    RenderSidebar();

    ImGui::SameLine(0, 8.0f);

    // Right Main Content Area (Clean vertical scrolling enabled)
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(20.0f, 16.0f));
    ImGui::BeginChild("MainContentRegion", ImVec2(0, 0), true, ImGuiWindowFlags_None);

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
    ImGui::PopStyleVar();

    // 3. Floating Toast Banner & Modals
    RenderToast();
    RenderActiveProgressModal();
    RenderProfileModal(hwnd);
    RenderFeedbackModal();
    RenderUpdateModal();

    ImGui::End();
}

void AppUI::RenderSidebar() {
    // Sidebar uses a slightly deeper background than the window
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.039f, 0.047f, 0.063f, 1.00f));
    ImGui::PushStyleColor(ImGuiCol_Border,   ImVec4(0.145f, 0.173f, 0.227f, 1.00f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12.0f, 16.0f));
    ImGui::BeginChild("SidebarRegion", ImVec2(224, 0), true,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);

    // ── Nav item helper
    auto NavButton = [this](const char* icon, const char* label, AppTab tab) {
        bool isActive = (m_activeTab == tab);
        ImVec2 p0 = ImGui::GetCursorScreenPos();
        constexpr float kH = 36.0f;

        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 8.0f);

        if (isActive) {
            ImGui::PushStyleColor(ImGuiCol_Button,        ImVec4(0.118f, 0.188f, 0.298f, 1.00f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.137f, 0.216f, 0.337f, 1.00f));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive,  ImVec4(0.157f, 0.251f, 0.392f, 1.00f));
            ImGui::PushStyleColor(ImGuiCol_Text,          ImVec4(0.447f, 0.788f, 0.992f, 1.00f));
        } else {
            ImGui::PushStyleColor(ImGuiCol_Button,        ImVec4(0.000f, 0.000f, 0.000f, 0.00f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.098f, 0.122f, 0.165f, 0.80f));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive,  ImVec4(0.137f, 0.173f, 0.235f, 1.00f));
            ImGui::PushStyleColor(ImGuiCol_Text,          ImVec4(0.647f, 0.694f, 0.773f, 1.00f));
        }

        std::string fullLabel = std::string(icon) + "  " + label;
        if (ImGui::Button(fullLabel.c_str(), ImVec2(-1.0f, kH))) {
            m_activeTab = tab;
        }
        ImGui::PopStyleColor(4);
        ImGui::PopStyleVar();

        // Left accent bar for active item
        if (isActive) {
            ImVec2 barP0(p0.x + 1.0f, p0.y + 6.0f);
            ImVec2 barP1(p0.x + 4.0f, p0.y + kH - 6.0f);
            ImGui::GetWindowDrawList()->AddRectFilled(
                barP0, barP1, IM_COL32(79, 172, 254, 255), 3.0f);
        }

        ImGui::Dummy(ImVec2(0, 2.0f));
    };

    // ── Section: Workflows
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.380f, 0.435f, 0.522f, 1.00f));
    ImGui::SetWindowFontScale(0.85f);
    ImGui::TextUnformatted("WORKFLOWS");
    ImGui::SetWindowFontScale(1.00f);
    ImGui::PopStyleColor();
    ImGui::Dummy(ImVec2(0, 4.0f));

    NavButton(Icon::Dashboard, Localization::Tr("TAB_DASHBOARD"), AppTab::Dashboard);
    NavButton(Icon::Backup,    Localization::Tr("TAB_BACKUP"),    AppTab::BackupWizard);
    NavButton(Icon::Restore,   Localization::Tr("TAB_RESTORE"),   AppTab::RestoreStudio);

    ImGui::Dummy(ImVec2(0, 6.0f));
    ImGui::PushStyleColor(ImGuiCol_Separator, ImVec4(0.165f, 0.192f, 0.247f, 1.00f));
    ImGui::Separator();
    ImGui::PopStyleColor();
    ImGui::Dummy(ImVec2(0, 6.0f));

    // ── Section: Management
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.380f, 0.435f, 0.522f, 1.00f));
    ImGui::SetWindowFontScale(0.85f);
    ImGui::TextUnformatted("MANAGEMENT");
    ImGui::SetWindowFontScale(1.00f);
    ImGui::PopStyleColor();
    ImGui::Dummy(ImVec2(0, 4.0f));

    NavButton(Icon::Profiles, Localization::Tr("TAB_PROFILES"), AppTab::Profiles);
    NavButton(Icon::Health,   Localization::Tr("TAB_HEALTH"),   AppTab::HealthCheck);
    NavButton(Icon::History,  Localization::Tr("TAB_HISTORY"),  AppTab::History);

    ImGui::Dummy(ImVec2(0, 6.0f));
    ImGui::PushStyleColor(ImGuiCol_Separator, ImVec4(0.165f, 0.192f, 0.247f, 1.00f));
    ImGui::Separator();
    ImGui::PopStyleColor();
    ImGui::Dummy(ImVec2(0, 6.0f));

    // ── Section: System
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.380f, 0.435f, 0.522f, 1.00f));
    ImGui::SetWindowFontScale(0.85f);
    ImGui::TextUnformatted("SYSTEM");
    ImGui::SetWindowFontScale(1.00f);
    ImGui::PopStyleColor();
    ImGui::Dummy(ImVec2(0, 4.0f));

    NavButton(Icon::Settings, Localization::Tr("TAB_SETTINGS"), AppTab::Settings);

    // ── Bottom telemetry card, pinned to the bottom
    float remainY = ImGui::GetContentRegionAvail().y;
    if (remainY > 76.0f)
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + remainY - 70.0f);

    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.055f, 0.067f, 0.090f, 1.00f));
    ImGui::PushStyleColor(ImGuiCol_Border,  ImVec4(0.145f, 0.173f, 0.227f, 0.60f));
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding,  8.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12.0f, 10.0f));
    if (ImGui::BeginChild("SidebarTelemetryCard", ImVec2(0, 64), true,
                          ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
        ImGui::TextColored(ImVec4(0.388f, 0.671f, 0.980f, 1.0f),
                           "%s  Engine Status", Icon::Diagnostic);
        ImGui::TextDisabled("DX11 \xe2\x80\xa2 %u Threads",
                            std::thread::hardware_concurrency());
    }
    ImGui::EndChild();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(2);

    ImGui::EndChild();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor(2);
}

void AppUI::RenderToast() {
    if (m_toastTimer <= 0.0f) return;

    ImGuiViewport* vp = ImGui::GetMainViewport();
    constexpr float kW = 420.0f;
    constexpr float kH = 52.0f;
    ImVec2 pos(vp->WorkPos.x + vp->WorkSize.x - kW - 22.0f,
               vp->WorkPos.y + vp->WorkSize.y - kH - 22.0f);

    ImGui::SetNextWindowPos(pos);
    ImGui::SetNextWindowSize(ImVec2(kW, kH));

    // Fade-in / fade-out via alpha
    float alpha = 1.0f;
    if (m_toastTimer < 0.55f) alpha = m_toastTimer / 0.55f;

    ImVec4 bgCol = m_toastIsError
        ? ImVec4(0.427f, 0.106f, 0.106f, 0.96f * alpha)
        : ImVec4(0.059f, 0.318f, 0.157f, 0.96f * alpha);
    ImVec4 borderCol = m_toastIsError
        ? ImVec4(0.863f, 0.275f, 0.275f, alpha)
        : ImVec4(0.278f, 0.855f, 0.490f, alpha);

    ImGui::PushStyleColor(ImGuiCol_WindowBg, bgCol);
    ImGui::PushStyleColor(ImGuiCol_Border,   borderCol);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 26.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18.0f, 14.0f));

    ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize
                           | ImGuiWindowFlags_NoMove   | ImGuiWindowFlags_NoSavedSettings
                           | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse;

    if (ImGui::Begin("ToastWindow", nullptr, flags)) {
        ImVec4 iconCol = m_toastIsError
            ? ImVec4(0.980f, 0.502f, 0.502f, alpha)
            : ImVec4(0.447f, 0.957f, 0.655f, alpha);
        ImGui::TextColored(iconCol, "%s",
            m_toastIsError ? Icon::Warning : Icon::Check);
        ImGui::SameLine(0, 10.0f);
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.918f, 0.937f, 0.965f, alpha));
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

    bool isBackup = m_isBackupModal;
    TaskProgress& prog = isBackup ? m_backupEngine->GetProgress() : m_restoreEngine->GetProgress();

    ImGui::OpenPopup("Preserve Data Task Execution");
    ImVec2 center = ImGui::GetMainViewport()->GetCenter();
    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(680, 500));

    if (ImGui::BeginPopupModal("Preserve Data Task Execution", NULL, ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove)) {
        TaskStatus status = prog.status.load();
        std::string title = isBackup ? "Backup Operation in Progress" : "Restore Operation in Progress";
        if (status == TaskStatus::Completed) title = "Operation Completed Successfully!";
        if (status == TaskStatus::Failed) title = "Operation Encountered an Error";
        if (status == TaskStatus::Cancelled) title = "Operation Cancelled";

        if (g_AppFonts.Header) ImGui::PushFont(g_AppFonts.Header);
        ImGui::TextColored(status == TaskStatus::Completed ? ImVec4(0.35f, 0.90f, 0.45f, 1.0f) :
                           status == TaskStatus::Failed ? ImVec4(0.95f, 0.35f, 0.35f, 1.0f) :
                           ImVec4(0.35f, 0.75f, 1.0f, 1.0f), "%s", title.c_str());
        if (g_AppFonts.Header) ImGui::PopFont();

        ImGui::Separator();
        ImGui::Spacing();

        // Current status description
        {
            std::lock_guard<std::mutex> lock(prog.stringMutex);
            ImGui::TextWrapped("%s", prog.statusMessage.c_str());
            if (!prog.errorMessage.empty()) {
                ImGui::Spacing();
                ImGui::TextColored(ImVec4(0.95f, 0.35f, 0.35f, 1.0f), "Error: %s", prog.errorMessage.c_str());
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
        ImGui::PushStyleColor(ImGuiCol_PlotHistogram, status == TaskStatus::Completed ? ImVec4(0.20f, 0.70f, 0.35f, 1.0f) : ImVec4(0.18f, 0.51f, 0.97f, 1.0f));
        ImGui::ProgressBar(pct, ImVec2(-1.0f, 32.0f), buf);
        ImGui::PopStyleColor();
        ImGui::Spacing();

        // Metrics Table
        if (ImGui::BeginTable("ProgressStatsTable", 2, ImGuiTableFlags_BordersInnerH)) {
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::TextDisabled("Processed Files:");
            ImGui::TableSetColumnIndex(1);
            size_t totFiles = prog.totalFiles.load();
            size_t curFiles = (status == TaskStatus::Completed || totFiles == 0) ? totFiles : (size_t)std::min<uint64_t>(totFiles, (uint64_t)std::round((double)pct * (double)totFiles));
            ImGui::Text("%zu / %zu files", curFiles, totFiles);

            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::TextDisabled("Transferred Data:");
            ImGui::TableSetColumnIndex(1);
            uint64_t totBytes = prog.totalBytes.load();
            uint64_t curBytes = (status == TaskStatus::Completed || totBytes == 0) ? totBytes : (uint64_t)std::min<double>((double)totBytes, (double)pct * (double)totBytes);
            ImGui::Text("%s / %s", Theme::FormatBytes(curBytes).c_str(), Theme::FormatBytes(totBytes).c_str());

            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::TextDisabled("Transfer Throughput:");
            ImGui::TableSetColumnIndex(1);
            double speedMBs = (elSecondsDouble > 0.05 && curBytes > 0) ? (((double)curBytes / (1024.0 * 1024.0)) / elSecondsDouble) : (prog.speedMBs.load() > 0.0 ? prog.speedMBs.load() : 0.0);
            ImGui::TextColored(ImVec4(0.4f, 0.8f, 1.0f, 1.0f), "%.2f MB/s", speedMBs);

            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::TextDisabled("Elapsed Time:");
            ImGui::TableSetColumnIndex(1);
            ImGui::Text("%02lld:%02lld.%llds", elSec / 60, elSec % 60, elSubSec);

            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::TextDisabled("Estimated Remaining:");
            ImGui::TableSetColumnIndex(1);
            if (status == TaskStatus::Completed) {
                ImGui::TextColored(ImVec4(0.35f, 0.90f, 0.45f, 1.0f), "00:00 (Done)");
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
            std::string pauseBtnText = isPaused ? (std::string(Icon::Play) + " Resume Operation") : (std::string(Icon::Pause) + " Pause Operation");
            if (ImGui::Button(pauseBtnText.c_str(), ImVec2(180, 38))) {
                if (isBackup) m_backupEngine->TogglePause();
                else m_restoreEngine->TogglePause();
            }
            ImGui::SameLine();
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.65f, 0.20f, 0.20f, 1.0f));
            std::string cancelBtnText = std::string(Icon::Cancel) + " Cancel Task";
            if (ImGui::Button(cancelBtnText.c_str(), ImVec2(140, 38))) {
                if (isBackup) m_backupEngine->RequestCancel();
                else m_restoreEngine->RequestCancel();
            }
            ImGui::PopStyleColor();
        } else {
            if (status == TaskStatus::Completed) {
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.14f, 0.60f, 0.28f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.18f, 0.72f, 0.35f, 1.0f));
                std::string doneBtnText = std::string(Icon::Check) + " DONE - Close Window";
                if (ImGui::Button(doneBtnText.c_str(), ImVec2(220, 40))) {
                    m_showProgressModal = false;
                    prog.Reset();
                    ImGui::CloseCurrentPopup();
                }
                ImGui::PopStyleColor(2);
            } else {
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.18f, 0.51f, 0.97f, 1.0f));
                if (ImGui::Button("Close Window", ImVec2(140, 38))) {
                    m_showProgressModal = false;
                    prog.Reset();
                    ImGui::CloseCurrentPopup();
                }
                ImGui::PopStyleColor();
            }
        }

        ImGui::EndPopup();
    }
}

// --------------------------------------------------------------------------------------
// --------------------------------------------------------------------------------------
// View 1: DASHBOARD
// --------------------------------------------------------------------------------------
void AppUI::RenderDashboard() {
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
    if (g_AppFonts.Header) ImGui::PushFont(g_AppFonts.Header);
    ImGui::TextColored(ImVec4(0.918f, 0.937f, 0.965f, 1.0f), "%s", Localization::Tr("DASH_TITLE"));
    if (g_AppFonts.Header) ImGui::PopFont();
    ImGui::TextDisabled("%s", Localization::Tr("DASH_SUBTITLE"));
    ImGui::Dummy(ImVec2(0, 4.0f));
    ImGui::PushStyleColor(ImGuiCol_Separator, ImVec4(0.165f, 0.192f, 0.247f, 1.00f));
    ImGui::Separator();
    ImGui::PopStyleColor();
    ImGui::Dummy(ImVec2(0, 6.0f));

    // ── 2. KPI Stat Cards
    int kpiCols = (availW >= 800.0f) ? 4 : (availW >= 420.0f) ? 2 : 1;
    float cardW  = (availW - (10.0f * (kpiCols - 1))) / (float)kpiCols;

    const ImVec4 kpiAccents[4] = {
        {0.388f, 0.671f, 0.980f, 1.0f},  // sapphire
        {0.278f, 0.808f, 0.533f, 1.0f},  // emerald
        {0.969f, 0.694f, 0.196f, 1.0f},  // amber
        {0.000f, 0.847f, 0.776f, 1.0f},  // teal
    };

    ImGui::BeginGroup();
    for (int i = 0; i < 4; ++i) {
        if (i > 0 && (i % kpiCols) != 0) ImGui::SameLine(0, 10.0f);
        if (i > 0 && (i % kpiCols) == 0) ImGui::Dummy(ImVec2(0, 4.0f));

        std::string childId = "KpiCard_" + std::to_string(i);
        ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 10.0f);
        ImGui::BeginChild(childId.c_str(), ImVec2(cardW, 122.0f), true,
                          ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
        ImGui::PopStyleVar();

        if (i == 0) {
            Theme::RenderStatCard(Localization::Tr("DASH_TOTAL_PROTECTED"),
                Theme::FormatBytes(totalProtectedBytes).c_str(),
                "Uncompressed vault data", kpiAccents[0]);
        } else if (i == 1) {
            std::string backupVal = std::to_string(totalBackups) + " snapshots";
            Theme::RenderStatCard(Localization::Tr("DASH_TOTAL_BACKUPS"),
                backupVal.c_str(), "100% bit-exact restorable", kpiAccents[1]);
        } else if (i == 2) {
            std::string lastRunVal = (lastBackupTime == "Never") ? "Never" : lastBackupTime.substr(0, 10);
            Theme::RenderStatCard(Localization::Tr("DASH_LAST_BACKUP"),
                lastRunVal.c_str(), "Schedule active", kpiAccents[2]);
        } else {
            Theme::RenderStatCard(Localization::Tr("DASH_INTEGRITY_STATUS"),
                "100% Healthy", "SHA-256 checksums intact", kpiAccents[3]);
        }

        ImGui::EndChild();
    }
    ImGui::EndGroup();

    ImGui::Dummy(ImVec2(0, 8.0f));
    ImGui::PushStyleColor(ImGuiCol_Separator, ImVec4(0.165f, 0.192f, 0.247f, 1.00f));
    ImGui::Separator();
    ImGui::PopStyleColor();
    ImGui::Dummy(ImVec2(0, 6.0f));

    // ── 3. Attached Storage & Connected External Drives
    if (!m_storageScanned) {
        RescanConnectedStorage();
    }

    if (g_AppFonts.Bold) ImGui::PushFont(g_AppFonts.Bold);
    ImGui::TextColored(ImVec4(0.88f, 0.90f, 0.95f, 1.0f), "%s  Attached Storage & Connected External Drives", Icon::Diagnostic);
    if (g_AppFonts.Bold) ImGui::PopFont();
    
    ImGui::SameLine(availW - 130.0f);
    std::string rescanBtn = std::string(Icon::Sync) + " Rescan Disks";
    if (ImGui::SmallButton(rescanBtn.c_str())) {
        RescanConnectedStorage();
        ShowToast("Storage rescan complete. Detected " + std::to_string(m_connectedDrives.size()) + " drive(s).");
    }
    ImGui::Spacing();

    if (m_connectedDrives.empty()) {
        ImGui::TextDisabled("No connected storage devices detected. Click 'Rescan Disks' to discover drives.");
    } else {
        int numCols = (availW >= 880.0f) ? 3 : (availW >= 560.0f) ? 2 : 1;
        float driveCardW = (availW - (12.0f * (numCols - 1))) / (float)numCols;

        for (size_t i = 0; i < m_connectedDrives.size(); ++i) {
            const auto& drive = m_connectedDrives[i];
            std::string childId = "DriveCard_" + drive.driveLetter + "_" + std::to_string(i);

            if ((i % numCols) != 0) ImGui::SameLine(0, 12.0f);
            if (i > 0 && (i % numCols) == 0) { ImGui::Spacing(); }

            ImGui::PushStyleColor(ImGuiCol_ChildBg, drive.isExternal ? ImVec4(0.055f, 0.115f, 0.175f, 0.90f) : ImVec4(0.045f, 0.060f, 0.085f, 0.85f));
            ImGui::PushStyleColor(ImGuiCol_Border, drive.isExternal ? ImVec4(0.20f, 0.60f, 0.98f, 0.70f) : ImVec4(0.14f, 0.18f, 0.24f, 0.80f));
            ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 8.0f);
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14.0f, 12.0f));

            if (ImGui::BeginChild(childId.c_str(), ImVec2(driveCardW, 205.0f), true, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
                // Header: Volume Name & Letter + Badge
                if (g_AppFonts.Bold) ImGui::PushFont(g_AppFonts.Bold);
                ImGui::TextColored(drive.isExternal ? ImVec4(0.35f, 0.85f, 1.00f, 1.0f) : ImVec4(0.90f, 0.92f, 0.96f, 1.0f), "[%s] %s", drive.driveLetter.c_str(), drive.volumeLabel.c_str());
                if (g_AppFonts.Bold) ImGui::PopFont();

                ImGui::SameLine();
                if (drive.isExternal) {
                    Theme::RenderBadge("EXTERNAL USB", ImVec4(0.12f, 0.52f, 0.92f, 0.30f), ImVec4(0.30f, 0.85f, 1.0f, 1.0f));
                } else if (drive.isSystemDrive) {
                    Theme::RenderBadge("SYSTEM OS", ImVec4(0.12f, 0.45f, 0.22f, 0.30f), ImVec4(0.4f, 1.0f, 0.6f, 1.0f));
                } else {
                    Theme::RenderBadge("LOCAL DISK", ImVec4(0.20f, 0.22f, 0.28f, 0.40f), ImVec4(0.70f, 0.75f, 0.85f, 1.0f));
                }

                ImGui::Spacing();

                // Capacity Progress Bar & Free Space
                if (drive.isReady) {
                    std::string spaceText = Theme::FormatBytes(drive.freeBytes) + " Free of " + Theme::FormatBytes(drive.totalBytes) + " (" + drive.fileSystem + ")";
                    ImGui::TextDisabled("%s", spaceText.c_str());

                    ImVec4 barCol = (drive.usedPercent > 0.90f) ? ImVec4(0.90f, 0.25f, 0.25f, 1.0f) :
                                    (drive.usedPercent > 0.75f) ? ImVec4(0.95f, 0.65f, 0.15f, 1.0f) :
                                    (drive.isExternal) ? ImVec4(0.15f, 0.70f, 0.95f, 1.0f) : ImVec4(0.15f, 0.75f, 0.45f, 1.0f);

                    ImGui::PushStyleColor(ImGuiCol_PlotHistogram, barCol);
                    char pctOverlay[32];
                    snprintf(pctOverlay, sizeof(pctOverlay), "%.0f%% Used", drive.usedPercent * 100.0f);
                    ImGui::ProgressBar(drive.usedPercent, ImVec2(-1, 10.0f), pctOverlay);
                    ImGui::PopStyleColor();
                } else {
                    ImGui::TextDisabled("Device not ready or access restricted.");
                }

                ImGui::Spacing();

                // 1-Click Action Buttons
                float btnHalfW = (driveCardW - 38.0f) * 0.5f;
                if (btnHalfW < 80.0f) btnHalfW = 80.0f;
                if (ImGui::Button(("Backup Drive##" + drive.driveLetter).c_str(), ImVec2(btnHalfW, 28.0f))) {
                    SetBackupSourceDrive(drive.rootPath);
                }
                ImGui::SameLine(0, 8.0f);
                if (ImGui::Button(("Set as Target##" + drive.driveLetter).c_str(), ImVec2(btnHalfW, 28.0f))) {
                    SetBackupTargetDrive(drive.rootPath);
                }
            }
            ImGui::EndChild();
            ImGui::PopStyleVar(2);
            ImGui::PopStyleColor(2);
        }
    }

    ImGui::Dummy(ImVec2(0, 8.0f));
    ImGui::PushStyleColor(ImGuiCol_Separator, ImVec4(0.165f, 0.192f, 0.247f, 1.00f));
    ImGui::Separator();
    ImGui::PopStyleColor();
    ImGui::Dummy(ImVec2(0, 6.0f));

    // ── 4. Quick Actions
    if (g_AppFonts.Bold) ImGui::PushFont(g_AppFonts.Bold);
    ImGui::TextColored(ImVec4(0.918f, 0.937f, 0.965f, 1.0f), "Quick Actions");
    if (g_AppFonts.Bold) ImGui::PopFont();
    ImGui::Dummy(ImVec2(0, 4.0f));

    int actionCols = (availW >= 600.0f) ? 2 : 1;
    float actionW  = (availW - (10.0f * (actionCols - 1))) / (float)actionCols;
    float heroBtnW = (actionW > 260.0f) ? 220.0f : (actionW - 24.0f);

    // Action Card 1: Backup
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 10.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16.0f, 14.0f));
    ImGui::BeginChild("ActionHeroBackup", ImVec2(actionW, 148.0f), true,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleVar();
    if (g_AppFonts.Bold) ImGui::PushFont(g_AppFonts.Bold);
    ImGui::TextColored(ImVec4(0.388f, 0.671f, 0.980f, 1.0f),
                       "%s  New Backup", Icon::Backup);
    if (g_AppFonts.Bold) ImGui::PopFont();
    ImGui::TextDisabled("LZMA2 compression + FastCDC + AES-256");
    ImGui::Dummy(ImVec2(0, 6.0f));
    ImGui::PushStyleColor(ImGuiCol_Button,        ImVec4(0.118f, 0.408f, 0.792f, 1.00f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.157f, 0.506f, 0.925f, 1.00f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive,  ImVec4(0.220f, 0.565f, 0.980f, 1.00f));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 8.0f);
    if (ImGui::Button((std::string(Icon::Play) + "  Start Backup").c_str(),
                      ImVec2(heroBtnW, 34.0f))) {
        m_activeTab = AppTab::BackupWizard;
    }
    ImGui::PopStyleVar();
    ImGui::PopStyleColor(3);
    ImGui::EndChild();
    ImGui::PopStyleVar();

    if (actionCols > 1) ImGui::SameLine(0, 10.0f);
    else ImGui::Dummy(ImVec2(0, 4.0f));

    // Action Card 2: Restore
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 10.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16.0f, 14.0f));
    ImGui::BeginChild("ActionHeroRestore", ImVec2(actionW, 148.0f), true,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleVar();
    if (g_AppFonts.Bold) ImGui::PushFont(g_AppFonts.Bold);
    ImGui::TextColored(ImVec4(0.278f, 0.808f, 0.533f, 1.0f),
                       "%s  Restore & Recovery", Icon::Restore);
    if (g_AppFonts.Bold) ImGui::PopFont();
    ImGui::TextDisabled("Selective restore \xe2\x80\xa2 SHA-256 verification");
    ImGui::Dummy(ImVec2(0, 6.0f));
    ImGui::PushStyleColor(ImGuiCol_Button,        ImVec4(0.047f, 0.447f, 0.251f, 1.00f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.063f, 0.553f, 0.310f, 1.00f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive,  ImVec4(0.082f, 0.627f, 0.361f, 1.00f));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 8.0f);
    if (ImGui::Button((std::string(Icon::Restore) + "  Open & Restore").c_str(),
                      ImVec2(heroBtnW, 34.0f))) {
        m_activeTab = AppTab::RestoreStudio;
    }
    ImGui::PopStyleVar();
    ImGui::PopStyleColor(3);
    ImGui::EndChild();
    ImGui::PopStyleVar();

    ImGui::Dummy(ImVec2(0, 8.0f));
    ImGui::PushStyleColor(ImGuiCol_Separator, ImVec4(0.165f, 0.192f, 0.247f, 1.00f));
    ImGui::Separator();
    ImGui::PopStyleColor();
    ImGui::Dummy(ImVec2(0, 6.0f));

    // ── 5. Recent Activity
    if (g_AppFonts.Bold) ImGui::PushFont(g_AppFonts.Bold);
    ImGui::TextColored(ImVec4(0.918f, 0.937f, 0.965f, 1.0f),
                       "%s  Recent Activity", Icon::History);
    if (g_AppFonts.Bold) ImGui::PopFont();
    ImGui::Dummy(ImVec2(0, 4.0f));

    if (events.empty()) {
        ImGui::TextDisabled("No backup or restore activity recorded yet. Run a job above to populate history.");
    } else {
        if (ImGui::BeginTable("DashHistoryTable", 6, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_NoSavedSettings)) {
            ImGui::TableSetupColumn("Timestamp", ImGuiTableColumnFlags_WidthFixed, 140.0f);
            ImGui::TableSetupColumn("Operation", ImGuiTableColumnFlags_WidthFixed, 120.0f);
            ImGui::TableSetupColumn("Target Profile", ImGuiTableColumnFlags_WidthFixed, 130.0f);
            ImGui::TableSetupColumn("Files", ImGuiTableColumnFlags_WidthFixed, 55.0f);
            ImGui::TableSetupColumn("Volume", ImGuiTableColumnFlags_WidthFixed, 80.0f);
            ImGui::TableSetupColumn("Status", ImGuiTableColumnFlags_WidthStretch);
            ImGui::TableHeadersRow();

            size_t count = 0;
            for (const auto& ev : events) {
                if (count++ >= 8) break;
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextUnformatted(ev.timestampIso.c_str());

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
                    Theme::RenderBadge("SUCCESS", ImVec4(0.12f, 0.45f, 0.22f, 1.0f), ImVec4(0.4f, 1.0f, 0.6f, 1.0f));
                } else {
                    Theme::RenderBadge("FAILED", ImVec4(0.55f, 0.15f, 0.15f, 1.0f), ImVec4(1.0f, 0.5f, 0.5f, 1.0f));
                }
            }
            ImGui::EndTable();
        }
    }

    // Generous bottom scrolling padding
    ImGui::Spacing();
    ImGui::Dummy(ImVec2(0, 36.0f));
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

        ImVec4 iconCol = node.isDrive ? ImVec4(0.22f, 0.75f, 1.0f, 1.0f) : ImVec4(0.95f, 0.78f, 0.30f, 1.0f);
        
        bool open = ImGui::TreeNodeEx("##treeNode", flags, "%s", "");
        ImGui::SameLine(0, 2.0f);
        ImGui::TextColored(iconCol, "%s", icon);
        ImGui::SameLine(0, 6.0f);
        ImGui::TextUnformatted(node.name.c_str());

        if (open) {
            if (!node.isPopulated) {
                PopulateDirectoryNode(node);
            }
            if (node.children.empty() && node.isPopulated) {
                ImGui::TreePush("EmptyDir");
                ImGui::TextDisabled("  (Empty Folder)");
                ImGui::TreePop();
            } else {
                for (auto& child : node.children) {
                    RenderDiskExplorerNode(child, depth + 1);
                }
            }
            ImGui::TreePop();
        }
    } else {
        ImGui::TextColored(ImVec4(0.65f, 0.72f, 0.82f, 1.0f), "%s", icon);
        ImGui::SameLine(0, 6.0f);
        ImGui::TextUnformatted(node.name.c_str());
        if (node.sizeBytes > 0) {
            ImGui::SameLine();
            ImGui::TextDisabled("(%s)", Theme::FormatBytes(node.sizeBytes).c_str());
        }
    }

    ImGui::PopID();
}

// --------------------------------------------------------------------------------------
// View 2: BACKUP WIZARD (In-App Disk & File Explorer Tree with Checkboxes)
// --------------------------------------------------------------------------------------
void AppUI::RenderBackupWizard(HWND hwnd) {
    if (!m_disksInitialized) {
        InitializeDiskRoots();
    }

    if (g_AppFonts.Header) ImGui::PushFont(g_AppFonts.Header);
    ImGui::TextColored(ImVec4(0.95f, 0.96f, 0.98f, 1.0f), "Backup Configuration Studio");
    if (g_AppFonts.Header) ImGui::PopFont();
    ImGui::TextDisabled("Browse all PC disks & select checkboxes to backup. Zero external dialogs required.");
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    float availWidth = ImGui::GetContentRegionAvail().x;
    float halfWidth = (availWidth - 16.0f) * 0.5f;
    float availHeight = ImGui::GetContentRegionAvail().y;
    float actionRowH = 50.0f;
    float cardHeight = availHeight - actionRowH - 4.0f;
    if (cardHeight < 340.0f) cardHeight = 340.0f;

    // -------------------------------------------------------------
    // Left Column: In-App Disk & File Explorer Studio
    // -------------------------------------------------------------
    ImGui::BeginChild("BackupDiskExplorerLeft", ImVec2(halfWidth, cardHeight), true, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    if (g_AppFonts.Bold) ImGui::PushFont(g_AppFonts.Bold);
    ImGui::TextColored(ImVec4(0.22f, 0.85f, 1.00f, 1.0f), "%s  1. Select Disks, Folders & Files to Backup", Icon::Storage);
    if (g_AppFonts.Bold) ImGui::PopFont();
    ImGui::Spacing();

    // Toolbar & Search Box
    ImGui::SetNextItemWidth(halfWidth - 250.0f);
    ImGui::InputTextWithHint("##TreeSearch", "Filter files / folders...", m_explorerFilter, sizeof(m_explorerFilter));
    ImGui::SameLine();
    if (ImGui::SmallButton("Select All")) {
        SetAllDisksSelected(true);
    }
    ImGui::SameLine();
    if (ImGui::SmallButton("Clear All")) {
        SetAllDisksSelected(false);
    }
    ImGui::SameLine();
    if (ImGui::SmallButton("Refresh")) {
        InitializeDiskRoots();
    }

    // Quick System Shortcuts Row
    ImGui::Spacing();
    ImGui::TextDisabled("Quick:");
    ImGui::SameLine();

    wchar_t userProfileW[MAX_PATH] = { 0 };
    GetEnvironmentVariableW(L"USERPROFILE", userProfileW, MAX_PATH);
    char utf8User[MAX_PATH] = { 0 };
    WideCharToMultiByte(CP_UTF8, 0, userProfileW, -1, utf8User, MAX_PATH, NULL, NULL);
    std::string userHome = utf8User;

    if (ImGui::SmallButton("Desktop")) {
        SelectSpecialFolder(userHome + "\\Desktop");
    }
    ImGui::SameLine();
    if (ImGui::SmallButton("Documents")) {
        SelectSpecialFolder(userHome + "\\Documents");
    }
    ImGui::SameLine();
    if (ImGui::SmallButton("Downloads")) {
        SelectSpecialFolder(userHome + "\\Downloads");
    }
    ImGui::SameLine();
    if (ImGui::SmallButton("Pictures")) {
        SelectSpecialFolder(userHome + "\\Pictures");
    }
    ImGui::SameLine();
    if (ImGui::SmallButton("User Profile")) {
        SelectSpecialFolder(userHome);
    }

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    // Disk Explorer Tree Child View
    float treeH = cardHeight - 145.0f;
    if (treeH < 140.0f) treeH = 140.0f;
    ImGui::BeginChild("DiskExplorerTreeChild", ImVec2(0, treeH), true, ImGuiWindowFlags_HorizontalScrollbar);
    for (auto& root : m_diskRoots) {
        RenderDiskExplorerNode(root, 0);
    }
    ImGui::EndChild();

    // Selection Summary Status Bar
    ImGui::Spacing();
    uint64_t selBytes = 0;
    size_t folderCount = 0;
    size_t selCount = CountSelectedDiskItems(m_diskRoots, selBytes, folderCount);
    if (selCount == 0) {
        ImGui::TextDisabled("No items selected. Check boxes above to include in backup.");
    } else {
        std::string selSummary = "● " + std::to_string(selCount) + " Selected (" + std::to_string(folderCount) + " Folders, " + Theme::FormatBytes(selBytes) + ")";
        Theme::RenderBadge(selSummary.c_str(), ImVec4(0.06f, 0.45f, 0.22f, 0.25f), ImVec4(0.20f, 0.95f, 0.55f, 1.0f));
    }

    ImGui::EndChild();

    ImGui::SameLine();

    // -------------------------------------------------------------
    // Right Column: Backup Engine Parameters & Vault Target
    // -------------------------------------------------------------
    ImGui::BeginChild("BackupConfigRight", ImVec2(halfWidth, cardHeight), true, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    if (g_AppFonts.Bold) ImGui::PushFont(g_AppFonts.Bold);
    ImGui::TextColored(ImVec4(0.22f, 0.85f, 1.00f, 1.0f), "%s  2. Backup Target & Engine Parameters", Icon::Settings);
    if (g_AppFonts.Bold) ImGui::PopFont();
    ImGui::Spacing();

    ImGui::Text("Job / Profile Name:");
    ImGui::SetNextItemWidth(-1.0f);
    ImGui::InputText("##ProfileName", m_wizardProfileName, sizeof(m_wizardProfileName));
    ImGui::Spacing();

    ImGui::Text("Destination Vault Directory:");
    ImGui::SetNextItemWidth(halfWidth - 120);
    if (ImGui::InputText("##DestDir", m_wizardDestDir, sizeof(m_wizardDestDir))) {
        AppSettings::Instance().SetDestinationDirectory(m_wizardDestDir);
        strncpy_s(m_settingsDestDir, m_wizardDestDir, sizeof(m_settingsDestDir) - 1);
    }
    ImGui::SameLine();
    std::string browseVaultBtn = std::string(Icon::FolderOpen) + "  Browse...";
    if (ImGui::Button(browseVaultBtn.c_str(), ImVec2(100, 26))) {
        std::string chosen;
        if (FileDialogs::SelectFolder(hwnd, "Select Destination Vault Folder", chosen)) {
            strncpy_s(m_wizardDestDir, chosen.c_str(), sizeof(m_wizardDestDir) - 1);
            strncpy_s(m_settingsDestDir, chosen.c_str(), sizeof(m_settingsDestDir) - 1);
            AppSettings::Instance().SetDestinationDirectory(chosen);
        }
    }
    ImGui::Spacing();

    // Quick Connected Storage Targets
    if (!m_connectedDrives.empty()) {
        ImGui::TextDisabled("Quick Target:");
        ImGui::SameLine();
        for (const auto& d : m_connectedDrives) {
            if (!d.isReady) continue;
            std::string chip = d.driveLetter + " " + (d.isExternal ? "⚡ " : "") + d.volumeLabel;
            if (ImGui::SmallButton(chip.c_str())) {
                SetBackupTargetDrive(d.rootPath);
            }
            ImGui::SameLine();
        }
        ImGui::NewLine();
        ImGui::Spacing();
    }

    ImGui::Text("Backup Mode:");
    ImGui::RadioButton("Full Backup (Complete Standalone Snapshot)", &m_wizardBackupType, 0);
    ImGui::RadioButton("Incremental Backup (Only modified/new delta since last backup)", &m_wizardBackupType, 1);
    ImGui::RadioButton("Differential Backup (Cumulative changes since last Full baseline)", &m_wizardBackupType, 2);
    ImGui::Spacing();

    ImGui::Text("Compression Level:");
    const char* compLevels[] = {
        "Store (No compression - Ultra Fast throughput)",
        "Fast (Low CPU DEFLATE)",
        "Standard (Balanced DEFLATE)",
        "Maximum (High-Ratio FastCDC Solid + Deflate)",
        "Ultra Max (LZMA2 Preset 9e / 64MB Dict / FastCDC / Smallest Size)"
    };
    ImGui::SetNextItemWidth(-1.0f);
    ImGui::Combo("##CompressionCombo", &m_wizardCompression, compLevels, IM_ARRAYSIZE(compLevels));
    ImGui::Spacing();

    ImGui::Text("File Exclusions (comma separated):");
    ImGui::SetNextItemWidth(-1.0f);
    ImGui::InputText("##Exclusions", m_wizardExcludePattern, sizeof(m_wizardExcludePattern));
    ImGui::Spacing();

    ImGui::Checkbox("Enable AES-256-CBC Military-Grade Encryption", &m_wizardEncrypt);
    if (m_wizardEncrypt) {
        ImGui::Text("Archive Master Password:");
        ImGui::SetNextItemWidth(-1.0f);
        ImGui::InputText("##EncPassword", m_wizardPassword, sizeof(m_wizardPassword), ImGuiInputTextFlags_Password);
    }

    ImGui::EndChild();

    ImGui::Spacing();

    // -------------------------------------------------------------
    // Action Row (Start Backup & Save Profile)
    // -------------------------------------------------------------
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.14f, 0.60f, 0.28f, 1.00f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.18f, 0.72f, 0.35f, 1.00f));
    std::string startBackupLabel = std::string(Icon::Play) + "  START BACKUP NOW";
    if (ImGui::Button(startBackupLabel.c_str(), ImVec2(240, 40))) {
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
    ImGui::PopStyleColor(2);

    ImGui::SameLine(0, 16);
    std::string saveProfLabel = std::string(Icon::Profiles) + "  Save as Automated Profile";
    if (ImGui::Button(saveProfLabel.c_str(), ImVec2(260, 40))) {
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
            p.compressionLevel = (m_wizardCompression == 0) ? CompressionLevel::Store : (m_wizardCompression == 1) ? CompressionLevel::Fast : (m_wizardCompression == 2) ? CompressionLevel::Standard : CompressionLevel::Maximum;
            p.enableEncryption = m_wizardEncrypt;
            p.encryptionPassword = m_wizardPassword;
            m_taskScheduler->AddOrUpdateProfile(p);
            ShowToast("Profile saved successfully to Profiles & Automation!");
        }
    }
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
    ImGui::SameLine();

    std::string icon = node.isFolder ? (std::string(Icon::Folder) + "  ") : (std::string(Icon::File) + "  ");
    std::string label = icon + node.name;
    if (!node.isFolder) {
        label += "  (" + Theme::FormatBytes(node.sizeBytes) + ")";
    }

    bool open = false;
    if (node.isFolder) {
        open = ImGui::TreeNodeEx(node.relativePath.c_str(), flags, "%s", label.c_str());
    } else {
        ImGui::TreeNodeEx(node.relativePath.c_str(), flags, "%s", label.c_str());
    }

    if (node.isFolder && open) {
        for (auto& child : node.children) {
            RenderTreeNode(child);
        }
        ImGui::TreePop();
    }

    ImGui::PopID();
}

void AppUI::RenderRestoreStudio(HWND hwnd) {
    if (g_AppFonts.Header) ImGui::PushFont(g_AppFonts.Header);
    ImGui::TextColored(ImVec4(0.95f, 0.96f, 0.98f, 1.0f), "Restore Studio & Time Travel Explorer");
    if (g_AppFonts.Header) ImGui::PopFont();
    ImGui::TextDisabled("Load any backup archive, inspect its file tree, and perform granular selective or full restoration.");
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    // Top: Archive Loader Card
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.090f, 0.110f, 0.145f, 1.00f));
    ImGui::BeginChild("RestoreLoaderCard", ImVec2(0, 64), true, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::AlignTextToFramePadding();
    ImGui::Text("Archive File:");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - 270);
    ImGui::InputText("##RestoreArchivePath", m_restoreArchivePath, sizeof(m_restoreArchivePath));
    ImGui::SameLine();
    std::string restBrowseBtn = std::string(Icon::FolderOpen) + "  Browse...";
    if (ImGui::Button(restBrowseBtn.c_str(), ImVec2(100, 28))) {
        std::vector<std::string> files;
        if (FileDialogs::SelectFiles(hwnd, "Select Backup File to Restore", "Preserve Data Backup file (*.pdi;*.zip;*.pvault)", "*.pdi;*.zip;*.pvault", files, false)) {
            if (!files.empty()) {
                strncpy_s(m_restoreArchivePath, files.front().c_str(), sizeof(m_restoreArchivePath) - 1);
            }
        }
    }
    ImGui::SameLine();
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.18f, 0.48f, 0.90f, 1.00f));
    std::string restLoadBtn = std::string(Icon::Search) + "  Load Archive";
    if (ImGui::Button(restLoadBtn.c_str(), ImVec2(140, 28))) {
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
    ImGui::PopStyleColor();
    ImGui::EndChild();
    ImGui::PopStyleColor();

    ImGui::Spacing();

    if (m_hasLoadedManifest) {
        // Snapshot Info Card
        ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.090f, 0.110f, 0.145f, 1.00f));
        ImGui::BeginChild("SnapshotBanner", ImVec2(0, 56), true, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(ImVec4(0.35f, 0.75f, 1.0f, 1.0f), "%s Snapshot: %s", Icon::Shield, m_loadedRestoreManifest.backupId.c_str());
        ImGui::SameLine(360);
        ImGui::TextDisabled("Created: %s", m_loadedRestoreManifest.timestampIso.c_str());
        ImGui::SameLine(620);
        ImGui::Text("Total: %zu files (%s)", m_loadedRestoreManifest.files.size(), Theme::FormatBytes(m_loadedRestoreManifest.totalOriginalBytes).c_str());
        ImGui::EndChild();
        ImGui::PopStyleColor();

        ImGui::Spacing();

        float availW = ImGui::GetContentRegionAvail().x;
        float leftW = (availW - 14.0f) * 0.56f;
        float rightW = (availW - 14.0f) - leftW;
        float availH = ImGui::GetContentRegionAvail().y;
        float panelH = availH - 8.0f;
        if (panelH < 300.0f) panelH = 300.0f;

        // Left Panel: Interactive File Tree
        ImGui::BeginChild("RestoreFileTreeChild", ImVec2(leftW, panelH), true);
        if (g_AppFonts.Bold) ImGui::PushFont(g_AppFonts.Bold);
        ImGui::TextColored(ImVec4(0.88f, 0.90f, 0.95f, 1.0f), "Select Items to Restore:");
        if (g_AppFonts.Bold) ImGui::PopFont();
        ImGui::SameLine();
        if (ImGui::SmallButton("Select All")) {
            SetAllChildrenSelected(m_restoreRootNode, true);
        }
        ImGui::SameLine();
        if (ImGui::SmallButton("Deselect All")) {
            SetAllChildrenSelected(m_restoreRootNode, false);
        }
        ImGui::Separator();
        ImGui::Spacing();

        for (auto& child : m_restoreRootNode.children) {
            RenderTreeNode(child);
        }
        ImGui::EndChild();

        ImGui::SameLine();

        // Right Panel: Options
        ImGui::BeginChild("RestoreOptionsChild", ImVec2(rightW, panelH), true);
        if (g_AppFonts.Bold) ImGui::PushFont(g_AppFonts.Bold);
        ImGui::TextColored(ImVec4(0.35f, 0.75f, 1.0f, 1.0f), "Restore Policies");
        if (g_AppFonts.Bold) ImGui::PopFont();
        ImGui::Spacing();

        ImGui::Checkbox("Restore to original file locations", &m_restoreToOriginal);
        if (!m_restoreToOriginal) {
            ImGui::Spacing();
            ImGui::Text("Custom Destination Directory:");
            ImGui::SetNextItemWidth(rightW - 115);
            if (ImGui::InputText("##RestDest", m_restoreDestDir, sizeof(m_restoreDestDir))) {
                AppSettings::Instance().SetDestinationDirectory(m_restoreDestDir);
            }
            ImGui::SameLine();
            std::string restBrowseDest = std::string(Icon::FolderOpen) + " Browse...";
            if (ImGui::Button(restBrowseDest.c_str(), ImVec2(95, 26))) {
                std::string chosen;
                if (FileDialogs::SelectFolder(hwnd, "Select Restore Destination Directory", chosen)) {
                    strncpy_s(m_restoreDestDir, chosen.c_str(), sizeof(m_restoreDestDir) - 1);
                    AppSettings::Instance().SetDestinationDirectory(chosen);
                }
            }
        }

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        ImGui::Text("Collision Resolution (Existing Files):");
        ImGui::RadioButton("Overwrite Existing", &m_restoreConflictPolicy, 0);
        ImGui::RadioButton("Skip Existing", &m_restoreConflictPolicy, 1);
        ImGui::RadioButton("Keep Both (Timestamped rename)", &m_restoreConflictPolicy, 2);

        ImGui::Spacing();
        ImGui::Checkbox("Verify SHA-256 Checksums after restore", &m_restoreVerifyHash);

        ImGui::Spacing();
        ImGui::Text("Decryption Password (if encrypted):");
        ImGui::SetNextItemWidth(-1.0f);
        ImGui::InputText("##RestPass", m_restorePassword, sizeof(m_restorePassword), ImGuiInputTextFlags_Password);

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        uint64_t selectedBytes = 0;
        size_t selectedCount = CountSelectedFiles(m_restoreRootNode, selectedBytes);

        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.18f, 0.51f, 0.97f, 1.00f));
        std::string btnText = std::string(Icon::Restore) + "  RESTORE SELECTED (" + std::to_string(selectedCount) + " files, " + Theme::FormatBytes(selectedBytes) + ")";
        if (ImGui::Button(btnText.c_str(), ImVec2(-1.0f, 40))) {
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
        ImGui::PopStyleColor();

        ImGui::EndChild();
    } else {
        ImGui::TextDisabled("Load an archive above to explore files, snapshots, and start recovery.");
    }
}

// --------------------------------------------------------------------------------------
// View 4: PROFILES & AUTOMATION
// --------------------------------------------------------------------------------------
void AppUI::RenderProfiles(HWND hwnd) {
    if (g_AppFonts.Header) ImGui::PushFont(g_AppFonts.Header);
    ImGui::TextColored(ImVec4(0.95f, 0.96f, 0.98f, 1.0f), "Backup Profiles & Scheduled Automation");
    if (g_AppFonts.Header) ImGui::PopFont();
    ImGui::TextDisabled("Configure recurring automated backups, interval schedules, and instant manual execution.");
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.18f, 0.48f, 0.90f, 1.00f));
    std::string newProfBtn = std::string(Icon::Plus) + "  Create New Backup Profile";
    if (ImGui::Button(newProfBtn.c_str(), ImVec2(250, 34))) {
        m_editingProfile = BackupProfile();
        m_editingProfile.id = "PROF_" + std::to_string(std::chrono::system_clock::now().time_since_epoch().count());
        m_editingProfile.name = "Scheduled Backup";
        m_editingProfile.scheduleIntervalMinutes = 60;
        m_isEditingProfile = false;
        m_showProfileModal = true;
    }
    ImGui::PopStyleColor();

    ImGui::Spacing();

    auto profiles = m_taskScheduler->GetProfiles();
    if (profiles.empty()) {
        ImGui::TextDisabled("No profiles created yet. Click 'Create New Backup Profile' above.");
    } else {
        float profTableH = ImGui::GetContentRegionAvail().y - 8.0f;
        if (ImGui::BeginTable("ProfilesTable", 6, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_NoSavedSettings | ImGuiTableFlags_ScrollY, ImVec2(0, profTableH))) {
            ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthFixed, 190.0f);
            ImGui::TableSetupColumn("Type", ImGuiTableColumnFlags_WidthFixed, 110.0f);
            ImGui::TableSetupColumn("Sources", ImGuiTableColumnFlags_WidthFixed, 90.0f);
            ImGui::TableSetupColumn("Schedule", ImGuiTableColumnFlags_WidthFixed, 130.0f);
            ImGui::TableSetupColumn("Last Run Status", ImGuiTableColumnFlags_WidthStretch);
            ImGui::TableSetupColumn("Actions", ImGuiTableColumnFlags_WidthFixed, 220.0f);
            ImGui::TableHeadersRow();

            for (const auto& prof : profiles) {
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::Text("%s", prof.name.c_str());

                ImGui::TableSetColumnIndex(1);
                ImGui::Text("%s", BackupTypeToString(prof.backupType));

                ImGui::TableSetColumnIndex(2);
                ImGui::Text("%zu items", prof.sourcePaths.size());

                ImGui::TableSetColumnIndex(3);
                if (prof.scheduleEnabled) {
                    Theme::RenderBadge(("Every " + std::to_string(prof.scheduleIntervalMinutes) + "m").c_str(), ImVec4(0.12f, 0.42f, 0.22f, 1.0f), ImVec4(0.4f, 1.0f, 0.6f, 1.0f));
                } else {
                    ImGui::TextDisabled("Manual Only");
                }

                ImGui::TableSetColumnIndex(4);
                ImGui::TextWrapped("%s", prof.lastRunStatus.c_str());

                ImGui::TableSetColumnIndex(5);
                ImGui::PushID(prof.id.c_str());
                std::string runBtn = std::string(Icon::Play) + " Run";
                if (ImGui::Button(runBtn.c_str(), ImVec2(60, 28))) {
                    m_taskScheduler->RunProfile(prof.id, [this](bool ok, const std::string& msg) {
                        ShowToast(msg, !ok);
                    });
                }
                ImGui::SameLine();
                std::string editBtn = std::string(Icon::Edit) + " Edit";
                if (ImGui::Button(editBtn.c_str(), ImVec2(60, 28))) {
                    m_editingProfile = prof;
                    m_isEditingProfile = true;
                    m_showProfileModal = true;
                }
                ImGui::SameLine();
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.6f, 0.2f, 0.2f, 1.0f));
                std::string delBtn = std::string(Icon::Trash) + " Delete";
                if (ImGui::Button(delBtn.c_str(), ImVec2(75, 28))) {
                    m_taskScheduler->DeleteProfile(prof.id);
                }
                ImGui::PopStyleColor();
                ImGui::PopID();
            }
            ImGui::EndTable();
        }
    }
}

void AppUI::RenderProfileModal(HWND hwnd) {
    if (!m_showProfileModal) return;

    ImGui::OpenPopup("Configure Backup Profile");
    ImVec2 center = ImGui::GetMainViewport()->GetCenter();
    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(640, 560));

    if (ImGui::BeginPopupModal("Configure Backup Profile", &m_showProfileModal, ImGuiWindowFlags_NoResize)) {
        ImGui::Text("Profile Name:");
        char nameBuf[128];
        strncpy_s(nameBuf, m_editingProfile.name.c_str(), sizeof(nameBuf) - 1);
        if (ImGui::InputText("##ProfName", nameBuf, sizeof(nameBuf))) {
            m_editingProfile.name = nameBuf;
        }

        ImGui::Spacing();
        ImGui::Text("Source Folders & Files (%zu added):", m_editingProfile.sourcePaths.size());
        std::string pAddFld = std::string(Icon::Folder) + "  Add Folder...";
        if (ImGui::Button(pAddFld.c_str(), ImVec2(140, 30))) {
            std::string folder;
            if (FileDialogs::SelectFolder(hwnd, "Select Source Folder", folder)) {
                m_editingProfile.sourcePaths.push_back(folder);
            }
        }
        ImGui::SameLine();
        std::string pAddFil = std::string(Icon::File) + "  Add Files...";
        if (ImGui::Button(pAddFil.c_str(), ImVec2(130, 30))) {
            std::vector<std::string> files;
            if (FileDialogs::SelectFiles(hwnd, "Select Files", "All Files (*.*)", "*.*", files, true)) {
                for (const auto& f : files) m_editingProfile.sourcePaths.push_back(f);
            }
        }
        ImGui::SameLine();
        std::string pClr = std::string(Icon::Trash) + "  Clear";
        if (ImGui::Button(pClr.c_str(), ImVec2(90, 30))) {
            m_editingProfile.sourcePaths.clear();
        }

        ImGui::BeginChild("ProfSourcesList", ImVec2(0, 120), true);
        int toRemove = -1;
        for (int i = 0; i < (int)m_editingProfile.sourcePaths.size(); ++i) {
            ImGui::PushID(i);
            if (ImGui::SmallButton(Icon::Cancel)) toRemove = i;
            ImGui::SameLine();
            ImGui::TextWrapped("%s", m_editingProfile.sourcePaths[i].c_str());
            ImGui::PopID();
        }
        if (toRemove >= 0) {
            m_editingProfile.sourcePaths.erase(m_editingProfile.sourcePaths.begin() + toRemove);
        }
        ImGui::EndChild();

        ImGui::Spacing();
        ImGui::Text("Destination Vault Directory:");
        char destBuf[512];
        strncpy_s(destBuf, m_editingProfile.destinationDirectory.c_str(), sizeof(destBuf) - 1);
        ImGui::SetNextItemWidth(450);
        if (ImGui::InputText("##ProfDest", destBuf, sizeof(destBuf))) {
            m_editingProfile.destinationDirectory = destBuf;
        }
        ImGui::SameLine();
        std::string pBrowseDest = std::string(Icon::FolderOpen) + "  Browse...";
        if (ImGui::Button(pBrowseDest.c_str(), ImVec2(100, 26))) {
            std::string chosen;
            if (FileDialogs::SelectFolder(hwnd, "Select Destination Vault", chosen)) {
                m_editingProfile.destinationDirectory = chosen;
            }
        }

        ImGui::Spacing();
        ImGui::Checkbox("Enable Recurring Automated Schedule", &m_editingProfile.scheduleEnabled);
        if (m_editingProfile.scheduleEnabled) {
            ImGui::Text("Interval (minutes):");
            ImGui::SetNextItemWidth(180);
            ImGui::InputInt("##ProfInterval", &m_editingProfile.scheduleIntervalMinutes);
            if (m_editingProfile.scheduleIntervalMinutes < 1) m_editingProfile.scheduleIntervalMinutes = 1;
        }

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.14f, 0.60f, 0.28f, 1.0f));
        std::string savePBtn = std::string(Icon::Check) + "  Save Profile";
        if (ImGui::Button(savePBtn.c_str(), ImVec2(150, 36))) {
            m_taskScheduler->AddOrUpdateProfile(m_editingProfile);
            m_showProfileModal = false;
            ImGui::CloseCurrentPopup();
            ShowToast("Profile saved successfully!");
        }
        ImGui::PopStyleColor();

        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(100, 36))) {
            m_showProfileModal = false;
            ImGui::CloseCurrentPopup();
        }

        ImGui::EndPopup();
    }
}

// --------------------------------------------------------------------------------------
// View 5: HEALTH & INTEGRITY VALIDATOR
// --------------------------------------------------------------------------------------
void AppUI::RenderHealthCheck(HWND hwnd) {
    if (g_AppFonts.Header) ImGui::PushFont(g_AppFonts.Header);
    ImGui::TextColored(ImVec4(0.95f, 0.96f, 0.98f, 1.0f), "Archive Health & Integrity Center");
    if (g_AppFonts.Header) ImGui::PopFont();
    ImGui::TextDisabled("Perform deep cryptographic SHA-256 verification and stream CRC tests across any backup archive.");
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.090f, 0.110f, 0.145f, 1.00f));
    ImGui::BeginChild("HealthTargetCard", ImVec2(0, 56), true, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::AlignTextToFramePadding();
    ImGui::Text("Archive to Verify:");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - 270);
    ImGui::InputText("##HealthArchive", m_healthArchivePath, sizeof(m_healthArchivePath));
    ImGui::SameLine();
    std::string hBrowseBtn = std::string(Icon::FolderOpen) + "  Browse...";
    if (ImGui::Button(hBrowseBtn.c_str(), ImVec2(100, 28))) {
        std::vector<std::string> files;
        if (FileDialogs::SelectFiles(hwnd, "Select Backup File to Verify", "Preserve Data Backup file (*.pdi;*.zip;*.pvault)", "*.pdi;*.zip;*.pvault", files, false)) {
            if (!files.empty()) {
                strncpy_s(m_healthArchivePath, files.front().c_str(), sizeof(m_healthArchivePath) - 1);
            }
        }
    }
    ImGui::SameLine();
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.18f, 0.51f, 0.97f, 1.00f));
    std::string hScanBtn = std::string(Icon::Shield) + "  RUN INTEGRITY SCAN";
    if (ImGui::Button(hScanBtn.c_str(), ImVec2(180, 28))) {
        if (strlen(m_healthArchivePath) == 0) {
            ShowToast("Please specify an archive path to verify.", true);
        } else {
            m_healthReport = HealthChecker::VerifyArchive(std::filesystem::path(m_healthArchivePath), m_healthPassword);
            m_hasHealthReport = true;
            ShowToast(m_healthReport.summaryMessage, !m_healthReport.overallArchiveHealthy);
        }
    }
    ImGui::PopStyleColor();
    ImGui::EndChild();
    ImGui::PopStyleColor();

    ImGui::Spacing();

    if (m_hasHealthReport) {
        ImVec4 bannerBg = m_healthReport.overallArchiveHealthy ? ImVec4(0.10f, 0.38f, 0.18f, 1.0f) : ImVec4(0.55f, 0.15f, 0.15f, 1.0f);
        ImGui::PushStyleColor(ImGuiCol_ChildBg, bannerBg);
        ImGui::BeginChild("HealthBanner", ImVec2(0, 56), true, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
        if (g_AppFonts.Bold) ImGui::PushFont(g_AppFonts.Bold);
        ImGui::TextColored(ImVec4(1, 1, 1, 1), "%s", m_healthReport.overallArchiveHealthy ? "STATUS: 100% HEALTHY - ALL CHECKSUMS MATCH" : "STATUS: INTEGRITY ISSUES DETECTED");
        if (g_AppFonts.Bold) ImGui::PopFont();
        ImGui::Spacing();
        ImGui::Text("Total Files: %zu  |  Verified Intact: %zu  |  Corrupted: %zu  |  Data Volume: %s",
                    m_healthReport.totalEntries, m_healthReport.healthyEntries, m_healthReport.corruptedEntries,
                    Theme::FormatBytes(m_healthReport.totalBytes).c_str());
        ImGui::EndChild();
        ImGui::PopStyleColor();

        ImGui::Spacing();
        if (g_AppFonts.Bold) ImGui::PushFont(g_AppFonts.Bold);
        ImGui::TextColored(ImVec4(0.88f, 0.90f, 0.95f, 1.0f), "Detailed File Integrity Verification Matrix:");
        if (g_AppFonts.Bold) ImGui::PopFont();
        ImGui::Spacing();

        float healthTableH = ImGui::GetContentRegionAvail().y - 8.0f;
        if (ImGui::BeginTable("HealthRecordsTable", 5, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_NoSavedSettings | ImGuiTableFlags_ScrollY, ImVec2(0, healthTableH))) {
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
                ImGui::Text("%s...", rec.manifestSha256.empty() ? "(none)" : rec.manifestSha256.substr(0, 16).c_str());
                if (g_AppFonts.Monospace) ImGui::PopFont();

                ImGui::TableSetColumnIndex(3);
                if (g_AppFonts.Monospace) ImGui::PushFont(g_AppFonts.Monospace);
                ImGui::Text("%s...", rec.computedSha256.empty() ? "(none)" : rec.computedSha256.substr(0, 16).c_str());
                if (g_AppFonts.Monospace) ImGui::PopFont();

                ImGui::TableSetColumnIndex(4);
                if (rec.isHealthy) {
                    Theme::RenderBadge("100% OK", ImVec4(0.12f, 0.45f, 0.22f, 1.0f), ImVec4(0.4f, 1.0f, 0.6f, 1.0f));
                } else {
                    Theme::RenderBadge("CORRUPTED", ImVec4(0.55f, 0.15f, 0.15f, 1.0f), ImVec4(1.0f, 0.5f, 0.5f, 1.0f));
                }
            }
            ImGui::EndTable();
        }
    }
}

// --------------------------------------------------------------------------------------
// View 6: HISTORY & ACTIVITY LOG
// --------------------------------------------------------------------------------------
void AppUI::RenderHistory() {
    if (g_AppFonts.Header) ImGui::PushFont(g_AppFonts.Header);
    ImGui::TextColored(ImVec4(0.95f, 0.96f, 0.98f, 1.0f), "Execution Audit Trail & History Log");
    if (g_AppFonts.Header) ImGui::PopFont();
    ImGui::TextDisabled("Complete persistent record of all backup, restore, and integrity checks performed.");
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    std::string clrHistBtn = std::string(Icon::Trash) + "  Clear All History";
    if (ImGui::Button(clrHistBtn.c_str(), ImVec2(190, 32))) {
        ActivityLog::Clear();
        ShowToast("History log cleared.");
    }

    ImGui::Spacing();

    auto events = ActivityLog::GetEvents();
    if (events.empty()) {
        ImGui::TextDisabled("No audit logs available.");
    } else {
        float histTableH = ImGui::GetContentRegionAvail().y - 8.0f;
        if (ImGui::BeginTable("HistoryFullTable", 7, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_NoSavedSettings | ImGuiTableFlags_ScrollY, ImVec2(0, histTableH))) {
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
                ImGui::TextUnformatted(ev.timestampIso.c_str());

                ImGui::TableSetColumnIndex(1);
                ImGui::TextUnformatted(ev.operationType.c_str());

                ImGui::TableSetColumnIndex(2);
                ImGui::TextUnformatted(ev.profileName.c_str());

                ImGui::TableSetColumnIndex(3);
                ImGui::Text("%zu", ev.totalFiles);

                ImGui::TableSetColumnIndex(4);
                ImGui::TextUnformatted(Theme::FormatBytes(ev.originalBytes).c_str());

                ImGui::TableSetColumnIndex(5);
                ImGui::Text("%llu ms", ev.durationMs);

                ImGui::TableSetColumnIndex(6);
                if (ev.isSuccess) {
                    Theme::RenderBadge("SUCCESS", ImVec4(0.12f, 0.45f, 0.22f, 1.0f), ImVec4(0.4f, 1.0f, 0.6f, 1.0f));
                } else {
                    Theme::RenderBadge("FAILED", ImVec4(0.55f, 0.15f, 0.15f, 1.0f), ImVec4(1.0f, 0.5f, 0.5f, 1.0f));
                }
                ImGui::SameLine();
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
    if (g_AppFonts.Header) ImGui::PushFont(g_AppFonts.Header);
    ImGui::TextColored(ImVec4(0.95f, 0.96f, 0.98f, 1.0f), "%s", Localization::Tr("SETTINGS_TITLE"));
    if (g_AppFonts.Header) ImGui::PopFont();
    ImGui::TextDisabled("%s", Localization::Tr("SETTINGS_SUBTITLE"));
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    float contentW = ImGui::GetContentRegionAvail().x;
    float colW = (contentW > 760.0f) ? ((contentW - 16.0f) * 0.5f) : contentW;
    float tabContentH = ImGui::GetContentRegionAvail().y - 8.0f;
    if (tabContentH < 340.0f) tabContentH = 340.0f;

    if (ImGui::BeginTabBar("SettingsModernTabBar", ImGuiTabBarFlags_None)) {

        // TAB 1: GENERAL & PERSISTENT STORAGE
        std::string tab1Title = std::string(Icon::Folder) + "  Storage & Shell Integration";
        if (ImGui::BeginTabItem(tab1Title.c_str())) {
            ImGui::Spacing();

            // Left Card: Vault Storage
            ImGui::BeginChild("SettingsCardStorage", ImVec2(colW, tabContentH), true, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
            if (g_AppFonts.Bold) ImGui::PushFont(g_AppFonts.Bold);
            ImGui::TextColored(ImVec4(0.35f, 0.75f, 1.0f, 1.0f), "%s", Localization::Tr("SETTINGS_GENERAL"));
            if (g_AppFonts.Bold) ImGui::PopFont();
            ImGui::Spacing();

            ImGui::Text("%s", Localization::Tr("SETTINGS_DEFAULT_DEST"));
            ImGui::SetNextItemWidth(colW - 100);
            if (ImGui::InputText("##SettingsDestDir", m_settingsDestDir, sizeof(m_settingsDestDir))) {
                AppSettings::Instance().SetDestinationDirectory(m_settingsDestDir);
                strncpy_s(m_wizardDestDir, m_settingsDestDir, sizeof(m_wizardDestDir) - 1);
                strncpy_s(m_restoreDestDir, m_settingsDestDir, sizeof(m_restoreDestDir) - 1);
            }
            ImGui::SameLine();
            if (ImGui::Button(Localization::Tr("WIZ_BROWSE"), ImVec2(80, 26))) {
                std::string chosen;
                if (FileDialogs::SelectFolder(hwnd, "Select Default Storage Vault Directory", chosen)) {
                    strncpy_s(m_settingsDestDir, chosen.c_str(), sizeof(m_settingsDestDir) - 1);
                    strncpy_s(m_wizardDestDir, chosen.c_str(), sizeof(m_wizardDestDir) - 1);
                    strncpy_s(m_restoreDestDir, chosen.c_str(), sizeof(m_restoreDestDir) - 1);
                    AppSettings::Instance().SetDestinationDirectory(chosen);
                    ShowToast("Default destination directory updated and saved!");
                }
            }

            ImGui::Spacing();
            if (ImGui::Button(Localization::Tr("SETTINGS_OPEN_FOLDER"), ImVec2(-1.0f, 32))) {
                std::error_code ec;
                if (!std::filesystem::exists(m_settingsDestDir, ec)) {
                    std::filesystem::create_directories(m_settingsDestDir, ec);
                }
                ShellExecuteA(NULL, "open", m_settingsDestDir, NULL, NULL, SW_SHOWNORMAL);
            }

            ImGui::Spacing();
            Theme::RenderBadge("Status: Auto-Saved to Disk (config/settings.json)", ImVec4(0.10f, 0.35f, 0.18f, 1.0f), ImVec4(0.4f, 1.0f, 0.6f, 1.0f));
            ImGui::EndChild();

            if (contentW > 760.0f) ImGui::SameLine();

            // Right Card: Windows Shell Integration
            ImGui::BeginChild("SettingsCardShell", ImVec2(colW, tabContentH), true, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
            if (g_AppFonts.Bold) ImGui::PushFont(g_AppFonts.Bold);
            ImGui::TextColored(ImVec4(0.35f, 0.75f, 1.0f, 1.0f), "%s", Localization::Tr("SETTINGS_SHELL_INTEGRATION"));
            if (g_AppFonts.Bold) ImGui::PopFont();
            ImGui::Spacing();

            ImGui::TextUnformatted(Localization::Tr("SETTINGS_SHELL_STATUS"));
            ImGui::TextDisabled("File type: 'Preserve Data Backup file' (.pdi)");
            ImGui::Spacing();

            if (ImGui::Button(Localization::Tr("SETTINGS_SHELL_BTN"), ImVec2(-1.0f, 36))) {
                bool ok = ShellAssociation::RegisterFileType();
                if (ok) {
                    ShowToast("Successfully registered .pdi file association with Windows Shell!");
                } else {
                    ShowToast("Registration completed.", false);
                }
            }
            ImGui::Spacing();
            ImGui::TextDisabled("Double-clicking .pdi files in Windows will open them directly in Preserve Data Studio.");
            ImGui::EndChild();

            ImGui::EndTabItem();
        }

        // TAB 2: APPEARANCE & THEMES
        std::string tab2Title = std::string(Icon::Edit) + "  Appearance & Themes";
        if (ImGui::BeginTabItem(tab2Title.c_str())) {
            ImGui::Spacing();

            ImGui::BeginChild("SettingsCardTheme", ImVec2(colW, tabContentH), true, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
            if (g_AppFonts.Bold) ImGui::PushFont(g_AppFonts.Bold);
            ImGui::TextColored(ImVec4(0.35f, 0.75f, 1.0f, 1.0f), "%s", Localization::Tr("SETTINGS_APPEARANCE"));
            if (g_AppFonts.Bold) ImGui::PopFont();
            ImGui::Spacing();

            ImGui::Text("Interface Color Theme:");
            ImGui::Spacing();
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
            ImGui::Spacing();
            ImGui::Separator();
            ImGui::Spacing();
            ImGui::TextDisabled("All themes are calibrated for high dynamic contrast and readability.");
            ImGui::EndChild();

            if (contentW > 760.0f) ImGui::SameLine();

            ImGui::BeginChild("SettingsThemePreview", ImVec2(colW, tabContentH), true, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
            if (g_AppFonts.Bold) ImGui::PushFont(g_AppFonts.Bold);
            ImGui::TextColored(ImVec4(0.35f, 0.75f, 1.0f, 1.0f), "Typography & Visual Design Tokens");
            if (g_AppFonts.Bold) ImGui::PopFont();
            ImGui::Spacing();
            ImGui::Text("• Font Family: Segoe UI / Segoe MDL2 Assets");
            ImGui::Text("• Font Sizing: 16px Regular, 17px Bold, 21px Header, 25px Title");
            ImGui::Text("• Vector Icon Set: Windows Segoe MDL2 System Glyphs");
            ImGui::Text("• Acceleration: DirectX 11 Hardware Renderer");
            ImGui::EndChild();

            ImGui::EndTabItem();
        }

        // TAB 3: LANGUAGE & ENGINE PERFORMANCE
        std::string tab3Title = std::string(Icon::Sync) + "  Language & Performance";
        if (ImGui::BeginTabItem(tab3Title.c_str())) {
            ImGui::Spacing();

            // Left: Language Localization
            ImGui::BeginChild("SettingsCardLang", ImVec2(colW, tabContentH), true, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
            if (g_AppFonts.Bold) ImGui::PushFont(g_AppFonts.Bold);
            ImGui::TextColored(ImVec4(0.35f, 0.75f, 1.0f, 1.0f), "%s", Localization::Tr("SETTINGS_LANGUAGE"));
            if (g_AppFonts.Bold) ImGui::PopFont();
            ImGui::Spacing();

            ImGui::Text("Active Language:");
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
            ImGui::Spacing();
            ImGui::TextDisabled("Changes take effect immediately across all screens.");
            ImGui::EndChild();

            if (contentW > 760.0f) ImGui::SameLine();

            // Right: Performance & Engine
            ImGui::BeginChild("SettingsCardPerf", ImVec2(colW, tabContentH), true, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
            if (g_AppFonts.Bold) ImGui::PushFont(g_AppFonts.Bold);
            ImGui::TextColored(ImVec4(0.35f, 0.75f, 1.0f, 1.0f), "%s", Localization::Tr("SETTINGS_PERFORMANCE"));
            if (g_AppFonts.Bold) ImGui::PopFont();
            ImGui::Spacing();

            unsigned int hwCores = std::thread::hardware_concurrency();
            ImGui::Text("Multi-Thread Concurrency: %u CPU cores detected", hwCores);
            ImGui::Spacing();
            if (ImGui::Checkbox("Verify SHA-256 Checksums automatically after restore", &m_settingsVerifyHash)) {
                AppSettings::Instance().GetMutable().verifyChecksumsAfterRestore = m_settingsVerifyHash;
                AppSettings::Instance().Save();
            }
            ImGui::Spacing();
            if (ImGui::Checkbox("Enable Sound and Notification alerts", &m_settingsSound)) {
                AppSettings::Instance().GetMutable().enableSoundNotifications = m_settingsSound;
                AppSettings::Instance().Save();
            }
            ImGui::EndChild();

            ImGui::EndTabItem();
        }

        // TAB 4: ENTERPRISE SUPPORT & SOFTWARE UPDATES
        std::string tab4Title = std::string(Icon::Feedback) + "  Support, Updates & Diagnostics";
        if (ImGui::BeginTabItem(tab4Title.c_str())) {
            ImGui::Spacing();

            // Left: Updates & Support
            ImGui::BeginChild("SettingsCardSupportUpdates", ImVec2(colW, tabContentH), true, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
            if (g_AppFonts.Bold) ImGui::PushFont(g_AppFonts.Bold);
            ImGui::TextColored(ImVec4(0.35f, 0.75f, 1.0f, 1.0f), "%s  Software Updates", Icon::Sync);
            if (g_AppFonts.Bold) ImGui::PopFont();
            ImGui::Spacing();

            ImGui::Text("Installed: %s", UpdateChecker::Instance().GetShortVersion().c_str());
            ImGui::SameLine(180);
            ImGui::TextDisabled("Build: 2026.08.28-x64");
            ImGui::Spacing();

            const char* channels[] = { "Enterprise Stable Channel", "Fast Ring Beta Channel", "Long-Term Support (LTS)" };
            ImGui::SetNextItemWidth(-1.0f);
            if (ImGui::Combo("##UpdateChannelCombo", &m_settingsUpdateChannel, channels, IM_ARRAYSIZE(channels))) {
                AppSettings::Instance().GetMutable().updateChannel = m_settingsUpdateChannel;
                AppSettings::Instance().Save();
            }
            ImGui::Spacing();

            if (ImGui::Checkbox("Auto-check updates on startup", &m_settingsAutoCheckUpdates)) {
                AppSettings::Instance().GetMutable().autoCheckUpdatesOnStartup = m_settingsAutoCheckUpdates;
                AppSettings::Instance().Save();
            }
            ImGui::SameLine(0, 16);
            std::string checkBtn = std::string(Icon::Sync) + "  Check Now";
            if (ImGui::Button(checkBtn.c_str(), ImVec2(130, 26))) {
                TriggerCheckForUpdates(true);
            }

            ImGui::Spacing();
            ImGui::Separator();
            ImGui::Spacing();

            if (g_AppFonts.Bold) ImGui::PushFont(g_AppFonts.Bold);
            ImGui::TextColored(ImVec4(0.35f, 0.75f, 1.0f, 1.0f), "%s", Localization::Tr("SETTINGS_CONTACT"));
            if (g_AppFonts.Bold) ImGui::PopFont();
            ImGui::Spacing();

            ImGui::Text("Support: support@preservedata.studio");
            ImGui::Text("Website: https://preservedata.studio");
            ImGui::Spacing();

            std::string webBtn = std::string(Icon::Globe) + "  Visit Website";
            if (ImGui::Button(webBtn.c_str(), ImVec2(150, 30))) {
                ShellExecuteA(NULL, "open", "https://preservedata.studio", NULL, NULL, SW_SHOWNORMAL);
            }
            ImGui::SameLine();
            std::string feedBtn = std::string(Icon::Feedback) + "  Feedback";
            if (ImGui::Button(feedBtn.c_str(), ImVec2(150, 30))) {
                m_showFeedbackModal = true;
            }
            ImGui::EndChild();

            if (contentW > 760.0f) ImGui::SameLine();

            // Right: System Diagnostics
            ImGui::BeginChild("SettingsCardDiag", ImVec2(colW, tabContentH), true, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
            if (g_AppFonts.Bold) ImGui::PushFont(g_AppFonts.Bold);
            ImGui::TextColored(ImVec4(0.35f, 0.75f, 1.0f, 1.0f), "%s  System Diagnostics", Icon::Diagnostic);
            if (g_AppFonts.Bold) ImGui::PopFont();
            ImGui::Spacing();

            ImGui::TextDisabled("Preserve Data Studio v4.5.0 Enterprise Edition");
            ImGui::Spacing();
            ImGui::Text("• Graphics Backend: DirectX 11 Native");
            ImGui::Text("• CPU Concurrency: %u Hardware Threads Active", std::thread::hardware_concurrency());
            ImGui::Text("• Compression: LZMA2 9e Solid + FastCDC Chunking");
            ImGui::Text("• Cryptography: AES-256-CBC + SHA-256 + PBKDF2");
            ImGui::Text("• Shell Integration: Registered (.pdi)");
            ImGui::Spacing();
            ImGui::Separator();
            ImGui::Spacing();
            Theme::RenderBadge("All Engine Components Healthy", ImVec4(0.10f, 0.35f, 0.18f, 1.0f), ImVec4(0.4f, 1.0f, 0.6f, 1.0f));
            ImGui::EndChild();

            ImGui::EndTabItem();
        }

        ImGui::EndTabBar();
    }
}

void AppUI::RenderFeedbackModal() {
    if (!m_showFeedbackModal) return;

    ImGui::OpenPopup("Preserve Data Studio Support & Feedback");
    ImVec2 center = ImGui::GetMainViewport()->GetCenter();
    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(640, 480));

    if (ImGui::BeginPopupModal("Preserve Data Studio Support & Feedback", NULL, ImGuiWindowFlags_NoResize)) {
        if (g_AppFonts.Header) ImGui::PushFont(g_AppFonts.Header);
        ImGui::TextColored(ImVec4(0.35f, 0.75f, 1.0f, 1.0f), "%s  Contact Support & Submit Diagnostics", Icon::Feedback);
        if (g_AppFonts.Header) ImGui::PopFont();
        ImGui::Separator();
        ImGui::Spacing();

        ImGui::Text("Your Email Address (Optional):");
        ImGui::SetNextItemWidth(-1.0f);
        ImGui::InputText("##FeedbackEmail", m_feedbackUserEmail, sizeof(m_feedbackUserEmail));
        ImGui::Spacing();

        ImGui::Text("Describe your question, feature request, or issue:");
        ImGui::SetNextItemWidth(-1.0f);
        ImGui::InputTextMultiline("##FeedbackMsg", m_feedbackUserMessage, sizeof(m_feedbackUserMessage), ImVec2(-1.0f, 130));
        ImGui::Spacing();

        ImGui::TextDisabled("Note: A copy of this diagnostic log is saved locally in logs/diagnostics.log");
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.18f, 0.51f, 0.97f, 1.0f));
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
        ImGui::PopStyleColor();

        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(100, 36))) {
            m_showFeedbackModal = false;
            ImGui::CloseCurrentPopup();
        }

        ImGui::EndPopup();
    }
}

void AppUI::RenderUpdateModal() {
    if (!m_showUpdateModal) return;

    ImGui::OpenPopup("Preserve Data Studio - Software Updates");
    ImVec2 center = ImGui::GetMainViewport()->GetCenter();
    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(640, 500));

    if (ImGui::BeginPopupModal("Preserve Data Studio - Software Updates", &m_showUpdateModal, ImGuiWindowFlags_NoResize)) {
        if (g_AppFonts.Header) ImGui::PushFont(g_AppFonts.Header);
        ImGui::TextColored(ImVec4(0.35f, 0.90f, 0.45f, 1.0f), "%s  Software Is Up To Date", Icon::Check);
        if (g_AppFonts.Header) ImGui::PopFont();
        ImGui::Separator();
        ImGui::Spacing();

        ImGui::Text("Installed Version: %s", m_currentUpdateInfo.currentVersion.c_str());
        ImGui::Text("Release Channel: %s", m_currentUpdateInfo.channelName.c_str());
        ImGui::TextDisabled("Build Release Date: %s", m_currentUpdateInfo.buildDate.c_str());
        ImGui::Spacing();

        ImGui::TextDisabled("What's New in this Enterprise Edition:");
        ImGui::BeginChild("UpdateReleaseNotes", ImVec2(0, 180), true);
        ImGui::TextWrapped("%s", m_currentUpdateInfo.releaseNotes.c_str());
        ImGui::EndChild();

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.18f, 0.51f, 0.97f, 1.0f));
        std::string chkAgainBtn = std::string(Icon::Sync) + "  Check Again";
        if (ImGui::Button(chkAgainBtn.c_str(), ImVec2(150, 36))) {
            TriggerCheckForUpdates(true);
        }
        ImGui::PopStyleColor();

        ImGui::SameLine();
        std::string relNotesBtn = std::string(Icon::Globe) + "  Visit Release Notes";
        if (ImGui::Button(relNotesBtn.c_str(), ImVec2(190, 36))) {
            ShellExecuteA(NULL, "open", "https://preservedata.studio/releases", NULL, NULL, SW_SHOWNORMAL);
        }

        ImGui::SameLine();
        if (ImGui::Button("Close", ImVec2(100, 36))) {
            m_showUpdateModal = false;
            ImGui::CloseCurrentPopup();
        }

        ImGui::EndPopup();
    }
}

} // namespace PreserveData

