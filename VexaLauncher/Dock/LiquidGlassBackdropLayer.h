#pragma once
#include <windows.h>
#include <gdiplus.h>
#include <winrt/Microsoft.UI.Composition.SystemBackdrops.h>
#include <winrt/Microsoft.UI.Windowing.h>
#include <winrt/Microsoft.UI.Xaml.h>

namespace VexaLauncher::Dock
{
    class LiquidGlassBackdropLayer
    {
    public:
        LiquidGlassBackdropLayer();
        ~LiquidGlassBackdropLayer();

        LiquidGlassBackdropLayer(const LiquidGlassBackdropLayer&) = delete;
        LiquidGlassBackdropLayer& operator=(const LiquidGlassBackdropLayer&) = delete;

        bool IsHardwareBlurActive() const { return m_hwnd != nullptr && m_acrylicController != nullptr; }

        void SetTheme(bool isDark);
        void SetAlwaysOnTop(bool alwaysOnTop);
        void InvalidateBounds() { m_lastX = INT_MIN; }

        void SyncWindowAndPill(HWND foregroundDockHwnd, int winX, int winY, int canvasW, int canvasH,
            const Gdiplus::RectF& pillRect, float cornerRadius, bool show);
        void Hide();
        void Dispose();

    private:
        void TryInitialize();
        void StripNonClientFrame();
        void ApplyLiquidGlassMaterial();

        static constexpr int VerticalFramePad = 10;

        winrt::Microsoft::UI::Xaml::Window m_backdropWindow{ nullptr };
        winrt::Microsoft::UI::Windowing::AppWindow m_appWindow{ nullptr };
        winrt::Microsoft::UI::Windowing::OverlappedPresenter m_presenter{ nullptr };
        winrt::Microsoft::UI::Composition::SystemBackdrops::DesktopAcrylicController m_acrylicController{ nullptr };
        winrt::Microsoft::UI::Composition::SystemBackdrops::SystemBackdropConfiguration m_backdropConfig{ nullptr };

        HWND m_hwnd{ nullptr };
        bool m_isVisible{ false };
        bool m_isDark{ true };
        bool m_disposed{ false };

        int m_lastX{ INT_MIN };
        int m_lastY{ INT_MIN };
        int m_lastW{ 0 };
        int m_lastH{ 0 };
        int m_lastRgnX{ INT_MIN };
        int m_lastRgnY{ 0 };
        int m_lastRgnW{ 0 };
        int m_lastRgnH{ 0 };
        int m_lastRgnR{ 0 };
        int m_lastClipBottom{ INT_MIN };
    };
}
