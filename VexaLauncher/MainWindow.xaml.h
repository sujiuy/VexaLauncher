#pragma once
#include "MainWindow.g.h"
#include "EdgeDrawerWindow.xaml.h"
#include "Models/LauncherModels.h"
#include "Services/StorageService.h"
#include "Services/IconService.h"
#include "Services/WindowMessageHook.h"
#include "Services/HotkeyService.h"
#include "Services/TrayIconService.h"
#include "Dock/MacDockController.h"
#include "UI/Dialogs.h"
#include "UI/UiHelpers.h"

namespace winrt::VexaLauncher::implementation
{
    struct MainWindow : MainWindowT<MainWindow>
    {
        MainWindow();
        explicit MainWindow(bool launchedFromBoot);

        // XAML event handlers
        void OnNavItemInvoked(Microsoft::UI::Xaml::Controls::NavigationView const&, Microsoft::UI::Xaml::Controls::NavigationViewItemInvokedEventArgs const& args);
        void OnSearchTextChanged(Microsoft::UI::Xaml::Controls::AutoSuggestBox const& sender, Microsoft::UI::Xaml::Controls::AutoSuggestBoxTextChangedEventArgs const&);
        void OnSearchQuerySubmitted(Microsoft::UI::Xaml::Controls::AutoSuggestBox const&, Microsoft::UI::Xaml::Controls::AutoSuggestBoxQuerySubmittedEventArgs const&);
        void OnAddAppClick(Windows::Foundation::IInspectable const&, Microsoft::UI::Xaml::RoutedEventArgs const&);
        void OnScanAppsClick(Windows::Foundation::IInspectable const&, Microsoft::UI::Xaml::RoutedEventArgs const&);
        void OnDismissFirstRunBanner(Microsoft::UI::Xaml::Controls::InfoBar const&, Windows::Foundation::IInspectable const&);
        void OnFocusSearchAccelerator(Microsoft::UI::Xaml::Input::KeyboardAccelerator const&, Microsoft::UI::Xaml::Input::KeyboardAcceleratorInvokedEventArgs const& args);
        void OnAddAppAccelerator(Microsoft::UI::Xaml::Input::KeyboardAccelerator const&, Microsoft::UI::Xaml::Input::KeyboardAcceleratorInvokedEventArgs const& args);
        void OnEscapeAccelerator(Microsoft::UI::Xaml::Input::KeyboardAccelerator const&, Microsoft::UI::Xaml::Input::KeyboardAcceleratorInvokedEventArgs const& args);
        void OnRootDragOver(Windows::Foundation::IInspectable const&, Microsoft::UI::Xaml::DragEventArgs const& e);
        void OnRootDragLeave(Windows::Foundation::IInspectable const&, Microsoft::UI::Xaml::DragEventArgs const&);
        fire_and_forget OnRootDrop(Windows::Foundation::IInspectable const&, Microsoft::UI::Xaml::DragEventArgs const& e);

    private:
        void ConfigureWindowShell();
        void InitializeLauncher();
        void StartAsyncIconExtraction();
        void SaveStore();

        void ApplyTheme(const std::wstring& mode);
        void ApplyBackdrop(const std::wstring& mode);
        void ApplyHotkey(const std::wstring& hotkeyText, bool notify);
        void ApplyLaunchAtStartup(bool enable);
        void ApplyTrayVisibility(bool visible);
        void InitializeDockWindow();
        void SyncDockState();
        void InitializeEdgeDrawer();
        void SyncEdgeDrawerState();

        void RebuildNavigationMenu();
        void SyncNavigationSelection();
        void SelectSection(const std::wstring& section);
        void RefreshActiveView();
        void BuildFrequentView();
        void BuildCatalogView();
        void BuildSettingsView();

        ::VexaLauncher::UI::AppCardCallbacks MakeCardCallbacks();
        ::VexaLauncher::Models::LauncherAppItem* FindAppById(const std::wstring& id);
        ::VexaLauncher::Models::AppCategory* FindCategoryById(const std::wstring& id);
        std::pair<std::wstring, std::wstring> GetCategoryMeta(const std::wstring& catId) const;
        std::vector<const ::VexaLauncher::Models::LauncherAppItem*> GetFilteredCatalogApps() const;

        void LaunchItemById(const std::wstring& appId, bool forceAdmin);
        void TogglePinById(const std::wstring& appId);
        void ToggleQuickListMembership(std::vector<std::wstring>& list, const std::wstring& appId, const std::wstring& label);
        void ShowAppContextMenu(const std::wstring& appId, Microsoft::UI::Xaml::FrameworkElement const& anchor);
        Microsoft::UI::Xaml::Controls::MenuFlyout BuildCategoryContextFlyout(const std::wstring& catId, bool canDelete);

        fire_and_forget ShowAddOrEditAppDialogAsync(std::wstring editAppId);
        fire_and_forget ShowScanAppsDialogAsync();
        fire_and_forget ShowCategoryDialogAsync(std::wstring editCatId);
        fire_and_forget ConfirmDeleteAppAsync(std::wstring appId);
        fire_and_forget ConfirmDeleteCategoryAsync(std::wstring catId);
        fire_and_forget ConfirmResetStatsAsync();
        fire_and_forget ShowQuickListDialogAsync(::VexaLauncher::UI::QuickListTargetMode mode);

        void MoveCategoryOrder(const std::wstring& catId, int delta);
        void MoveDockAppOrder(const std::wstring& appId, int delta);
        void RemoveDockApp(const std::wstring& appId);
        void RemoveEdgeDrawerApp(const std::wstring& appId);
        int AddDroppedPaths(const std::vector<std::wstring>& paths, bool addToDock, bool addToEdge);
        void ExportBackup();
        void ImportBackup();

        void ShowToast(const std::wstring& message, Microsoft::UI::Xaml::Controls::InfoBarSeverity severity);
        void ShowMainWindow(bool focusSearch);
        void HideMainWindowToTray();
        void ToggleMainWindowVisibility(bool focusSearch);
        void ExitApplication();

        bool m_launchedFromBoot{ false };
        HWND m_hwnd{ nullptr };
        Microsoft::UI::Windowing::AppWindow m_appWindow{ nullptr };
        Microsoft::UI::Xaml::DispatcherTimer m_toastTimer;

        ::VexaLauncher::Services::StorageService m_storage;
        ::VexaLauncher::Services::IconService m_icons;
        ::VexaLauncher::Models::LauncherDataStore m_store;

        std::unique_ptr<::VexaLauncher::Services::WindowMessageHook> m_messageHook;
        std::unique_ptr<::VexaLauncher::Services::HotkeyService> m_hotkeyService;
        std::unique_ptr<::VexaLauncher::Services::TrayIconService> m_trayService;
        std::unique_ptr<::VexaLauncher::Dock::MacDockController> m_dockController;
        com_ptr<EdgeDrawerWindow> m_edgeDrawer;

        std::shared_ptr<std::atomic<bool>> m_aliveFlag{ std::make_shared<std::atomic<bool>>(true) };
        std::wstring m_currentSection{ L"frequent" };
        std::wstring m_searchQuery;
        bool m_isDialogOpen{ false };
        bool m_isRecordingHotkey{ false };
        bool m_isForceExiting{ false };
    };
}

namespace winrt::VexaLauncher::factory_implementation
{
    struct MainWindow : MainWindowT<MainWindow, implementation::MainWindow> {};
}
