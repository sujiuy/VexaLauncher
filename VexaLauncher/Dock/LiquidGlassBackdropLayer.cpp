#include "pch.h"
#include "Dock/LiquidGlassBackdropLayer.h"

using namespace winrt;
using namespace winrt::Microsoft::UI;
using namespace winrt::Microsoft::UI::Composition;
using namespace winrt::Microsoft::UI::Composition::SystemBackdrops;
using namespace winrt::Microsoft::UI::Windowing;
using namespace winrt::Microsoft::UI::Xaml;
using namespace winrt::Microsoft::UI::Xaml::Controls;
using namespace winrt::Microsoft::UI::Xaml::Media;

namespace VexaLauncher::Dock
{
    LiquidGlassBackdropLayer::LiquidGlassBackdropLayer()
    {
        TryInitialize();
    }

    LiquidGlassBackdropLayer::~LiquidGlassBackdropLayer()
    {
        Dispose();
    }

    void LiquidGlassBackdropLayer::TryInitialize()
    {
        try
        {
            if (!DesktopAcrylicController::IsSupported()) return;

            m_backdropWindow = Window();
            m_backdropWindow.Title(L"Vexa Dock Glass");
            m_backdropWindow.ExtendsContentIntoTitleBar(true);

            Grid root;
            root.Background(SolidColorBrush(Colors::Transparent()));
            m_backdropWindow.Content(root);

            auto native = m_backdropWindow.as<IWindowNative>();
            native->get_WindowHandle(&m_hwnd);
            if (!m_hwnd) return;

            auto winId = GetWindowIdFromWindow(m_hwnd);
            m_appWindow = AppWindow::GetFromWindowId(winId);
            m_presenter = OverlappedPresenter::Create();
            m_presenter.SetBorderAndTitleBar(false, false);
            m_presenter.IsResizable(false);
            m_presenter.IsMaximizable(false);
            m_presenter.IsMinimizable(false);
            m_presenter.IsAlwaysOnTop(true);
            m_appWindow.SetPresenter(m_presenter);
            m_appWindow.IsShownInSwitchers(false);

            m_backdropConfig = SystemBackdropConfiguration();
            m_backdropConfig.IsInputActive(true);
            m_backdropConfig.Theme(m_isDark ? SystemBackdropTheme::Dark : SystemBackdropTheme::Light);

            m_acrylicController = DesktopAcrylicController();
            ApplyLiquidGlassMaterial();
            m_acrylicController.SetSystemBackdropConfiguration(m_backdropConfig);
            m_acrylicController.AddSystemBackdropTarget(m_backdropWindow.as<ICompositionSupportsSystemBackdrop>());

            m_appWindow.Hide();
            StripNonClientFrame();
        }
        catch (...)
        {
            Dispose();
        }
    }

    void LiquidGlassBackdropLayer::StripNonClientFrame()
    {
        if (!m_hwnd) return;

        LONG_PTR style = GetWindowLongPtrW(m_hwnd, GWL_STYLE);
        LONG_PTR cleanStyle = (style & ~(WS_CAPTION | WS_THICKFRAME | WS_BORDER | WS_DLGFRAME | WS_SYSMENU)) | WS_POPUP;
        SetWindowLongPtrW(m_hwnd, GWL_STYLE, cleanStyle);

        LONG_PTR exStyle = GetWindowLongPtrW(m_hwnd, GWL_EXSTYLE);
        LONG_PTR newEx = (exStyle & ~(WS_EX_APPWINDOW | WS_EX_WINDOWEDGE | WS_EX_DLGMODALFRAME | WS_EX_CLIENTEDGE | WS_EX_STATICEDGE))
            | WS_EX_TOOLWINDOW | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE;
        SetWindowLongPtrW(m_hwnd, GWL_EXSTYLE, newEx);

        SetWindowPos(m_hwnd, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_FRAMECHANGED);

        int dark = m_isDark ? 1 : 0;
        DwmSetWindowAttribute(m_hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark, sizeof(dark));
        int noRound = DWMWCP_DONOTROUND;
        DwmSetWindowAttribute(m_hwnd, DWMWA_WINDOW_CORNER_PREFERENCE, &noRound, sizeof(noRound));
        COLORREF noBorder = DWMWA_COLOR_NONE;
        DwmSetWindowAttribute(m_hwnd, DWMWA_BORDER_COLOR, &noBorder, sizeof(noBorder));
        MARGINS margins = { -1, -1, -1, -1 };
        DwmExtendFrameIntoClientArea(m_hwnd, &margins);
    }

