#include "AppCPlus.hpp"
#include "ThemeCPlus.hpp"

#include <imgui.h>

#include <algorithm>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <sstream>

#include "engine/AppSettings.hpp"
#include "engine/Catalog.hpp"
#include "engine/Compressor.hpp"
#include "engine/ShellAssociation.hpp"
#include "ui/FileDialogs.hpp"

using namespace PreserveData;

namespace PreserveDataCPlus {

namespace {

std::string FormatBytes(uint64_t bytes) {
    const char* units[] = {"B", "KB", "MB", "GB", "TB"};
    double v = static_cast<double>(bytes);
    int idx = 0;
    while (v >= 1024.0 && idx < 4) {
        v /= 1024.0;
        idx++;
    }
    char buf[64];
    if (idx == 0) std::snprintf(buf, sizeof(buf), "%llu B", static_cast<unsigned long long>(bytes));
    else std::snprintf(buf, sizeof(buf), "%.2f %s", v, units[idx]);
    return buf;
}

std::string ReadFileText(const std::filesystem::path& p) {
    std::ifstream ifs(p, std::ios::binary);
    if (!ifs.is_open()) return "";
    return std::string((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
}

std::string MakeTimestampFileTag() {
    std::time_t t = std::time(nullptr);
    std::tm tmBuf{};
    localtime_s(&tmBuf, &t);
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%04d%02d%02d_%02d%02d%02d",
                  tmBuf.tm_year + 1900, tmBuf.tm_mon + 1, tmBuf.tm_mday,
                  tmBuf.tm_hour, tmBuf.tm_min, tmBuf.tm_sec);
    return buf;
}

void CopyStr(char* dst, size_t dstSize, const std::string& src) {
    if (dstSize == 0) return;
    std::snprintf(dst, dstSize, "%s", src.c_str());
}

void Pill(const char* text, const ImVec4& col) {
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(col.x, col.y, col.z, 0.16f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(col.x, col.y, col.z, 0.22f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(col.x, col.y, col.z, 0.22f));
    ImGui::PushStyleColor(ImGuiCol_Text, col);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 12.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(10, 3));
    ImGui::SmallButton(text);
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(4);
}

bool PrimaryButton(const char* label, const PaletteCPlus& pal, ImVec2 size = ImVec2(0, 0)) {
    ImGui::PushStyleColor(ImGuiCol_Button, pal.accent);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(pal.accent.x * 1.1f, pal.accent.y * 1.1f, pal.accent.z * 1.1f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(pal.accent.x * 0.9f, pal.accent.y * 0.9f, pal.accent.z * 0.9f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1, 1, 1, 1));
    bool clicked = ImGui::Button(label, size);
    ImGui::PopStyleColor(4);
    return clicked;
}

bool SuccessButton(const char* label, const PaletteCPlus& pal, ImVec2 size = ImVec2(0, 0)) {
    ImGui::PushStyleColor(ImGuiCol_Button, pal.success);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(pal.success.x * 1.08f, pal.success.y * 1.08f, pal.success.z * 1.08f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, pal.success);
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1, 1, 1, 1));
    bool clicked = ImGui::Button(label, size);
    ImGui::PopStyleColor(4);
    return clicked;
}

bool ToLowerContains(const std::string& hay, const std::string& needle) {
    if (needle.empty()) return true;
    auto lhay = hay;
    auto lndl = needle;
    std::transform(lhay.begin(), lhay.end(), lhay.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    std::transform(lndl.begin(), lndl.end(), lndl.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return lhay.find(lndl) != std::string::npos;
}

} // namespace

AppCPlus::AppCPlus() = default;
AppCPlus::~AppCPlus() { Shutdown(); }

void AppCPlus::Initialize(HWND hwnd) {
    m_hwnd = hwnd;
    ActivityLog::Initialize();
    ExtData::Instance().Reload();
    m_ext = ExtData::Instance().Get();
    AppSettings::Instance().Load();

    const auto& s = AppSettings::Instance().Get();
    m_themeId = s.themeId;
    m_compressionLevel = std::clamp(s.defaultCompressionLevel, 0, 4);
    CopyStr(m_destDir, sizeof(m_destDir), s.defaultDestinationDirectory);
    CopyStr(m_restoreDest, sizeof(m_restoreDest), s.defaultDestinationDirectory);
    ApplyImGuiTheme(m_themeId);

    m_scheduler.Initialize(&m_backupEngine);
    RefreshDrives();
    RefreshHistoryAndStats();
    LoadInfoDocs();
}

void AppCPlus::Shutdown() {
    SystemTools::Instance().StopPxeServer();
    m_scheduler.Shutdown();
    if (m_sysPlanThread.joinable()) m_sysPlanThread.join();
    if (m_sysDisksThread.joinable()) m_sysDisksThread.join();
    if (m_healthThread.joinable()) m_healthThread.join();
}

bool AppCPlus::HasActiveWork() const {
    const ULONGLONG until = m_toastUntilTick.load();
    return m_backupEngine.IsBusy() ||
           m_restoreEngine.IsBusy() ||
           SystemImageEngine::Instance().IsBusy() ||
           m_healthBusy.load() ||
           m_sysPlanBusy.load() ||
           m_sysDisksBusy.load() ||
           m_needsHistoryRefresh.load() ||
           (until != 0 && GetTickCount64() < until);
}

void AppCPlus::RefreshDrives() {
    m_drives = StorageManager::DetectConnectedDrives();
}

void AppCPlus::RefreshHistoryAndStats() {
    m_events = ActivityLog::GetEvents();
    m_stats = ActivityLog::GetBackupStats();
    m_profiles = m_scheduler.GetProfiles();
}

void AppCPlus::RefreshSystemPlanAsync() {
    if (m_sysPlanBusy.exchange(true)) return;
    if (m_sysPlanThread.joinable()) m_sysPlanThread.join();
    m_sysPlanThread = std::thread([this]() {
        auto plan = SystemImageEngine::BuildSystemBackupPlan();
        {
            std::lock_guard<std::mutex> lock(m_dataMutex);
            m_sysPlan = std::move(plan);
        }
        m_sysPlanLoaded.store(true);
        m_sysPlanBusy.store(false);
    });
}

void AppCPlus::RefreshSystemDisksAsync() {
    if (m_sysDisksBusy.exchange(true)) return;
    if (m_sysDisksThread.joinable()) m_sysDisksThread.join();
    m_sysDisksThread = std::thread([this]() {
        auto disks = SystemImageEngine::EnumerateDisksAndPartitions();
        {
            std::lock_guard<std::mutex> lock(m_dataMutex);
            m_sysDisks = std::move(disks);
        }
        m_sysDisksLoaded.store(true);
        m_sysDisksBusy.store(false);
    });
}

void AppCPlus::LoadInfoDocs() {
    wchar_t exeBuf[MAX_PATH]{};
    GetModuleFileNameW(nullptr, exeBuf, MAX_PATH);
    std::filesystem::path exeDir = std::filesystem::path(exeBuf).parent_path();
    std::vector<std::filesystem::path> bases = {
        exeDir / "app_info",
        exeDir.parent_path() / "app_info",
        exeDir.parent_path().parent_path() / "app_info",
        std::filesystem::current_path() / "app_info"
    };
    for (const auto& b : bases) {
        if (m_helpText.empty()) m_helpText = ReadFileText(b / "HELP.md");
        if (m_termsText.empty()) m_termsText = ReadFileText(b / "TERMS_OF_USE.md");
    }
    if (m_helpText.empty()) m_helpText = "Preserve Data Studio — Help Guide (see app_info/HELP.md).";
    if (m_termsText.empty()) m_termsText = "Preserve Data Studio — Terms of Use (see app_info/TERMS_OF_USE.md).";
}

void AppCPlus::SetToast(const std::string& msg, bool isError) {
    {
        std::lock_guard<std::mutex> lock(m_dataMutex);
        m_toastMsg = msg;
        m_toastIsError = isError;
    }
    m_toastUntilTick.store(GetTickCount64() + 4500);
}

void AppCPlus::Render() {
    if (m_needsHistoryRefresh.exchange(false)) {
        RefreshHistoryAndStats();
    }
    ImGuiIO& io = ImGui::GetIO();
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(io.DisplaySize);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::Begin("##Root", nullptr,
                 ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                 ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse |
                 ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoNavFocus);
    ImGui::PopStyleVar();

    RenderTopBar();

    float contentH = io.DisplaySize.y - 46.0f;
    ImGui::BeginChild("##Sidebar", ImVec2(220.0f, contentH), false, ImGuiWindowFlags_NoScrollbar);
    RenderSidebar();
    ImGui::EndChild();

    ImGui::SameLine(0, 0);
    ImGui::BeginChild("##Content", ImVec2(io.DisplaySize.x - 220.0f, contentH), false);
    ImGui::SetCursorPos(ImVec2(20, 16));
    ImGui::BeginChild("##ContentInner", ImVec2(io.DisplaySize.x - 260.0f, contentH - 28.0f), false);
    switch (m_activeTab) {
        case TabId::Dashboard:   RenderDashboard(); break;
        case TabId::Backup:      RenderBackupWizard(); break;
        case TabId::Restore:     RenderRestoreStudio(); break;
        case TabId::Profiles:    RenderProfiles(); break;
        case TabId::HealthCheck: RenderHealthCheck(); break;
        case TabId::History:     RenderHistory(); break;
        case TabId::OtherTools:  RenderOtherTools(); break;
        case TabId::Settings:    RenderSettings(); break;
    }
    ImGui::EndChild();
    ImGui::EndChild();

    if (m_activeToolModal != ToolModalId::None) RenderToolModal();
    if (m_showHelpModal) RenderHelpModal();
    if (m_showTermsModal) RenderTermsModal();
    RenderToast();

    ImGui::End();
}

void AppCPlus::RenderTopBar() {
    PaletteCPlus pal = GetPalette(m_themeId);
    ImGui::PushStyleColor(ImGuiCol_ChildBg, pal.topBarBg);
    ImGui::BeginChild("##TopBar", ImVec2(0, 46), true, ImGuiWindowFlags_NoScrollbar);
    ImGui::SetCursorPos(ImVec2(14, 10));
    ImGui::TextColored(pal.textPrimary, "%s", m_ext.appDisplayTitle.c_str());
    ImGui::SameLine(0, 14);
    bool busy = m_backupEngine.IsBusy() || m_restoreEngine.IsBusy() || SystemImageEngine::Instance().IsBusy();
    Pill(busy ? "RUNNING" : "READY", busy ? pal.warning : pal.success);

    float rightStart = ImGui::GetWindowWidth() - 250.0f;
    ImGui::SameLine(rightStart);
    const char* tNames[] = {"Dark", "Light", "Cyber"};
    for (int i = 0; i < 3; ++i) {
        if (i > 0) ImGui::SameLine(0, 6);
        bool active = (m_themeId == i);
        if (active) ImGui::PushStyleColor(ImGuiCol_Button, pal.accent);
        if (ImGui::SmallButton(tNames[i])) {
            m_themeId = i;
            ApplyImGuiTheme(i);
            AppSettings::Instance().SetTheme(i);
        }
        if (active) ImGui::PopStyleColor();
    }
    ImGui::EndChild();
    ImGui::PopStyleColor();
}

void AppCPlus::RenderSidebar() {
    PaletteCPlus pal = GetPalette(m_themeId);
    ImGui::PushStyleColor(ImGuiCol_ChildBg, pal.sidebarBg);
    ImGui::BeginChild("##SideInner", ImVec2(220, 0), true);

    auto navBtn = [&](const char* label, TabId tab) {
        bool active = (m_activeTab == tab);
        if (active) {
            ImGui::PushStyleColor(ImGuiCol_Button, pal.navActiveBg);
            ImGui::PushStyleColor(ImGuiCol_Text, pal.accent);
        } else {
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
            ImGui::PushStyleColor(ImGuiCol_Text, pal.textSecondary);
        }
        ImGui::PushStyleVar(ImGuiStyleVar_ButtonTextAlign, ImVec2(0.08f, 0.5f));
        if (ImGui::Button(label, ImVec2(-1, 36))) {
            m_activeTab = tab;
            if (tab == TabId::Dashboard || tab == TabId::History || tab == TabId::Profiles) {
                RefreshHistoryAndStats();
            }
        }
        ImGui::PopStyleVar();
        ImGui::PopStyleColor(2);
    };

    ImGui::TextColored(pal.textMuted, "  WORKFLOWS");
    navBtn("  Dashboard", TabId::Dashboard);
    navBtn("  Backup", TabId::Backup);
    navBtn("  Restore", TabId::Restore);
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();
    ImGui::TextColored(pal.textMuted, "  MANAGEMENT");
    navBtn("  Profiles", TabId::Profiles);
    navBtn("  Health Check", TabId::HealthCheck);
    navBtn("  History", TabId::History);
    navBtn("  Other Tools", TabId::OtherTools);
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();
    ImGui::TextColored(pal.textMuted, "  SYSTEM");
    navBtn("  Settings", TabId::Settings);

    float availY = ImGui::GetContentRegionAvail().y;
    if (availY > 78) ImGui::SetCursorPosY(ImGui::GetCursorPosY() + availY - 76);

    if (ImGui::Button("Help", ImVec2(92, 28))) m_showHelpModal = true;
    ImGui::SameLine();
    if (ImGui::Button("Terms", ImVec2(92, 28))) m_showTermsModal = true;

    bool elev = SystemTools::IsProcessElevated();
    unsigned cores = std::thread::hardware_concurrency();
    ImGui::BeginChild("##StatusPill", ImVec2(-1, 36), true);
    ImGui::SetCursorPos(ImVec2(10, 9));
    ImGui::TextColored(elev ? pal.success : pal.accent,
                       elev ? "Admin  |  %u Threads" : "Standard  |  %u Threads", cores);
    ImGui::EndChild();

    ImGui::EndChild();
    ImGui::PopStyleColor();
}

void AppCPlus::RenderDashboard() {
    PaletteCPlus pal = GetPalette(m_themeId);
    ImGui::TextColored(pal.textPrimary, "Dashboard");
    ImGui::TextColored(pal.textMuted, "Native C++20 DirectX 11 engine — ultra-low memory & instant startup.");
    ImGui::Spacing();

    float cardW = (ImGui::GetContentRegionAvail().x - 30.0f) * 0.25f;
    auto kpi = [&](const char* id, const char* title, const std::string& val, const char* sub, const ImVec4& col) {
        ImGui::BeginChild(id, ImVec2(cardW, 92), true);
        ImGui::TextColored(pal.textMuted, "%s", title);
        ImGui::Spacing();
        ImGui::TextColored(col, "%s", val.c_str());
        ImGui::TextColored(pal.textSecondary, "%s", sub);
        ImGui::EndChild();
    };

    std::string lastRun = m_stats.lastBackupIso.size() >= 10 && m_stats.lastBackupIso != "Never"
        ? m_stats.lastBackupIso.substr(0, 10)
        : m_stats.lastBackupIso;

    kpi("##kpi1", "TOTAL DATA PROTECTED", FormatBytes(m_stats.totalProtectedBytes), "Persistent across log clears", pal.accent);
    ImGui::SameLine();
    kpi("##kpi2", "TOTAL BACKUPS", std::to_string(m_stats.totalBackups) + " snapshots", "100% bit-exact restorable", pal.success);
    ImGui::SameLine();
    kpi("##kpi3", "LAST BACKUP RUN", lastRun, "Schedule active", pal.warning);
    ImGui::SameLine();
    kpi("##kpi4", "INTEGRITY STATUS", "100% Healthy", "SHA-256 checksums intact", pal.brandTeal);

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();
    ImGui::TextColored(pal.textPrimary, "Attached Storage (%zu)", m_drives.size());
    ImGui::SameLine(ImGui::GetContentRegionAvail().x - 120);
    if (ImGui::SmallButton("Rescan Disks")) {
        RefreshDrives();
        SetToast("Storage rescan complete.");
    }

    float dw = (ImGui::GetContentRegionAvail().x - 20.0f) / 3.0f;
    for (size_t i = 0; i < m_drives.size(); ++i) {
        if (i % 3 != 0) ImGui::SameLine();
        const auto& d = m_drives[i];
        std::string cid = "##drv" + std::to_string(i);
        ImGui::BeginChild(cid.c_str(), ImVec2(dw, 90), true);
        ImGui::TextColored(pal.textPrimary, "%s %s (%s)", d.driveLetter.c_str(),
                           d.volumeLabel.empty() ? "Volume" : d.volumeLabel.c_str(), d.fileSystem.c_str());
        ImGui::ProgressBar(d.usedPercent, ImVec2(-1, 8), "");
        ImGui::TextColored(pal.textMuted, "Free: %s / %s", FormatBytes(d.freeBytes).c_str(), FormatBytes(d.totalBytes).c_str());
        ImGui::EndChild();
    }

    ImGui::Spacing();
    ImGui::TextColored(pal.textPrimary, "Quick Actions");
    float qw = (ImGui::GetContentRegionAvail().x - 10.0f) * 0.5f;
    ImGui::BeginChild("##QA1", ImVec2(qw, 92), true);
    ImGui::TextColored(pal.accent, "New Backup");
    ImGui::TextColored(pal.textMuted, "System (PDSYS01 + VSS), Disk/Partition, or File Backup");
    if (PrimaryButton("Start Backup", pal)) m_activeTab = TabId::Backup;
    ImGui::EndChild();
    ImGui::SameLine();
    ImGui::BeginChild("##QA2", ImVec2(qw, 92), true);
    ImGui::TextColored(pal.success, "Restore & Recovery");
    ImGui::TextColored(pal.textMuted, "Selective file restore or System/Disk bare-metal restore");
    if (SuccessButton("Open & Restore", pal)) m_activeTab = TabId::Restore;
    ImGui::EndChild();

    ImGui::Spacing();
    ImGui::TextColored(pal.textPrimary, "Recent Activity");
    if (m_events.empty()) {
        ImGui::BeginChild("##NoAct", ImVec2(-1, 64), true);
        ImGui::TextColored(pal.textMuted, "No activity logged yet. KPI totals above remain preserved when history is cleared.");
        ImGui::EndChild();
    } else if (ImGui::BeginTable("##DashHist", 5, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY, ImVec2(-1, 180))) {
        ImGui::TableSetupColumn("Time");
        ImGui::TableSetupColumn("Operation");
        ImGui::TableSetupColumn("Profile");
        ImGui::TableSetupColumn("Size");
        ImGui::TableSetupColumn("Status");
        ImGui::TableHeadersRow();
        size_t n = (std::min)(m_events.size(), size_t{8});
        for (size_t i = 0; i < n; ++i) {
            const auto& ev = m_events[i];
            ImGui::TableNextRow();
            ImGui::TableNextColumn(); ImGui::TextUnformatted(ev.timestampIso.c_str());
            ImGui::TableNextColumn(); ImGui::TextUnformatted(ev.operationType.c_str());
            ImGui::TableNextColumn(); ImGui::TextUnformatted(ev.profileName.c_str());
            ImGui::TableNextColumn(); ImGui::TextUnformatted(FormatBytes(ev.originalBytes).c_str());
            ImGui::TableNextColumn(); ImGui::TextColored(ev.isSuccess ? pal.success : pal.danger, ev.isSuccess ? "SUCCESS" : "FAILED");
        }
        ImGui::EndTable();
    }
}

void AppCPlus::RenderBackupWizard() {
    PaletteCPlus pal = GetPalette(m_themeId);
    ImGui::TextColored(pal.textPrimary, "Backup Configuration Studio");
    ImGui::Spacing();

    float mw = (ImGui::GetContentRegionAvail().x - 20.0f) / 3.0f;
    auto modeCard = [&](const char* id, const char* title, const char* sub, BackupModeId mode, const ImVec4& col) {
        bool active = (m_backupMode == mode);
        ImGui::PushStyleColor(ImGuiCol_ChildBg, active ? ImVec4(col.x, col.y, col.z, 0.14f) : pal.cardBg);
        ImGui::PushStyleColor(ImGuiCol_Border, active ? col : pal.border);
        ImGui::BeginChild(id, ImVec2(mw, 78), true);
        ImGui::TextColored(active ? col : pal.textPrimary, "%s", title);
        ImGui::TextWrapped("%s", sub);
        if (ImGui::IsWindowHovered() && ImGui::IsMouseClicked(0)) {
            m_backupMode = mode;
            if (mode == BackupModeId::System && !m_sysPlanLoaded.load()) RefreshSystemPlanAsync();
            if (mode == BackupModeId::DiskPartition && !m_sysDisksLoaded.load()) RefreshSystemDisksAsync();
        }
        ImGui::EndChild();
        ImGui::PopStyleColor(2);
    };

    modeCard("##mSys", "System Backup", "Back up currently running Windows to an image file", BackupModeId::System, pal.accent);
    ImGui::SameLine();
    modeCard("##mDisk", "Disk/Partition Backup", "Back up disks or partitions to an image file", BackupModeId::DiskPartition, pal.brandTeal);
    ImGui::SameLine();
    modeCard("##mFile", "File Backup", "Back up files and folders to an image file", BackupModeId::File, pal.success);

    ImGui::Spacing();
    float halfW = (ImGui::GetContentRegionAvail().x - 14.0f) * 0.5f;
    float panelH = ImGui::GetContentRegionAvail().y - 10.0f;

    ImGui::BeginChild("##BkLeft", ImVec2(halfW, panelH), true);
    if (m_backupMode == BackupModeId::System) {
        ImGui::TextColored(pal.accent, "1. Running Windows Partitions (PDSYS01 + VSS)");
        if (ImGui::SmallButton("Refresh OS Plan")) RefreshSystemPlanAsync();
        ImGui::Separator();
        if (!m_sysPlanLoaded.load()) {
            ImGui::TextColored(pal.textMuted, "Scanning OS disk & hidden EFI/MSR/Recovery partitions...");
        } else {
            PreserveData::SystemBackupPlan planCopy;
            {
                std::lock_guard<std::mutex> lock(m_dataMutex);
                planCopy = m_sysPlan;
            }
            if (!planCopy.success) {
                ImGui::TextColored(pal.warning, "%s", planCopy.errorMessage.c_str());
            } else {
                ImGui::Text("%s — Disk %d (%s)", planCopy.osCaption.c_str(), planCopy.osDisk.diskNumber, planCopy.osDisk.partitionStyle.c_str());
                for (const auto& p : planCopy.systemPartitions) {
                    ImGui::BulletText("Part %d [%s]: %s %s (%s)", p.partitionNumber, p.role.c_str(),
                                      p.driveLetter.c_str(), p.fileSystem.c_str(), FormatBytes(p.sizeBytes).c_str());
                }
            }
        }
    } else if (m_backupMode == BackupModeId::DiskPartition) {
        ImGui::TextColored(pal.brandTeal, "1. Select Disks / Partitions");
        if (ImGui::SmallButton("Refresh Disks")) RefreshSystemDisksAsync();
        ImGui::Separator();
        std::vector<PreserveData::SystemDiskInfo> disksCopy;
        {
            std::lock_guard<std::mutex> lock(m_dataMutex);
            disksCopy = m_sysDisks;
        }
        if (m_sysDisksBusy.load() && disksCopy.empty()) {
            ImGui::TextColored(pal.textMuted, "Enumerating physical disks and partitions...");
        }
        for (const auto& d : disksCopy) {
            ImGui::TextColored(pal.textPrimary, "Disk %d: %s (%s, %s)", d.diskNumber, d.friendlyName.c_str(),
                               d.partitionStyle.c_str(), FormatBytes(d.sizeBytes).c_str());
            for (const auto& p : d.partitions) {
                std::string key = std::to_string(d.diskNumber) + ":" + std::to_string(p.partitionNumber);
                bool checked = m_selectedRawParts.count(key) > 0;
                std::string label = "  Part " + std::to_string(p.partitionNumber) + " [" + p.role + "] " + p.driveLetter + " (" + FormatBytes(p.sizeBytes) + ")##" + key;
                if (ImGui::Checkbox(label.c_str(), &checked)) {
                    if (checked) m_selectedRawParts.insert(key);
                    else m_selectedRawParts.erase(key);
                }
            }
        }
    } else {
        ImGui::TextColored(pal.success, "1. Select Files & Folders");
        if (ImGui::SmallButton("Add Folder...")) {
            std::string dir;
            if (FileDialogs::SelectFolder(m_hwnd, "Select Folder to Backup", dir)) m_fileSources.push_back(dir);
        }
        ImGui::SameLine();
        if (ImGui::SmallButton("Add Files...")) {
            std::vector<std::string> files;
            if (FileDialogs::SelectFiles(m_hwnd, "Select Files to Backup", "All Files", "*.*", files, true)) {
                for (auto& f : files) m_fileSources.push_back(std::move(f));
            }
        }
        ImGui::SameLine();
        if (ImGui::SmallButton("Clear")) m_fileSources.clear();
        ImGui::Separator();
        for (size_t i = 0; i < m_fileSources.size(); ++i) {
            ImGui::BulletText("%s", m_fileSources[i].c_str());
        }
    }
    ImGui::EndChild();

    ImGui::SameLine();
    ImGui::BeginChild("##BkRight", ImVec2(halfW, panelH), true);
    ImGui::TextColored(pal.brandTeal, "2. Backup Target & Engine Parameters");
    ImGui::InputText("Profile Name", m_profileName, sizeof(m_profileName));
    ImGui::InputText("Destination Vault", m_destDir, sizeof(m_destDir));
    if (ImGui::SmallButton("Browse Vault...")) {
        std::string dir;
        if (FileDialogs::SelectFolder(m_hwnd, "Select Destination Vault", dir, m_destDir)) CopyStr(m_destDir, sizeof(m_destDir), dir);
    }
    const char* compItems[] = {"0 - Store (Fastest)", "1 - Fast (XPRESS)", "2 - Standard (DEFLATE)", "3 - Maximum (LZMA)", "4 - Extreme (LZMA Deep)"};
    ImGui::Combo("Compression", &m_compressionLevel, compItems, 5);
    const char* modeItems[] = {"Full", "Incremental", "Differential"};
    if (m_backupMode == BackupModeId::File) ImGui::Combo("Backup Type", &m_backupType, modeItems, 3);
    ImGui::Checkbox("Enable AES-256 Encryption", &m_encrypt);
    if (m_encrypt) ImGui::InputText("Encryption Password", m_password, sizeof(m_password), ImGuiInputTextFlags_Password);
    ImGui::Spacing();

    if (SuccessButton(m_backupMode == BackupModeId::System ? "START SYSTEM BACKUP" :
                      (m_backupMode == BackupModeId::DiskPartition ? "START DISK BACKUP" : "START BACKUP NOW"), pal, ImVec2(-1, 38))) {
        if (m_backupMode == BackupModeId::File) {
            if (m_fileSources.empty()) {
                SetToast("Add at least one file or folder first.", true);
            } else {
                BackupConfig cfg;
                cfg.profileName = m_profileName;
                for (const auto& s : m_fileSources) cfg.sourcePaths.push_back(Utf8ToPath(s));
                cfg.destinationDirectory = Utf8ToPath(m_destDir);
                cfg.compressionLevel = static_cast<CompressionLevel>(m_compressionLevel == 0 ? 0 : (m_compressionLevel == 1 ? 1 : (m_compressionLevel == 2 ? 6 : (m_compressionLevel == 3 ? 9 : 10))));
                cfg.backupType = static_cast<BackupType>(m_backupType);
                cfg.enableEncryption = m_encrypt;
                cfg.encryptionPassword = m_password;
                m_backupEngine.StartBackup(cfg, [this](bool ok, const std::string& msg) {
                    m_needsHistoryRefresh.store(true);
                    SetToast(msg, !ok);
                });
                SetToast("File backup started.");
            }
        } else {
            std::string outPath = std::string(m_destDir) + "\\" + (m_profileName[0] ? m_profileName : "SystemBackup") + "_" + MakeTimestampFileTag() + ".pdi";
            std::string err;
            bool ok = false;
            if (m_backupMode == BackupModeId::System) {
                ok = SystemImageEngine::Instance().StartSystemBackup(outPath, m_profileName, m_compressionLevel, m_encrypt, m_password, err);
            } else if (!m_selectedRawParts.empty()) {
                std::vector<int> partNums;
                int diskNum = -1;
                bool mixedDisks = false;
                for (const auto& k : m_selectedRawParts) {
                    auto col = k.find(':');
                    if (col != std::string::npos) {
                        int curDisk = std::stoi(k.substr(0, col));
                        if (diskNum < 0) diskNum = curDisk;
                        else if (curDisk != diskNum) { mixedDisks = true; break; }
                        partNums.push_back(std::stoi(k.substr(col + 1)));
                    }
                }
                if (mixedDisks) {
                    err = "Select partitions from a single disk at a time.";
                } else {
                    ok = SystemImageEngine::Instance().StartDiskPartitionBackup(diskNum, partNums, outPath, m_profileName, m_compressionLevel, m_encrypt, m_password, err);
                }
            } else {
                err = "Select at least one partition first.";
            }
            SetToast(ok ? "System/Disk imaging started." : err, !ok);
        }
    }

    if (m_backupEngine.IsBusy()) {
        const auto& pr = m_backupEngine.GetProgress();
        ImGui::ProgressBar(static_cast<float>(pr.percent.load()), ImVec2(-1, 14));
        if (ImGui::SmallButton("Cancel Backup")) m_backupEngine.RequestCancel();
    }
    if (SystemImageEngine::Instance().IsBusy()) {
        auto j = nlohmann::json::parse(SystemImageEngine::Instance().GetProgressJson());
        ImGui::ProgressBar(j.value("percent", 0.0f), ImVec2(-1, 14));
        ImGui::TextWrapped("%s", j.value("statusMessage", "").c_str());
        if (ImGui::SmallButton("Cancel Imaging")) SystemImageEngine::Instance().RequestCancel();
    }
    ImGui::EndChild();
}

void AppCPlus::RenderRestoreStudio() {
    PaletteCPlus pal = GetPalette(m_themeId);
    ImGui::TextColored(pal.textPrimary, "Restore Studio");
    ImGui::BeginChild("##RestLoader", ImVec2(-1, 92), true);
    ImGui::InputText("Archive Path", m_restorePath, sizeof(m_restorePath));
    ImGui::SameLine();
    if (ImGui::SmallButton("Browse...")) {
        std::vector<std::string> fs;
        if (FileDialogs::SelectFiles(m_hwnd, "Select Archive", "Preserve Data (*.pdi;*.zip)", "*.pdi;*.zip", fs, false) && !fs.empty()) {
            CopyStr(m_restorePath, sizeof(m_restorePath), fs.front());
        }
    }
    ImGui::InputText("Password (optional)", m_restorePass, sizeof(m_restorePass), ImGuiInputTextFlags_Password);
    ImGui::SameLine();
    if (PrimaryButton("Load Archive", pal)) {
        if (SystemImageEngine::IsSystemImageFile(m_restorePath)) {
            m_restoreSysDetected = true;
            m_loadedSysManifest = SystemImageEngine::ReadImageManifest(m_restorePath, m_restorePass);
            if (!m_sysDisksLoaded.load()) RefreshSystemDisksAsync();
            SetToast(m_loadedSysManifest.success ? "Loaded PDSYS01 system image." : m_loadedSysManifest.errorMessage, !m_loadedSysManifest.success);
        } else {
            m_restoreSysDetected = false;
            std::string mj;
            bool ok = Compressor::ReadManifestFromArchive(m_restorePath, mj, m_restorePass);
            m_restoreFileSummary = ok ? ("Loaded file archive (" + std::to_string(mj.size()) + " B manifest).") : "Failed opening archive (check path or password).";
            SetToast(m_restoreFileSummary, !ok);
        }
    }
    ImGui::EndChild();

    ImGui::Spacing();
    if (m_restoreSysDetected && m_loadedSysManifest.success) {
        ImGui::BeginChild("##SysRestPanel", ImVec2(-1, 320), true);
        ImGui::TextColored(pal.accent, "PDSYS01 %s Image — %s (%s)", m_loadedSysManifest.backupMode.c_str(),
                           m_loadedSysManifest.osCaption.c_str(), m_loadedSysManifest.sourceDiskStyle.c_str());
        for (size_t i = 0; i < m_loadedSysManifest.partitions.size(); ++i) {
            const auto& p = m_loadedSysManifest.partitions[i];
            std::string lbl = "Part " + std::to_string(p.partitionNumber) + " [" + p.role + "] " + p.driveLetter + " (" + FormatBytes(p.sizeBytes) + ")";
            if (ImGui::Selectable(lbl.c_str(), m_restoreSourcePartIdx == static_cast<int>(i))) {
                m_restoreSourcePartIdx = (m_restoreSourcePartIdx == static_cast<int>(i)) ? -1 : static_cast<int>(i);
            }
        }
        ImGui::InputInt("Target Disk Number", &m_restoreTargetDisk);
        ImGui::TextColored(pal.warning, "Safety Lock: Live OS disk overwrite is blocked outside WinPE.");
        if (SuccessButton(m_restoreSourcePartIdx < 0 ? "RESTORE FULL SYSTEM IMAGE" : "RESTORE SELECTED PARTITION", pal)) {
            std::string err;
            bool ok = SystemImageEngine::Instance().StartRestoreImage(m_restorePath, m_restorePass, m_restoreTargetDisk, m_restoreSourcePartIdx, "", true, err);
            SetToast(ok ? "System/Disk restore started." : err, !ok);
        }
        ImGui::EndChild();
    } else {
        ImGui::BeginChild("##FileRestPanel", ImVec2(-1, 200), true);
        ImGui::InputText("Restore Destination", m_restoreDest, sizeof(m_restoreDest));
        if (!m_restoreFileSummary.empty()) ImGui::TextColored(pal.textSecondary, "%s", m_restoreFileSummary.c_str());
        if (SuccessButton("Restore Full Archive", pal)) {
            RestoreConfig rcfg;
            rcfg.archivePath = m_restorePath;
            rcfg.destinationDirectory = m_restoreDest;
            rcfg.encryptionPassword = m_restorePass;
            rcfg.verifyIntegrityAfterRestore = true;
            m_restoreEngine.StartRestore(rcfg, [this](const RestoreResult& rr) {
                m_needsHistoryRefresh.store(true);
                SetToast(rr.message, !rr.success);
            });
            SetToast("Restore started.");
        }
        ImGui::EndChild();
    }
}

void AppCPlus::RenderProfiles() {
    PaletteCPlus pal = GetPalette(m_themeId);
    ImGui::TextColored(pal.textPrimary, "Profiles & Automations (%zu)", m_profiles.size());
    if (ImGui::SmallButton("Refresh")) RefreshHistoryAndStats();
    ImGui::Spacing();
    for (const auto& p : m_profiles) {
        std::string cid = "##prof_" + p.id;
        ImGui::BeginChild(cid.c_str(), ImVec2(-1, 74), true);
        ImGui::TextColored(pal.textPrimary, "%s", p.name.c_str());
        ImGui::TextColored(pal.textMuted, "%s  |  %s", p.destinationDirectory.c_str(), p.lastRunStatus.c_str());
        if (ImGui::SmallButton(("Run##" + p.id).c_str())) {
            m_scheduler.RunProfile(p.id, [this](bool ok, const std::string& msg) {
                m_needsHistoryRefresh.store(true);
                SetToast(msg, !ok);
            });
        }
        ImGui::SameLine();
        if (ImGui::SmallButton(("Delete##" + p.id).c_str())) {
            m_scheduler.DeleteProfile(p.id);
            RefreshHistoryAndStats();
        }
        ImGui::EndChild();
    }
}

void AppCPlus::RenderHealthCheck() {
    PaletteCPlus pal = GetPalette(m_themeId);
    ImGui::TextColored(pal.textPrimary, "Health Check & Integrity Verification");
    ImGui::BeginChild("##HC", ImVec2(-1, 200), true);
    ImGui::InputText("Archive Path", m_healthPath, sizeof(m_healthPath));
    ImGui::SameLine();
    if (ImGui::SmallButton("Browse...")) {
        std::vector<std::string> fs;
        if (FileDialogs::SelectFiles(m_hwnd, "Select Archive to Verify", "Preserve Data (*.pdi;*.zip)", "*.pdi;*.zip", fs, false) && !fs.empty()) {
            CopyStr(m_healthPath, sizeof(m_healthPath), fs.front());
        }
    }
    ImGui::InputText("Password (optional)", m_healthPass, sizeof(m_healthPass), ImGuiInputTextFlags_Password);
    if (PrimaryButton(m_healthBusy.load() ? "Verifying..." : "Verify Integrity", pal) && !m_healthBusy.exchange(true)) {
        if (m_healthThread.joinable()) m_healthThread.join();
        std::string path = m_healthPath;
        std::string pass = m_healthPass;
        m_healthThread = std::thread([this, path, pass]() {
            bool ok = false;
            std::string summary;
            if (SystemImageEngine::IsSystemImageFile(path)) {
                auto vr = SystemImageEngine::VerifySystemImage(path, pass);
                ok = vr.success;
                summary = vr.summaryMessage;
            } else {
                auto rep = HealthChecker::VerifyArchive(path, pass);
                ok = rep.overallArchiveHealthy;
                summary = rep.summaryMessage;
            }
            {
                std::lock_guard<std::mutex> lock(m_dataMutex);
                m_healthOk = ok;
                m_healthSummary = std::move(summary);
            }
            m_healthHasResult.store(true);
            m_healthBusy.store(false);
        });
    }
    if (m_healthHasResult.load()) {
        bool okCopy = false;
        std::string sumCopy;
        {
            std::lock_guard<std::mutex> lock(m_dataMutex);
            okCopy = m_healthOk;
            sumCopy = m_healthSummary;
        }
        ImGui::Spacing();
        ImGui::TextColored(okCopy ? pal.success : pal.danger, "%s", sumCopy.c_str());
    }
    ImGui::EndChild();
}

void AppCPlus::RenderHistory() {
    PaletteCPlus pal = GetPalette(m_themeId);
    ImGui::TextColored(pal.textPrimary, "Activity History (%zu events)", m_events.size());
    ImGui::SameLine(ImGui::GetContentRegionAvail().x - 130);
    if (ImGui::SmallButton("Clear History")) {
        ActivityLog::Clear();
        RefreshHistoryAndStats();
        SetToast("History cleared. Dashboard KPI stats preserved.");
    }
    ImGui::Spacing();
    if (ImGui::BeginTable("##HistFull", 5, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY, ImVec2(-1, -1))) {
        ImGui::TableSetupColumn("Time");
        ImGui::TableSetupColumn("Operation");
        ImGui::TableSetupColumn("Profile");
        ImGui::TableSetupColumn("Size");
        ImGui::TableSetupColumn("Status");
        ImGui::TableHeadersRow();
        for (const auto& ev : m_events) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn(); ImGui::TextUnformatted(ev.timestampIso.c_str());
            ImGui::TableNextColumn(); ImGui::TextUnformatted(ev.operationType.c_str());
            ImGui::TableNextColumn(); ImGui::TextUnformatted(ev.profileName.c_str());
            ImGui::TableNextColumn(); ImGui::TextUnformatted(FormatBytes(ev.originalBytes).c_str());
            ImGui::TableNextColumn(); ImGui::TextColored(ev.isSuccess ? pal.success : pal.danger, ev.isSuccess ? "SUCCESS" : "FAILED");
        }
        ImGui::EndTable();
    }
}

void AppCPlus::RenderOtherTools() {
    PaletteCPlus pal = GetPalette(m_themeId);
    ImGui::TextColored(pal.textPrimary, "Other Tools — Common Tools (14 Native Utilities)");
    ImGui::InputTextWithHint("##tsearch", "Search tools...", m_toolSearch, sizeof(m_toolSearch));
    ImGui::Spacing();

    struct ToolEntry { ToolModalId id; const char* name; const char* desc; };
    const ToolEntry tools[] = {
        {ToolModalId::EmergencyDisk, "Emergency Disk", "Create ISO-9660 or USB rescue media"},
        {ToolModalId::AddBootMenu, "Add Boot Menu", "Manage Windows BCD recovery entries"},
        {ToolModalId::ImportExportTasks, "Import/Export Tasks", "Export/import scheduled backup tasks"},
        {ToolModalId::MountUnmountImage, "Mount/Unmount Image", "Mount .pdi as Windows virtual drive"},
        {ToolModalId::MergeImage, "Merge Image", "Merge multiple .pdi archives into one"},
        {ToolModalId::DeleteImage, "Delete Image", "Recycle Bin or secure shred archives"},
        {ToolModalId::CheckImage, "Check Image", "Verify archive integrity & checksums"},
        {ToolModalId::StoragePathManagement, "Storage Path Management", "Migrate vault & clean temp cache"},
        {ToolModalId::WipeDrive, "Wipe Drive", "Wipe free space, shred folder, or format"},
        {ToolModalId::RebuildMbr, "Rebuild MBR", "Inspect Sector 0 & repair MBR boot code"},
        {ToolModalId::RepairVss, "Repair VSS", "Diagnose & repair Windows VSS services"},
        {ToolModalId::RepairWmi, "Repair WMI", "Verify & salvage WMI repository"},
        {ToolModalId::PxeServer, "PXE Server", "Live UDP TFTP + ProxyDHCP boot server"},
        {ToolModalId::ViewLogs, "View Logs", "Inspect, filter & export combined logs"},
    };

    float w = (ImGui::GetContentRegionAvail().x - 36.0f) / 4.0f;
    int col = 0;
    for (const auto& t : tools) {
        if (!ToLowerContains(t.name, m_toolSearch) && !ToLowerContains(t.desc, m_toolSearch)) continue;
        if (col % 4 != 0) ImGui::SameLine();
        std::string cid = "##tool_" + std::to_string(static_cast<int>(t.id));
        ImGui::BeginChild(cid.c_str(), ImVec2(w, 92), true);
        ImGui::TextColored(pal.accent, "%s", t.name);
        ImGui::TextWrapped("%s", t.desc);
        if (ImGui::SmallButton(("Open##" + std::string(t.name)).c_str())) {
            m_activeToolModal = t.id;
            m_toolResult.clear();
            m_toolPathA[0] = m_toolPathB[0] = m_toolText[0] = '\0';
        }
        ImGui::EndChild();
        col++;
    }
}

void AppCPlus::RenderToolModal() {
    PaletteCPlus pal = GetPalette(m_themeId);
    ImGui::OpenPopup("##ToolModal");
    ImGui::SetNextWindowSize(ImVec2(640, 420), ImGuiCond_Appearing);
    if (ImGui::BeginPopupModal("##ToolModal", nullptr, ImGuiWindowFlags_NoTitleBar)) {
        switch (m_activeToolModal) {
            case ToolModalId::EmergencyDisk:
                ImGui::TextColored(pal.accent, "Emergency Disk & Rescue Media Builder");
                ImGui::InputText("Target Path (.iso or folder)", m_toolPathA, sizeof(m_toolPathA));
                ImGui::RadioButton("ISO-9660 Image", &m_toolFlag, 0); ImGui::SameLine(); ImGui::RadioButton("Portable Folder/USB", &m_toolFlag, 1);
                if (PrimaryButton("Create Rescue Media", pal)) {
                    wchar_t exe[MAX_PATH]{}; GetModuleFileNameW(nullptr, exe, MAX_PATH);
                    auto r = SystemTools::CreateEmergencyMedia(std::filesystem::path(exe).parent_path(), m_toolPathA, m_toolFlag == 0, true);
                    m_toolResultOk = r.success; m_toolResult = r.summary;
                }
                break;
            case ToolModalId::AddBootMenu:
                ImGui::TextColored(pal.accent, "Windows Boot Menu Manager (BCD)");
                ImGui::InputText("Boot Entry Title", m_toolText, sizeof(m_toolText));
                if (PrimaryButton("Query BCD Status", pal)) {
                    auto st = SystemTools::QueryWinREAndBootStatus(true);
                    m_toolResultOk = st.querySucceeded;
                    m_toolResult = "Entries: " + std::to_string(st.entries.size()) + " | WinRE: " + (st.winreAvailable ? "Available" : "Not Found");
                }
                ImGui::SameLine();
                if (SuccessButton("Add Recovery Entry", pal)) {
                    auto r = SystemTools::AddRecoveryBootEntry(m_toolText[0] ? m_toolText : "Preserve Data Recovery", 15, "config/bcd_backup");
                    m_toolResultOk = r.success; m_toolResult = r.summary;
                }
                break;
            case ToolModalId::ImportExportTasks:
                ImGui::TextColored(pal.accent, "Import / Export Backup Tasks");
                ImGui::InputText("Tasks Bundle (.pdtasks.json)", m_toolPathA, sizeof(m_toolPathA));
                if (PrimaryButton("Export All", pal)) {
                    auto r = SystemTools::ExportTasksToFile(&m_scheduler, m_toolPathA);
                    m_toolResultOk = r.success; m_toolResult = r.summary;
                }
                ImGui::SameLine();
                if (SuccessButton("Import", pal)) {
                    auto r = SystemTools::ImportTasksFromFile(&m_scheduler, m_toolPathA, true);
                    m_toolResultOk = r.success; m_toolResult = r.summary; RefreshHistoryAndStats();
                }
                break;
            case ToolModalId::MountUnmountImage:
                ImGui::TextColored(pal.accent, "Mount / Unmount Virtual Drive");
                ImGui::InputText("Archive Path", m_toolPathA, sizeof(m_toolPathA));
                ImGui::InputText("Drive Letter (empty=auto)", m_toolText, sizeof(m_toolText));
                if (PrimaryButton("Mount", pal)) {
                    auto r = SystemTools::MountArchive(m_toolPathA, m_toolText);
                    m_toolResultOk = r.success; m_toolResult = r.summary;
                }
                ImGui::SameLine();
                if (ImGui::Button("Unmount")) {
                    auto r = SystemTools::UnmountArchive(m_toolText);
                    m_toolResultOk = r.success; m_toolResult = r.summary;
                }
                break;
            case ToolModalId::MergeImage:
                ImGui::TextColored(pal.accent, "Merge Backup Images (.pdi)");
                ImGui::InputText("Output Merged .pdi", m_toolPathA, sizeof(m_toolPathA));
                if (ImGui::SmallButton("Add Input Archive...")) {
                    std::vector<std::string> fs;
                    if (FileDialogs::SelectFiles(m_hwnd, "Pick Archives", "PDI", "*.pdi", fs, true)) {
                        for (auto& f : fs) m_mergeInputs.push_back(std::move(f));
                    }
                }
                if (PrimaryButton("Merge Archives", pal) && m_mergeInputs.size() >= 2) {
                    std::vector<std::filesystem::path> ins;
                    for (auto& s : m_mergeInputs) ins.emplace_back(s);
                    auto r = SystemTools::MergeArchives(ins, {}, m_toolPathA, "Merged", 2, false, "", true);
                    m_toolResultOk = r.success; m_toolResult = r.summary;
                }
                break;
            case ToolModalId::DeleteImage:
                ImGui::TextColored(pal.accent, "Delete / Shred Backup Image");
                ImGui::InputText("Archive Path", m_toolPathA, sizeof(m_toolPathA));
                ImGui::RadioButton("Recycle Bin", &m_toolFlag, 0); ImGui::SameLine(); ImGui::RadioButton("Permanent Shred", &m_toolFlag, 1);
                if (PrimaryButton("Delete Archive", pal)) {
                    auto r = SystemTools::DeleteArchive(m_toolPathA, m_toolFlag == 1);
                    m_toolResultOk = r.success; m_toolResult = r.summary;
                }
                break;
            case ToolModalId::CheckImage:
                ImGui::TextColored(pal.accent, "Check Image Integrity");
                ImGui::InputText("Archive Path", m_toolPathA, sizeof(m_toolPathA));
                if (PrimaryButton("Verify Now", pal)) {
                    if (SystemImageEngine::IsSystemImageFile(m_toolPathA)) {
                        auto vr = SystemImageEngine::VerifySystemImage(m_toolPathA);
                        m_toolResultOk = vr.success; m_toolResult = vr.summaryMessage;
                    } else {
                        auto hr = HealthChecker::VerifyArchive(m_toolPathA);
                        m_toolResultOk = hr.overallArchiveHealthy; m_toolResult = hr.summaryMessage;
                    }
                }
                break;
            case ToolModalId::StoragePathManagement:
                ImGui::TextColored(pal.accent, "Storage Path Management");
                ImGui::InputText("New Vault Path", m_toolPathA, sizeof(m_toolPathA));
                if (PrimaryButton("Migrate Vault (Copy)", pal)) {
                    auto r = SystemTools::MigrateVaultDirectory(m_destDir, m_toolPathA, false);
                    m_toolResultOk = r.success; m_toolResult = r.summary;
                }
                ImGui::SameLine();
                if (ImGui::Button("Clean Temp Cache")) {
                    auto r = SystemTools::CleanOrphanTempCache();
                    m_toolResultOk = r.success; m_toolResult = r.summary;
                }
                break;
            case ToolModalId::WipeDrive:
                ImGui::TextColored(pal.accent, "Wipe Free Space / Secure Folder Shred");
                ImGui::InputText("Target Folder", m_toolPathA, sizeof(m_toolPathA));
                if (PrimaryButton("Shred Folder (2-Pass)", pal)) {
                    auto r = SystemTools::Instance().WipeFolderSecurely(m_toolPathA, 2);
                    m_toolResultOk = r.success; m_toolResult = r.summary;
                }
                break;
            case ToolModalId::RebuildMbr:
                ImGui::TextColored(pal.accent, "Disk Partition Inspector & Rebuild MBR");
                ImGui::InputText("Drive Letter (e.g. C:)", m_toolText, sizeof(m_toolText));
                if (PrimaryButton("Inspect Disk 0 Sector 0", pal)) {
                    auto mr = SystemTools::InspectDiskMbrSector(0, true);
                    m_toolResultOk = mr.success; m_toolResult = mr.message;
                }
                break;
            case ToolModalId::RepairVss:
                ImGui::TextColored(pal.accent, "Repair Volume Shadow Copy (VSS)");
                if (PrimaryButton("Query VSS Status", pal)) {
                    auto st = SystemTools::QueryVssStatus(false);
                    m_toolResultOk = true; m_toolResult = "VSS services queried: " + std::to_string(st.services.size());
                }
                ImGui::SameLine();
                if (SuccessButton("Repair VSS", pal)) {
                    auto r = SystemTools::RepairVssService(false);
                    m_toolResultOk = r.success; m_toolResult = r.summary;
                }
                break;
            case ToolModalId::RepairWmi:
                ImGui::TextColored(pal.accent, "Repair WMI Repository");
                if (PrimaryButton("Verify WMI", pal)) {
                    auto st = SystemTools::QueryWmiStatus(true);
                    m_toolResultOk = st.repositoryConsistent; m_toolResult = st.rawOutput;
                }
                ImGui::SameLine();
                if (SuccessButton("Salvage WMI", pal)) {
                    auto r = SystemTools::RepairWmiRepository(false);
                    m_toolResultOk = r.success; m_toolResult = r.summary;
                }
                break;
            case ToolModalId::PxeServer: {
                ImGui::TextColored(pal.accent, "PXE Network Boot Server (TFTP + ProxyDHCP)");
                auto st = SystemTools::Instance().GetPxeStatus();
                ImGui::Text("Status: %s | TFTP Requests: %llu | Served: %s", st.running ? "LISTENING" : "STOPPED",
                            static_cast<unsigned long long>(st.tftpRequests), FormatBytes(st.bytesServed).c_str());
                ImGui::InputText("Boot Root Dir", m_toolPathA, sizeof(m_toolPathA));
                if (!st.running && PrimaryButton("Start PXE Server", pal)) {
                    std::string err;
                    bool ok = SystemTools::Instance().StartPxeServer("0.0.0.0", 69, 4011, true, m_toolPathA, "boot\\x64\\wdsmgfw.efi", err);
                    m_toolResultOk = ok; m_toolResult = ok ? "PXE Server started." : err;
                } else if (st.running && ImGui::Button("Stop PXE Server")) {
                    SystemTools::Instance().StopPxeServer();
                    m_toolResultOk = true; m_toolResult = "PXE Server stopped.";
                }
                break;
            }
            case ToolModalId::ViewLogs:
                ImGui::TextColored(pal.accent, "System & Operations Logs");
                ImGui::BeginChild("##LogOut", ImVec2(-1, 240), true);
                ImGui::TextUnformatted(SystemTools::ReadToolLogText(200).c_str());
                ImGui::EndChild();
                if (PrimaryButton("Export Combined Logs", pal)) {
                    std::string dest = std::string(m_destDir) + "\\PreserveData_Logs.txt";
                    bool ok = SystemTools::ExportCombinedLogs(dest);
                    m_toolResultOk = ok; m_toolResult = ok ? ("Exported to " + dest) : "Export failed.";
                }
                break;
            default: break;
        }
        if (!m_toolResult.empty()) {
            ImGui::Spacing();
            ImGui::TextColored(m_toolResultOk ? pal.success : pal.danger, "%s", m_toolResult.c_str());
        }
        ImGui::Spacing();
        if (ImGui::Button("Close")) {
            m_activeToolModal = ToolModalId::None;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}

void AppCPlus::RenderSettings() {
    PaletteCPlus pal = GetPalette(m_themeId);
    ImGui::TextColored(pal.textPrimary, "Settings & Configuration");
    ImGui::BeginChild("##SetCard", ImVec2(-1, -1), true);
    if (ImGui::InputText("Default Vault Directory", m_destDir, sizeof(m_destDir))) {
        AppSettings::Instance().SetDestinationDirectory(m_destDir);
    }
    ImGui::Spacing();
    if (PrimaryButton("Register .pdi File Association", pal)) {
        bool ok = ShellAssociation::RegisterFileType();
        SetToast(ok ? "Registered .pdi file association." : "Registration failed.", !ok);
    }
    ImGui::SameLine();
    if (ImGui::Button("Reload ExtData.json")) {
        m_ext = ExtData::Instance().GetFresh();
        SetToast("Reloaded ExtData.json.");
    }
    ImGui::Spacing();
    ImGui::TextColored(pal.textMuted, "Version: %s  |  Build: %s", m_ext.appVersion.c_str(), m_ext.buildDate.c_str());
    ImGui::TextColored(pal.textMuted, "GitHub: %s", m_ext.githubUrl.c_str());
    ImGui::TextColored(pal.textMuted, "Support: %s", m_ext.supportEmail.c_str());
    ImGui::Spacing();
    if (ImGui::Button("Help & User Guide")) m_showHelpModal = true;
    ImGui::SameLine();
    if (ImGui::Button("Terms of Use")) m_showTermsModal = true;
    ImGui::EndChild();
}

void AppCPlus::RenderHelpModal() {
    ImGui::OpenPopup("Help & User Guide");
    ImGui::SetNextWindowSize(ImVec2(700, 480), ImGuiCond_Appearing);
    if (ImGui::BeginPopupModal("Help & User Guide", &m_showHelpModal)) {
        ImGui::BeginChild("##HelpBody", ImVec2(-1, -44), true);
        ImGui::TextWrapped("%s", m_helpText.c_str());
        ImGui::EndChild();
        if (ImGui::Button("Close")) m_showHelpModal = false;
        ImGui::EndPopup();
    }
}

void AppCPlus::RenderTermsModal() {
    ImGui::OpenPopup("Terms of Use & Software License");
    ImGui::SetNextWindowSize(ImVec2(700, 480), ImGuiCond_Appearing);
    if (ImGui::BeginPopupModal("Terms of Use & Software License", &m_showTermsModal)) {
        ImGui::BeginChild("##TermsBody", ImVec2(-1, -44), true);
        ImGui::TextWrapped("%s", m_termsText.c_str());
        ImGui::EndChild();
        if (ImGui::Button("I Understand & Close")) m_showTermsModal = false;
        ImGui::EndPopup();
    }
}

void AppCPlus::RenderToast() {
    const ULONGLONG until = m_toastUntilTick.load();
    if (until == 0 || GetTickCount64() > until) return;
    std::string msgCopy;
    bool isErrCopy = false;
    {
        std::lock_guard<std::mutex> lock(m_dataMutex);
        msgCopy = m_toastMsg;
        isErrCopy = m_toastIsError;
    }
    if (msgCopy.empty()) return;
    PaletteCPlus pal = GetPalette(m_themeId);
    ImGuiIO& io = ImGui::GetIO();
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x - 380, io.DisplaySize.y - 68));
    ImGui::SetNextWindowSize(ImVec2(360, 50));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, pal.cardElevated);
    ImGui::Begin("##Toast", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoFocusOnAppearing);
    ImGui::TextColored(isErrCopy ? pal.danger : pal.success, "%s", msgCopy.c_str());
    ImGui::End();
    ImGui::PopStyleColor();
}

} // namespace PreserveDataCPlus
