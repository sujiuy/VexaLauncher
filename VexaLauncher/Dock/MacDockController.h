#pragma once
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>
#include <windows.h>
#include <gdiplus.h>
#include <winrt/Microsoft.UI.Dispatching.h>
#include <winrt/Microsoft.UI.Xaml.h>
#include "Models/LauncherModels.h"
#include "Services/IconService.h"
#include "Dock/LiquidGlassBackdropLayer.h"
#include "Dock/MacDockRenderer.h"

namespace VexaLauncher::Dock
{
    class MacDockController
    {
    public:
        MacDockController(Models::LauncherDataStore& store, Services::IconService& icons,
            winrt::Microsoft::UI::Dispatching::DispatcherQueue dispatcher);
        ~MacDockController();

        MacDockController(const MacDockController&) = delete;
        MacDockController& operator=(const MacDockController&) = delete;

        std::function<void()> OnToggleMainWindow;
        std::function<void()> OnManageDock;
        std::function<void()> OnHideDock;
        std::function<void(const std::wstring& appId, bool forceAdmin)> OnLaunchApp;
        std::function<void(const std::wstring& appId, int delta)> OnMoveDockApp;
        std::function<void(const std::wstring& appId)> OnRemoveDockApp;
        std::function<void(const std::vector<std::wstring>& droppedPaths)> OnFilesDropped;

        bool IsDockVisible() const { return m_isVisible; }

        void ShowDock();
        void HideDock();
        void ApplyTheme(bool isDark);
        void ApplyConfig();
        void RebuildSlots();
        void Dispose();

    private:
        void CreateLayeredWindow();
        void ShowNativeDockWindow();
        void HideNativeDockWindow();
        void UpdateZOrderAndTimers();
        HWND GetZOrderInsertAfter() const;
        void RecalculateMetrics();
        void EnsureAnimating();
        void StopAnimationLoop();
        void OnCompositionRendering();
        void OnEdgePollTick();
        float ComputeRestPillWidthPx() const;

        bool EnsurePersistentSurface(int width, int height);
        void ReleasePersistentSurface();
        void RenderAndPresent();

        void LoadSlotBitmapAsync(const std::wstring& appId, const std::wstring& targetPath, const std::wstring& customIconPath);

        int HitTestSlot(float x, float y) const;
        void ClearPressedState();
        void HandleSlotClick(size_t index);
        void OnMouseMove(LPARAM lParam);
        void ShowContextMenu(int clientX, int clientY);
        LRESULT HandleWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
        static LRESULT CALLBACK StaticWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

        Models::LauncherDataStore& m_store;
        Services::IconService& m_icons;
        winrt::Microsoft::UI::Dispatching::DispatcherQueue m_dispatcher;
        winrt::Microsoft::UI::Xaml::DispatcherTimer m_edgePollTimer;
        winrt::event_token m_renderingToken{};
        LiquidGlassBackdropLayer m_backdropLayer;

        std::vector<DockSlot> m_slots;
        std::unordered_map<std::wstring, std::unique_ptr<Gdiplus::Bitmap>> m_iconBitmaps;
        std::shared_ptr<std::atomic<bool>> m_aliveFlag{ std::make_shared<std::atomic<bool>>(true) };

        HWND m_hwnd{ nullptr };
        HDC m_dibDc{ nullptr };
        HBITMAP m_dibBitmap{ nullptr };
        HGDIOBJ m_dibOldBitmap{ nullptr };
        void* m_dibBits{ nullptr };
        std::unique_ptr<Gdiplus::Bitmap> m_dibSurface;
        int m_dibW{ 0 };
        int m_dibH{ 0 };

        LARGE_INTEGER m_qpcFreq{};
        LONGLONG m_lastFrameTicks{ 0 };
        LONGLONG m_outsideSinceTicks{ 0 };

        bool m_isAnimating{ false };
        bool m_isVisible{ false };
        bool m_hwndShown{ false };
        bool m_autoHideRevealed{ false };
        bool m_contextMenuOpen{ false };
        bool m_isDark{ true };
        bool m_isTrackingMouse{ false };
        bool m_isHovered{ false };
        bool m_disposed{ false };

        int m_lastWinX{ 0 };
        int m_lastWinY{ 0 };
        float m_mouseX{ 0.0f };
        float m_mouseY{ 0.0f };
        int m_hoveredIndex{ -1 };
        int m_pressedIndex{ -1 };
        float m_tooltipAlpha{ 0.0f };
        float m_slideProgress{ 0.0f };
        float m_baseSize{ 46.0f };
        float m_dpiScale{ 1.0f };
        int m_canvasW{ 360 };
        int m_canvasH{ 160 };
        Gdiplus::RectF m_shelfRect{};
    };
}