    void LiquidGlassBackdropLayer::ApplyLiquidGlassMaterial()
    {
        if (!m_acrylicController) return;
        m_acrylicController.Kind(DesktopAcrylicKind::Thin);
        if (m_isDark)
        {
            m_acrylicController.TintColor({ 255, 225, 238, 255 });
            m_acrylicController.TintOpacity(0.01f);
            m_acrylicController.LuminosityOpacity(0.08f);
            m_acrylicController.FallbackColor({ 160, 28, 32, 42 });
        }
        else
        {
            m_acrylicController.TintColor({ 255, 255, 255, 255 });
            m_acrylicController.TintOpacity(0.08f);
            m_acrylicController.LuminosityOpacity(0.16f);
            m_acrylicController.FallbackColor({ 190, 246, 249, 255 });
        }
    }

    void LiquidGlassBackdropLayer::SetTheme(bool isDark)
    {
        m_isDark = isDark;
        if (m_backdropConfig)
            m_backdropConfig.Theme(isDark ? SystemBackdropTheme::Dark : SystemBackdropTheme::Light);
        if (m_hwnd)
        {
            int dark = isDark ? 1 : 0;
            DwmSetWindowAttribute(m_hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark, sizeof(dark));
        }
        ApplyLiquidGlassMaterial();
    }

    void LiquidGlassBackdropLayer::SetAlwaysOnTop(bool)
    {
        // Anchored behind foregroundDockHwnd in SyncWindowAndPill; never mutate presenter after stripping styles.
        InvalidateBounds();
    }

    void LiquidGlassBackdropLayer::SyncWindowAndPill(HWND foregroundDockHwnd, int winX, int winY, int canvasW, int canvasH,
        const Gdiplus::RectF& pillRect, float cornerRadius, bool show)
    {
        if (m_disposed || !m_hwnd) return;

        int pillTop = static_cast<int>(std::lround(pillRect.Y));
        int pillH = static_cast<int>(std::lround(pillRect.Height));
        if (!show || pillRect.Width < 12.0f || pillH < 12 || pillTop >= canvasH - 4)
        {
            Hide();
            return;
        }

        int stripY = winY + pillTop - VerticalFramePad;
        int stripH = pillH + VerticalFramePad * 2;
        bool needShow = !m_isVisible;

        if (needShow) StripNonClientFrame();

        if (needShow || winX != m_lastX || stripY != m_lastY || canvasW != m_lastW || stripH != m_lastH)
        {
            SetWindowPos(m_hwnd, foregroundDockHwnd, winX, stripY, canvasW, stripH, SWP_NOACTIVATE);
            m_lastX = winX;
            m_lastY = stripY;
            m_lastW = canvasW;
            m_lastH = stripH;
        }

        int rx = static_cast<int>(std::lround(pillRect.X)) + 1;
        int ry = VerticalFramePad + 1;
        int rw = std::max(12, static_cast<int>(std::lround(pillRect.Width)) - 2);
        int rh = std::max(12, pillH - 2);
        int rd = std::max(8, static_cast<int>(std::lround(cornerRadius * 2.0f)) - 2);
        int clipBottom = std::min(ry + rh + 1, VerticalFramePad + std::max(2, canvasH - pillTop));

        if (needShow || rx != m_lastRgnX || ry != m_lastRgnY || rw != m_lastRgnW || rh != m_lastRgnH || rd != m_lastRgnR || clipBottom != m_lastClipBottom)
        {
            HRGN rgn = CreateRoundRectRgn(rx, ry, rx + rw + 1, ry + rh + 1, rd, rd);
            if (rgn)
            {
                if (clipBottom < ry + rh + 1)
                {
                    if (HRGN clipRgn = CreateRectRgn(0, 0, canvasW, clipBottom))
                    {
                        CombineRgn(rgn, rgn, clipRgn, RGN_AND);
                        DeleteObject(clipRgn);
                    }
                }
                if (SetWindowRgn(m_hwnd, rgn, TRUE) == 0) DeleteObject(rgn);
            }
            m_lastRgnX = rx;
            m_lastRgnY = ry;
            m_lastRgnW = rw;
            m_lastRgnH = rh;
            m_lastRgnR = rd;
            m_lastClipBottom = clipBottom;
        }

        if (needShow)
        {
            SetWindowPos(m_hwnd, foregroundDockHwnd, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
            m_isVisible = true;
        }
    }

    void LiquidGlassBackdropLayer::Hide()
    {
        if (!m_isVisible || !m_hwnd) return;
        SetWindowPos(m_hwnd, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_HIDEWINDOW);
        m_isVisible = false;
    }

    void LiquidGlassBackdropLayer::Dispose()
    {
        if (m_disposed) return;
        m_disposed = true;
        try { if (m_acrylicController) m_acrylicController.Close(); } catch (...) {}
        m_acrylicController = nullptr;
        m_backdropConfig = nullptr;
        try { if (m_backdropWindow) m_backdropWindow.Close(); } catch (...) {}
        m_backdropWindow = nullptr;
        m_appWindow = nullptr;
        m_presenter = nullptr;
        m_hwnd = nullptr;
    }
}
