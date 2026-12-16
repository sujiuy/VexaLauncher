#pragma once

#include <optional>
#include <string>
#include <vector>
#include "Models/LauncherModels.h"

namespace VexaLauncher::Services
{
    class StorageService
    {
    public:
        StorageService();

        const std::wstring& DataDirectory() const { return m_dataDir; }
        const std::wstring& DataFilePath() const { return m_dataFilePath; }

        Models::LauncherDataStore Load();
        bool Save(const Models::LauncherDataStore& store);
        bool Export(const std::wstring& destinationPath, const Models::LauncherDataStore& store);
        std::optional<Models::LauncherDataStore> Import(const std::wstring& sourcePath);

        static std::vector<Models::AppCategory> CreateDefaultCategories();
        static void EnsureIntegrity(Models::LauncherDataStore& store);

    private:
        static Models::LauncherDataStore CreateInitialDataStore();
        static std::vector<Models::LauncherAppItem> CreateSeedApps();
        static std::wstring SerializeStore(const Models::LauncherDataStore& store);
        static std::optional<Models::LauncherDataStore> DeserializeStore(const std::wstring& jsonText);

        std::wstring m_dataDir;
        std::wstring m_dataFilePath;
    };
}
