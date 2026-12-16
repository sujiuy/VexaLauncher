#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace VexaLauncher::Models
{
    inline constexpr const wchar_t* UncategorizedCategoryId = L"uncategorized";

    struct LauncherConfig
    {
        std::wstring themeMode = L"System";
        std::wstring backdropMode = L"MicaAlt";
        bool singleClickLaunch = true;
        bool minimizeOnLaunch = false;
        bool launchAtStartup = false;
        bool startMinimizedOnBoot = true;
        std::wstring viewMode = L"Grid";
        std::wstring sortBy = L"Name";
        std::wstring globalHotkey = L"Ctrl+Alt+Space";
        bool hasCompletedFirstRun = false;
        bool showTrayIcon = true;
        bool minimizeToTray = false;
        bool closeToTray = true;
        bool showDock = true;
        bool dockAlwaysOnTop = true;
        std::wstring dockSize = L"Medium";
        int dockBottomMargin = 10;
        bool dockAutoHide = false;
        bool hasInitializedDock = false;
        bool showEdgeDrawer = false;
        std::wstring edgeDrawerSide = L"Right";
        bool edgeDrawerAutoHide = true;
        int edgeDrawerVerticalPercent = 40;
    };

    struct AppCategory
    {
        std::wstring id;
        std::wstring name;
        std::wstring glyph = L"\uE8B7";
        std::wstring colorHex = L"#2563EB";
        int sortOrder = 0;
        bool isSystemDefault = false;

        bool CanDelete() const { return !isSystemDefault; }
    };

    struct LauncherAppItem
    {
        std::wstring id;
        std::wstring name;
        std::wstring targetPath;
        std::wstring arguments;
        std::wstring workingDirectory;
        std::wstring categoryId = UncategorizedCategoryId;
        std::wstring description;
        std::wstring tags;
        std::wstring customIconPath;
        std::wstring fallbackGlyph = L"\uE737";
        bool isPinned = false;
        bool runAsAdmin = false;
        int launchCount = 0;
        int64_t addedAtUnix = 0;
        int64_t lastLaunchedUnix = 0; // 0 = never launched
        std::wstring cachedIconPngPath; // runtime only
    };

    struct LauncherDataStore
    {
        int schemaVersion = 3;
        LauncherConfig config;
        std::vector<AppCategory> categories;
        std::vector<LauncherAppItem> apps;
        std::vector<std::wstring> dockAppIds;
        std::vector<std::wstring> edgeDrawerAppIds;
    };

    struct ScannedAppCandidate
    {
        std::wstring name;
        std::wstring targetPath;
        std::wstring arguments;
        std::wstring workingDirectory;
        std::wstring iconSourcePath;
        std::wstring sourceLabel;
        std::wstring suggestedCategoryId = UncategorizedCategoryId;
        std::wstring suggestedCategoryName = L"未分类";
        bool alreadyExists = false;
        bool isSelected = false;
    };
}
