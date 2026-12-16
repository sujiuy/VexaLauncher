#pragma once
#include "EdgeDrawerWindow.g.h"
#include "Models/LauncherModels.h"
#include <functional>
#include <vector>

namespace winrt::VexaLauncher::implementation
{
    struct EdgeDrawerWindow : EdgeDrawerWindowT<EdgeDrawerWindow>
    {
        EdgeDrawerWindow();

        void BindStore(::VexaLauncher::Models::LauncherDataStore* store);

        std::function<void()> OnManageApps;
        std::function<void(const std::wstring& appId, bool forceAdmin)> OnLaunchApp;
        std::function<void(const std::wstring& appId)> OnRemoveFromDrawer;
        std::function<void(const std::vector<std::wstring>& droppedPaths)> OnFilesDropped;

        bool IsDrawerVisible() const { return m_isShown; }

        void ShowDrawer();
        void HideDrawer();
        void ApplyTheme(Microsoft::UI::Xaml::ElementTheme theme);
        void ApplyConfig();
        void RebuildAppsList();
        void ShutdownDrawer();

        void OnTogglePinOpenClick(Windows::Foundation::IInspectable const&, Microsoft::UI::Xaml::RoutedEventArgs const&);
        void OnManageAppsClick(Windows::Foundation::IInspectable const&, Microsoft::UI::Xaml::RoutedEventArgs const&);
        void OnDrawerDragOver(Windows::Foundation::IInspectable const&, Microsoft::UI::Xaml::DragEventArgs const& e);
        void OnDrawerDragLeave(Windows::Foundation::IInspectable const&, Microsoft::UI::Xaml::DragEventArgs const&);
        fire_and_forget OnDrawerDrop(Windows::Foundation::IInspectable const&, Microsoft::UI::Xaml::DragEventArgs const& e);

    private:
        bool IsRightEdge() const;
        void ApplyFramelessDwmAttributes(bool isDark);
        void RecalculateBounds();
        void ApplyCurrentPosition();
        void EnsureAnimating();
        void StopAnimation();
        void OnCompositionRendering();
        void OnPollTick();
        void UpdatePinVisual();

        static constexpr double DrawerWidthDip = 236.0;
        static constexpr double DrawerHeightDip = 368.0;
        static constexpr double PeekWidthDip = 10.0;

        ::VexaLauncher::Models::LauncherDataStore* m_store{ nullptr };
        HWND m_hwnd{ nullptr };
        Microsoft::UI::Windowing::AppWindow m_appWindow{ nullptr };
        Microsoft::UI::Windowing::OverlappedPresenter m_presenter{ nullptr };
        Microsoft::UI::Xaml::DispatcherTimer m_pollTimer;
        event_token m_renderingToken{};

        LARGE_INTEGER m_qpcFreq{};
        LONGLONG m_lastFrameTicks{ 0 };
        LONGLONG m_outsideSinceTicks{ 0 };

        bool m_isShown{ false };
        bool m_isExpanded{ false };
        bool m_isPinnedOpen{ false };
        bool m_isAnimating{ false };
        bool m_contextMenuOpen{ false };
        float m_openProgress{ 0.0f };
        int m_widthPx{ 236 };
        int m_heightPx{ 368 };
        int m_peekPx{ 10 };
        int m_winY{ 200 };
        int m_currentX{ 0 };
    };
}

namespace winrt::VexaLauncher::factory_implementation
{
    struct EdgeDrawerWindow : EdgeDrawerWindowT<EdgeDrawerWindow, implementation::EdgeDrawerWindow> {};
}
