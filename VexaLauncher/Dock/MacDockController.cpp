#include "pch.h"
#include "Dock/MacDockController.h"
#include "Helpers/Win32Utils.h"
#include <windowsx.h>

using namespace winrt;
using namespace winrt::Microsoft::UI::Xaml::Media;
using namespace VexaLauncher::Models;
using namespace VexaLauncher::Helpers;

namespace VexaLauncher::Dock
{
    namespace
    {
        constexpr const wchar_t* kDockWindowClass = L"VexaMacDockLayeredClass";
        constexpr UINT CmdLaunch = 1;
        constexpr UINT CmdLaunchAdmin = 2;
        constexpr UINT CmdMoveLeft = 3;
        constexpr UINT CmdMoveRight = 4;
        constexpr UINT CmdRemove = 5;
        constexpr UINT CmdManage = 10;
        constexpr UINT CmdToggleMain = 11;
        constexpr UINT CmdHideDock = 12;
        constexpr float kPi = 3.14159265358979323846f;

        LONGLONG QpcNow()
        {
            LARGE_INTEGER li{};
            QueryPerformanceCounter(&li);
            return li.QuadPart;
        }
    }

    MacDockController::MacDockController(LauncherDataStore& store, Services::IconService& icons,
        winrt::Microsoft::UI::Dispatching::DispatcherQueue dispatcher)
        : m_store(store), m_icons(icons), m_dispatcher(std::move(dispatcher))
    {
        QueryPerformanceFrequency(&m_qpcFreq);
        m_edgePollTimer.Interval(std::chrono::milliseconds(60));
        m_edgePollTimer.Tick([this](auto const&, auto const&) { OnEdgePollTick(); });

        CreateLayeredWindow();
        RebuildSlots();
    }

    MacDockController::~MacDockController()
    {
        Dispose();
    }

    void MacDockController::CreateLayeredWindow()
    {
        static bool registered = false;
        HINSTANCE hInst = GetModuleHandleW(nullptr);
        if (!registered)
        {
            WNDCLASSEXW wc{};
            wc.cbSize = sizeof(wc);
            wc.lpfnWndProc = &MacDockController::StaticWndProc;
            wc.hInstance = hInst;
            wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
            wc.lpszClassName = kDockWindowClass;
            RegisterClassExW(&wc);
            registered = true;
        }

        DWORD exStyle = WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_ACCEPTFILES
            | (m_store.config.dockAlwaysOnTop ? WS_EX_TOPMOST : 0);

        m_hwnd = CreateWindowExW(exStyle, kDockWindowClass, L"Vexa Dock", WS_POPUP,
            0, 0, m_canvasW, m_canvasH, nullptr, nullptr, hInst, this);
        if (m_hwnd) DragAcceptFiles(m_hwnd, TRUE);
    }

    void MacDockController::ShowDock()
    {
        if (m_disposed || !m_hwnd) return;
        m_isVisible = true;
        m_autoHideRevealed = !m_store.config.dockAutoHide;
        m_outsideSinceTicks = 0;
        m_slideProgress = m_store.config.dockAutoHide ? 1.0f : 0.0f;
        UpdateZOrderAndTimers();
        RebuildSlots();

        if (!m_store.config.dockAutoHide)
        {
            ShowNativeDockWindow();
            RenderAndPresent();
        }
        else
        {
            HideNativeDockWindow();
        }
    }

    void MacDockController::HideDock()
    {
        m_isVisible = false;
        m_autoHideRevealed = false;
        StopAnimationLoop();
        m_edgePollTimer.Stop();
        HideNativeDockWindow();
    }

