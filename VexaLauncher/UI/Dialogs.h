#pragma once
#include <functional>
#include <optional>
#include <string>
#include <vector>
#include <windows.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Microsoft.UI.Xaml.h>
#include "Models/LauncherModels.h"
#include "Services/IconService.h"

namespace VexaLauncher::UI
{
    enum class QuickListTargetMode
    {
        Dock,
        EdgeDrawer
    };

    winrt::Windows::Foundation::IAsyncOperation<bool> ShowConfirmDialogAsync(
        winrt::Microsoft::UI::Xaml::XamlRoot xamlRoot,
        winrt::Microsoft::UI::Xaml::ElementTheme theme,
        const std::wstring& title,
        const std::wstring& content,
        const std::wstring& primaryText);

    winrt::Windows::Foundation::IAsyncOperation<bool> ShowAppEditDialogAsync(
        HWND ownerHwnd,
        winrt::Microsoft::UI::Xaml::XamlRoot xamlRoot,
        winrt::Microsoft::UI::Xaml::ElementTheme theme,
        const std::vector<Models::AppCategory>& categories,
        const std::wstring& defaultCategoryId,
        Models::LauncherAppItem& inOutItem,
        bool isEditing);

    winrt::Windows::Foundation::IAsyncOperation<bool> ShowCategoryEditDialogAsync(
        winrt::Microsoft::UI::Xaml::XamlRoot xamlRoot,
        winrt::Microsoft::UI::Xaml::ElementTheme theme,
        Models::AppCategory& inOutCategory,
        bool isEditing);

    winrt::Windows::Foundation::IAsyncOperation<bool> ShowScanAppsDialogAsync(
        winrt::Microsoft::UI::Xaml::XamlRoot xamlRoot,
        winrt::Microsoft::UI::Xaml::ElementTheme theme,
        const std::vector<Models::LauncherAppItem>& existingApps,
        const std::vector<Models::AppCategory>& categories,
        Services::IconService& icons,
        std::vector<Models::ScannedAppCandidate>& outSelected);

    winrt::Windows::Foundation::IAsyncOperation<bool> ShowQuickListManageDialogAsync(
        HWND ownerHwnd,
        winrt::Microsoft::UI::Xaml::XamlRoot xamlRoot,
        winrt::Microsoft::UI::Xaml::ElementTheme theme,
        QuickListTargetMode mode,
        Models::LauncherDataStore& store,
        Services::IconService& icons,
        std::function<void()> onStoreMutated);
}
