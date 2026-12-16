#pragma once
#include <functional>
#include <string>
#include <winrt/Microsoft.UI.Xaml.Controls.h>
#include "Models/LauncherModels.h"

namespace VexaLauncher::UI
{
    struct SettingsCallbacks
    {
        std::function<void(const std::wstring&)> onThemeChanged;
        std::function<void(const std::wstring&)> onBackdropChanged;
        std::function<void(bool)> onLaunchAtStartupChanged;
        std::function<void()> onConfigSaved;
        std::function<void(const std::wstring&)> onHotkeyChanged;
        std::function<void(bool)> onHotkeyRecordingChanged;
        std::function<void(bool)> onTrayVisibilityChanged;
        std::function<void()> onDockSettingsChanged;
        std::function<void()> onManageDock;
        std::function<void()> onEdgeDrawerSettingsChanged;
        std::function<void()> onManageEdgeDrawer;
        std::function<void()> onAddCategory;
        std::function<void(const std::wstring& catId)> onEditCategory;
        std::function<void(const std::wstring& catId)> onDeleteCategory;
        std::function<void(const std::wstring& catId, int delta)> onMoveCategory;
        std::function<void()> onExportBackup;
        std::function<void()> onImportBackup;
        std::function<void()> onOpenDataFolder;
        std::function<void()> onResetStats;
    };

    class SettingsPanelBuilder
    {
    public:
        static winrt::Microsoft::UI::Xaml::Controls::ScrollViewer Build(
            Models::LauncherDataStore& store,
            const SettingsCallbacks& cb);
    };
}
