#pragma once
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>
#include "Models/LauncherModels.h"

namespace VexaLauncher::Services
{
    class AppScannerService
    {
    public:
        static std::vector<Models::ScannedAppCandidate> ScanInstalledApps(
            const std::vector<Models::LauncherAppItem>& existingApps,
            const std::vector<Models::AppCategory>& categories);

        static std::optional<Models::LauncherAppItem> CreateAppFromPath(
            const std::wstring& droppedPath,
            const std::vector<Models::AppCategory>& categories,
            const std::wstring& preferredCategoryId = {});

        static std::wstring PredictCategoryId(
            const std::wstring& name,
            const std::wstring& targetPath,
            const std::wstring& folderHint,
            const std::unordered_map<std::wstring, std::wstring>& validCategories);

        static std::wstring NormalizeTargetKey(const std::wstring& targetPath, const std::wstring& arguments);
    };
}