    void MacDockController::ShowNativeDockWindow()
    {
        if (!m_hwnd || m_hwndShown) return;
        SetWindowPos(m_hwnd, GetZOrderInsertAfter(), 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
        m_hwndShown = true;
    }

    void MacDockController::HideNativeDockWindow()
    {
        m_backdropLayer.Hide();
        if (m_hwnd && m_hwndShown)
        {
            SetWindowPos(m_hwnd, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_HIDEWINDOW);
            m_hwndShown = false;
        }
    }

    void MacDockController::ApplyTheme(bool isDark)
    {
        m_isDark = isDark;
        m_backdropLayer.SetTheme(isDark);
        if (m_isVisible && m_hwndShown) RenderAndPresent();
    }

    void MacDockController::ApplyConfig()
    {
        if (m_disposed || !m_hwnd) return;
        if (!m_store.config.dockAutoHide)
        {
            m_autoHideRevealed = true;
            m_slideProgress = 0.0f;
            if (m_isVisible) ShowNativeDockWindow();
        }
        else if (!m_isHovered)
        {
            m_autoHideRevealed = false;
            EnsureAnimating();
        }
        UpdateZOrderAndTimers();
        RebuildSlots();
    }

    void MacDockController::UpdateZOrderAndTimers()
    {
        if (m_hwnd)
        {
            SetWindowPos(m_hwnd, GetZOrderInsertAfter(), 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
            m_backdropLayer.SetAlwaysOnTop(m_store.config.dockAlwaysOnTop);
        }
        if (m_isVisible && m_store.config.dockAutoHide) m_edgePollTimer.Start();
        else m_edgePollTimer.Stop();
    }

    HWND MacDockController::GetZOrderInsertAfter() const
    {
        return m_store.config.dockAlwaysOnTop ? HWND_TOPMOST : HWND_NOTOPMOST;
    }

    void MacDockController::RebuildSlots()
    {
        if (m_disposed) return;

        std::unordered_map<std::wstring, std::pair<float, float>> oldAnim;
        for (const auto& s : m_slots)
            if (s.kind == DockSlotKind::App) oldAnim[ToLower(s.appId)] = { s.scale, s.bounceProgress };

        std::unordered_map<std::wstring, std::wstring> catColors;
        for (const auto& c : m_store.categories) catColors[ToLower(c.id)] = c.colorHex;

        std::unordered_map<std::wstring, const LauncherAppItem*> appById;
        for (const auto& a : m_store.apps) appById[ToLower(a.id)] = &a;

        m_slots.clear();
        m_slots.push_back({ DockSlotKind::Home, {}, L"Vexa Launcher 主界面" });

        for (const auto& id : m_store.dockAppIds)
        {
            auto it = appById.find(ToLower(id));
            if (it == appById.end()) continue;
            const auto& app = *it->second;

            DockSlot slot{};
            slot.kind = DockSlotKind::App;
            slot.appId = app.id;
            slot.label = app.name;
            slot.hasLaunchCount = app.launchCount > 0;
            if (auto cit = catColors.find(ToLower(app.categoryId)); cit != catColors.end())
                slot.categoryColorHex = cit->second;

            auto lowId = ToLower(app.id);
            if (auto ait = oldAnim.find(lowId); ait != oldAnim.end())
            {
                slot.scale = ait->second.first;
                slot.bounceProgress = ait->second.second;
            }
            if (auto bit = m_iconBitmaps.find(lowId); bit != m_iconBitmaps.end())
                slot.iconBitmap = bit->second.get();
            else
                LoadSlotBitmapAsync(app.id, app.targetPath, app.customIconPath);

            m_slots.push_back(std::move(slot));
        }

        m_slots.push_back({ DockSlotKind::Manage, {}, L"自定义管理 Dock" });
        RecalculateMetrics();
        if (m_isVisible && m_hwndShown) RenderAndPresent();
    }

    void MacDockController::LoadSlotBitmapAsync(const std::wstring& appId, const std::wstring& targetPath, const std::wstring& customIconPath)
    {
        auto alive = m_aliveFlag;
        auto disp = m_dispatcher;
        auto* iconsPtr = &m_icons;

        std::thread([this, alive, disp, iconsPtr, appId, targetPath, customIconPath]()
        {
            auto pngPath = iconsPtr->GetOrExtractIconPng(targetPath, customIconPath);
            if (pngPath.empty() || !alive->load()) return;

            auto raw = std::make_unique<Gdiplus::Bitmap>(pngPath.c_str());
            if (!raw || raw->GetLastStatus() != Gdiplus::Ok || raw->GetWidth() == 0) return;

            int w = static_cast<int>(raw->GetWidth());
            int h = static_cast<int>(raw->GetHeight());
            auto copy = std::make_shared<std::unique_ptr<Gdiplus::Bitmap>>(
                std::make_unique<Gdiplus::Bitmap>(w, h, PixelFormat32bppPARGB));
            {
                Gdiplus::Graphics g(copy->get());
                g.DrawImage(raw.get(), 0, 0, w, h);
            }

            disp.TryEnqueue([this, alive, appId, copy]()
            {
                if (!alive->load() || m_disposed) return;
                auto lowId = ToLower(appId);
                m_iconBitmaps[lowId] = std::move(*copy);
                auto* ptr = m_iconBitmaps[lowId].get();
                for (auto& s : m_slots)
                    if (s.kind == DockSlotKind::App && EqualsIgnoreCase(s.appId, appId)) s.iconBitmap = ptr;
                if (m_isVisible && m_hwndShown) RenderAndPresent();
            });
        }).detach();
    }

    void MacDockController::RecalculateMetrics()
    {
        m_dpiScale = GetWindowDpiScale(m_hwnd);
        RECT work = GetPrimaryWorkArea();
        auto m = MacDockRenderer::CalculateCanvasDimensions(m_slots, m_store.config.dockSize, m_dpiScale, work.right - work.left);
        m_baseSize = m.baseSize;
        m_canvasW = m.canvasW;
        m_canvasH = m.canvasH;
    }

    void MacDockController::EnsureAnimating()
    {
        if (m_isVisible && !m_isAnimating)
        {
            m_isAnimating = true;
            m_lastFrameTicks = QpcNow();
            m_renderingToken = CompositionTarget::Rendering([this](auto const&, auto const&) { OnCompositionRendering(); });
        }
    }

    void MacDockController::StopAnimationLoop()
    {
        if (m_isAnimating)
        {
            m_isAnimating = false;
            CompositionTarget::Rendering(m_renderingToken);
            m_renderingToken = {};
        }
    }

    void MacDockController::OnCompositionRendering()
    {
        if (!m_isVisible || m_disposed) { StopAnimationLoop(); return; }

        LONGLONG now = QpcNow();
        float dt = std::clamp(static_cast<float>(now - m_lastFrameTicks) / static_cast<float>(m_qpcFreq.QuadPart), 0.001f, 0.05f);
        m_lastFrameTicks = now;

        float kScale = 1.0f - std::exp(-24.0f * dt);
        float kTip = 1.0f - std::exp(-22.0f * dt);
        float kSlide = 1.0f - std::exp(-18.0f * dt);
        bool needsMore = false;
        float radius = m_baseSize * 2.45f;

        for (auto& slot : m_slots)
        {
            float targetScale = 1.0f;
            if (m_isHovered && m_slideProgress < 0.35f)
            {
                float dist = std::fabs(m_mouseX - slot.baseCenterX);
                if (dist < radius)
                {
                    float wave = 0.5f * (1.0f + std::cos(kPi * dist / radius));
                    targetScale = 1.0f + (MacDockRenderer::MaxMagnification - 1.0f) * wave;
                }
            }
            float diff = targetScale - slot.scale;
            if (std::fabs(diff) > 0.002f) { slot.scale += diff * kScale; needsMore = true; }
            else slot.scale = targetScale;

            if (slot.bounceProgress >= 0.0f)
            {
                slot.bounceProgress += dt / 0.52f;
                if (slot.bounceProgress >= 1.0f) slot.bounceProgress = -1.0f;
                else needsMore = true;
            }
        }

        float targetTip = (m_isHovered && m_hoveredIndex >= 0 && m_slideProgress < 0.2f) ? 1.0f : 0.0f;
        float tipDiff = targetTip - m_tooltipAlpha;
        if (std::fabs(tipDiff) > 0.01f) { m_tooltipAlpha += tipDiff * kTip; needsMore = true; }
        else m_tooltipAlpha = targetTip;

        float targetSlide = (m_store.config.dockAutoHide && !m_autoHideRevealed) ? 1.0f : 0.0f;
        float slideDiff = targetSlide - m_slideProgress;
        if (std::fabs(slideDiff) > 0.005f) { m_slideProgress += slideDiff * kSlide; needsMore = true; }
        else m_slideProgress = targetSlide;

        if (m_store.config.dockAutoHide && !m_autoHideRevealed && m_slideProgress >= 0.99f)
        {
            HideNativeDockWindow();
            StopAnimationLoop();
            return;
        }

        if (!m_hwndShown) ShowNativeDockWindow();
        RenderAndPresent();
        if (!needsMore) StopAnimationLoop();
    }

    float MacDockController::ComputeRestPillWidthPx() const
    {
        float gap = 8.0f * m_dpiScale;
        float padX = 12.0f * m_dpiScale;
        bool hasApps = std::any_of(m_slots.begin(), m_slots.end(), [](const DockSlot& s) { return s.kind == DockSlotKind::App; });
        int dividerCount = hasApps ? 2 : 1;
        float dividerW = 12.0f * m_dpiScale;
        int n = static_cast<int>(m_slots.size());
        return n * m_baseSize + std::max(0, n - 1) * gap + dividerCount * dividerW + padX * 2.0f;
    }

    void MacDockController::OnEdgePollTick()
    {
        if (!m_isVisible || !m_store.config.dockAutoHide) return;
        POINT pt{};
        if (!GetCursorPos(&pt)) return;

        RECT work = GetPrimaryWorkArea();
        float centerX = (work.left + work.right) * 0.5f;
        float restPillW = std::max(140.0f * m_dpiScale, ComputeRestPillWidthPx());

        if (!m_autoHideRevealed)
        {
            float halfZone = restPillW * 0.5f + 10.0f * m_dpiScale;
            bool inSpanX = pt.x >= centerX - halfZone && pt.x <= centerX + halfZone;
            bool atBottom = pt.y >= work.bottom - 6 && pt.y <= work.bottom + 48;
            if (inSpanX && atBottom)
            {
                m_autoHideRevealed = true;
                m_outsideSinceTicks = 0;
                ShowNativeDockWindow();
                EnsureAnimating();
            }
            return;
        }

        float activeLeft = m_shelfRect.Width > 10.0f ? m_lastWinX + m_shelfRect.X - 14.0f * m_dpiScale : centerX - restPillW * 0.5f - 14.0f * m_dpiScale;
        float activeRight = m_shelfRect.Width > 10.0f ? m_lastWinX + m_shelfRect.GetRight() + 14.0f * m_dpiScale : centerX + restPillW * 0.5f + 14.0f * m_dpiScale;
        float activeTop = m_shelfRect.Width > 10.0f ? m_lastWinY + m_shelfRect.Y - m_baseSize * 0.65f - 12.0f * m_dpiScale : work.bottom - m_baseSize * 2.2f;
        bool inActive = pt.x >= activeLeft && pt.x <= activeRight && pt.y >= activeTop && pt.y <= work.bottom + 56;

        if (inActive || m_contextMenuOpen || m_pressedIndex >= 0) { m_outsideSinceTicks = 0; return; }

        LONGLONG now = QpcNow();
        if (m_outsideSinceTicks == 0) { m_outsideSinceTicks = now; return; }
        double elapsedMs = static_cast<double>(now - m_outsideSinceTicks) * 1000.0 / static_cast<double>(m_qpcFreq.QuadPart);
        if (elapsedMs >= 260.0)
        {
            m_autoHideRevealed = false;
            m_isHovered = false;
            m_hoveredIndex = -1;
            m_outsideSinceTicks = 0;
            EnsureAnimating();
        }
    }

    bool MacDockController::EnsurePersistentSurface(int width, int height)
    {
        if (m_dibSurface && m_dibW == width && m_dibH == height) return true;
        ReleasePersistentSurface();

        HDC screenDc = GetDC(nullptr);
        m_dibDc = CreateCompatibleDC(screenDc);
        ReleaseDC(nullptr, screenDc);
        if (!m_dibDc) return false;

        BITMAPINFO bi{};
        bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bi.bmiHeader.biWidth = width;
        bi.bmiHeader.biHeight = -height;
        bi.bmiHeader.biPlanes = 1;
        bi.bmiHeader.biBitCount = 32;
        bi.bmiHeader.biCompression = BI_RGB;

        m_dibBitmap = CreateDIBSection(m_dibDc, &bi, DIB_RGB_COLORS, &m_dibBits, nullptr, 0);
        if (!m_dibBitmap || !m_dibBits) { ReleasePersistentSurface(); return false; }

        m_dibOldBitmap = SelectObject(m_dibDc, m_dibBitmap);
        m_dibSurface = std::make_unique<Gdiplus::Bitmap>(width, height, width * 4, PixelFormat32bppPARGB, static_cast<BYTE*>(m_dibBits));
        m_dibW = width;
        m_dibH = height;
        return true;
    }

    void MacDockController::ReleasePersistentSurface()
    {
        m_dibSurface.reset();
        if (m_dibDc)
        {
            if (m_dibOldBitmap) SelectObject(m_dibDc, m_dibOldBitmap);
            if (m_dibBitmap) DeleteObject(m_dibBitmap);
            DeleteDC(m_dibDc);
        }
        m_dibDc = nullptr;
        m_dibBitmap = nullptr;
        m_dibOldBitmap = nullptr;
        m_dibBits = nullptr;
        m_dibW = 0;
        m_dibH = 0;
    }

    void MacDockController::RenderAndPresent()
    {
        if (!m_hwnd || m_disposed) return;
        if (!EnsurePersistentSurface(m_canvasW, m_canvasH) || !m_dibSurface) return;

        float slidePx = m_slideProgress * (m_baseSize + 44.0f * m_dpiScale);
        float cornerRadius = 21.0f * m_dpiScale;
        MacDockRenderer::RenderFrameInto(*m_dibSurface, m_slots, m_canvasW, m_canvasH, m_baseSize, m_dpiScale,
            m_isDark, m_backdropLayer.IsHardwareBlurActive(), m_hoveredIndex, m_mouseX, m_tooltipAlpha, slidePx,
            m_shelfRect, cornerRadius);

        RECT work = GetPrimaryWorkArea();
        int marginPx = static_cast<int>(std::lround(m_store.config.dockBottomMargin * m_dpiScale));
        int winX = work.left + (work.right - work.left - m_canvasW) / 2;
        int winY = work.bottom - m_canvasH - marginPx;
        m_lastWinX = winX;
        m_lastWinY = winY;

        HDC screenDc = GetDC(nullptr);
        POINT dstPt = { winX, winY };
        POINT srcPt = { 0, 0 };
        SIZE sz = { m_canvasW, m_canvasH };
        BLENDFUNCTION blend = { AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
        UpdateLayeredWindow(m_hwnd, screenDc, &dstPt, &sz, m_dibDc, &srcPt, 0, &blend, ULW_ALPHA);
        ReleaseDC(nullptr, screenDc);

        bool showBackdrop = m_isVisible && m_slideProgress < 0.96f;
        m_backdropLayer.SyncWindowAndPill(m_hwnd, winX, winY, m_canvasW, m_canvasH, m_shelfRect, cornerRadius, showBackdrop);
    }

    int MacDockController::HitTestSlot(float x, float y) const
    {
        for (size_t i = 0; i < m_slots.size(); ++i)
        {
            if (m_slots[i].hitRect.Contains(x, y)) return static_cast<int>(i);
        }
        return -1;
    }

    void MacDockController::ClearPressedState()
    {
        for (auto& s : m_slots) s.isPressed = false;
        m_pressedIndex = -1;
    }

    void MacDockController::HandleSlotClick(size_t index)
    {
        if (index >= m_slots.size()) return;
        auto& slot = m_slots[index];
        slot.bounceProgress = 0.0f;
        EnsureAnimating();

        if (slot.kind == DockSlotKind::Home) { if (OnToggleMainWindow) OnToggleMainWindow(); }
        else if (slot.kind == DockSlotKind::Manage) { if (OnManageDock) OnManageDock(); }
        else if (slot.kind == DockSlotKind::App && OnLaunchApp) OnLaunchApp(slot.appId, false);
    }

    void MacDockController::OnMouseMove(LPARAM lParam)
    {
        m_mouseX = static_cast<float>(GET_X_LPARAM(lParam));
        m_mouseY = static_cast<float>(GET_Y_LPARAM(lParam));

        if (!m_isTrackingMouse)
        {
            TRACKMOUSEEVENT tme{ sizeof(tme), TME_LEAVE, m_hwnd, 0 };
            TrackMouseEvent(&tme);
            m_isTrackingMouse = true;
        }

        int hit = HitTestSlot(m_mouseX, m_mouseY);
        bool inShelf = m_shelfRect.Contains(m_mouseX, m_mouseY) || hit >= 0;
        m_isHovered = inShelf;
        m_hoveredIndex = hit;
        EnsureAnimating();
    }

    void MacDockController::ShowContextMenu(int clientX, int clientY)
    {
        HMENU menu = CreatePopupMenu();
        if (!menu) return;

        int idx = HitTestSlot(static_cast<float>(clientX), static_cast<float>(clientY));
        bool isApp = idx >= 0 && idx < static_cast<int>(m_slots.size()) && m_slots[idx].kind == DockSlotKind::App;
        std::wstring targetAppId = isApp ? m_slots[idx].appId : std::wstring{};

        if (isApp)
        {
            AppendMenuW(menu, MF_STRING, CmdLaunch, (L"启动 " + m_slots[idx].label).c_str());
            AppendMenuW(menu, MF_STRING, CmdLaunchAdmin, L"以管理员身份运行");
            AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
            AppendMenuW(menu, MF_STRING, CmdMoveLeft, L"向左移动");
            AppendMenuW(menu, MF_STRING, CmdMoveRight, L"向右移动");
            AppendMenuW(menu, MF_STRING, CmdRemove, L"从 Dock 移除");
            AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        }

        AppendMenuW(menu, MF_STRING, CmdManage, L"自定义管理 Dock...");
        AppendMenuW(menu, MF_STRING, CmdToggleMain, L"显示 / 隐藏主界面");
        AppendMenuW(menu, MF_STRING, CmdHideDock, L"关闭底部 Dock");

        POINT pt{};
        GetCursorPos(&pt);
        m_contextMenuOpen = true;
        SetForegroundWindow(m_hwnd);
        UINT cmd = TrackPopupMenuEx(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_BOTTOMALIGN, pt.x, pt.y, m_hwnd, nullptr);
        PostMessageW(m_hwnd, WM_NULL, 0, 0);
        DestroyMenu(menu);
        m_contextMenuOpen = false;

        switch (cmd)
        {
        case CmdLaunch: if (OnLaunchApp && !targetAppId.empty()) OnLaunchApp(targetAppId, false); break;
        case CmdLaunchAdmin: if (OnLaunchApp && !targetAppId.empty()) OnLaunchApp(targetAppId, true); break;
        case CmdMoveLeft: if (OnMoveDockApp && !targetAppId.empty()) OnMoveDockApp(targetAppId, -1); break;
        case CmdMoveRight: if (OnMoveDockApp && !targetAppId.empty()) OnMoveDockApp(targetAppId, +1); break;
        case CmdRemove: if (OnRemoveDockApp && !targetAppId.empty()) OnRemoveDockApp(targetAppId); break;
        case CmdManage: if (OnManageDock) OnManageDock(); break;
        case CmdToggleMain: if (OnToggleMainWindow) OnToggleMainWindow(); break;
        case CmdHideDock: if (OnHideDock) OnHideDock(); break;
        default: break;
        }
    }

    LRESULT MacDockController::HandleWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
    {
        switch (msg)
        {
        case WM_MOUSEMOVE:
            OnMouseMove(lParam);
            return 0;
        case WM_MOUSELEAVE:
            m_isTrackingMouse = false;
            m_isHovered = false;
            m_hoveredIndex = -1;
            ClearPressedState();
            EnsureAnimating();
            return 0;
        case WM_LBUTTONDOWN:
            m_pressedIndex = HitTestSlot(static_cast<float>(GET_X_LPARAM(lParam)), static_cast<float>(GET_Y_LPARAM(lParam)));
            if (m_pressedIndex >= 0) { m_slots[m_pressedIndex].isPressed = true; RenderAndPresent(); }
            return 0;
        case WM_LBUTTONUP:
        {
            int upIdx = HitTestSlot(static_cast<float>(GET_X_LPARAM(lParam)), static_cast<float>(GET_Y_LPARAM(lParam)));
            int clicked = (m_pressedIndex >= 0 && upIdx == m_pressedIndex) ? m_pressedIndex : -1;
            ClearPressedState();
            if (clicked >= 0) HandleSlotClick(static_cast<size_t>(clicked));
            else RenderAndPresent();
            return 0;
        }
        case WM_RBUTTONUP:
            ShowContextMenu(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam));
            return 0;
        case WM_SETCURSOR:
            SetCursor(LoadCursorW(nullptr, m_hoveredIndex >= 0 ? IDC_HAND : IDC_ARROW));
            return TRUE;
        case WM_DROPFILES:
        {
            auto files = ExtractDroppedFiles(reinterpret_cast<HDROP>(wParam));
            if (!files.empty() && OnFilesDropped) OnFilesDropped(files);
            return 0;
        }
        case WM_DISPLAYCHANGE:
        case WM_DPICHANGED:
            m_backdropLayer.InvalidateBounds();
            RecalculateMetrics();
            if (m_isVisible && m_hwndShown) RenderAndPresent();
            return 0;
        default:
            return DefWindowProcW(hwnd, msg, wParam, lParam);
        }
    }

    LRESULT CALLBACK MacDockController::StaticWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
    {
        MacDockController* self = nullptr;
        if (msg == WM_NCCREATE)
        {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
            self = reinterpret_cast<MacDockController*>(cs->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        }
        else
        {
            self = reinterpret_cast<MacDockController*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        }
        return self ? self->HandleWndProc(hwnd, msg, wParam, lParam) : DefWindowProcW(hwnd, msg, wParam, lParam);
    }

    void MacDockController::Dispose()
    {
        if (m_disposed) return;
        m_disposed = true;
        m_aliveFlag->store(false);
        StopAnimationLoop();
        m_edgePollTimer.Stop();
        m_backdropLayer.Dispose();
        ReleasePersistentSurface();
        m_iconBitmaps.clear();
        if (m_hwnd) { DestroyWindow(m_hwnd); m_hwnd = nullptr; }
    }
}
