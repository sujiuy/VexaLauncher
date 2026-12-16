#pragma once
#include <functional>
#include <string>
#include <winrt/Microsoft.UI.Xaml.h>
#include <winrt/Microsoft.UI.Xaml.Controls.h>
#include <winrt/Microsoft.UI.Xaml.Media.h>
#include "Models/LauncherModels.h"

namespace VexaLauncher::UI
{
    struct AppCardCallbacks
    {
        bool singleClickLaunch{ true };
        std::function<void(const std::wstring& appId)> onLaunch;
        std::function<void(const std::wstring& appId)> onTogglePin;
        std::function<void(const std::wstring& appId, const winrt::Microsoft::UI::Xaml::FrameworkElement& anchor)> onContextMenu;
    };

    winrt::Microsoft::UI::Xaml::Media::Brush TryThemeBrush(const wchar_t* resourceKey);
    winrt::Microsoft::UI::Xaml::Style TryThemeStyle(const wchar_t* resourceKey);
    winrt::Microsoft::UI::Xaml::Media::SolidColorBrush HexToBrush(const std::wstring& hex, uint8_t alpha = 255);

    winrt::Microsoft::UI::Xaml::Controls::Grid CreateAppIconVisual(
        const Models::LauncherAppItem& app,
        const std::wstring& categoryColorHex,
        double size,
        double fallbackFontSize,
        double cornerRadius);

    winrt::Microsoft::UI::Xaml::Controls::Border CreateAppCard(
        const Models::LauncherAppItem& app,
        const std::wstring& categoryName,
        const std::wstring& categoryColorHex,
        const AppCardCallbacks& cb);

    winrt::Microsoft::UI::Xaml::Controls::Border CreateCompactTile(
        const Models::LauncherAppItem& app,
        const std::wstring& categoryColorHex,
        const AppCardCallbacks& cb);

    winrt::Microsoft::UI::Xaml::Controls::Border CreateListRow(
        const Models::LauncherAppItem& app,
        const std::wstring& categoryName,
        const std::wstring& categoryColorHex,
        const AppCardCallbacks& cb);

    winrt::Microsoft::UI::Xaml::Controls::Border CreateRecentPill(
        const Models::LauncherAppItem& app,
        const std::wstring& categoryColorHex,
        const AppCardCallbacks& cb);
}
