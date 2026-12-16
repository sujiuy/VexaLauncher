#include "pch.h"
#include "EdgeDrawerWindow.xaml.h"
#if __has_include("EdgeDrawerWindow.g.cpp")
#include "EdgeDrawerWindow.g.cpp"
#endif
#include "Helpers/Win32Utils.h"
#include "UI/UiHelpers.h"

using namespace winrt;
using namespace winrt::Microsoft::UI;
using namespace winrt::Microsoft::UI::Windowing;
using namespace winrt::Microsoft::UI::Xaml;
using namespace winrt::Microsoft::UI::Xaml::Controls;
using namespace winrt::Microsoft::UI::Xaml::Media;
using namespace winrt::Windows::ApplicationModel::DataTransfer;
using namespace winrt::Windows::Graphics;
using namespace ::VexaLauncher::Helpers;
using namespace ::VexaLauncher::Models;
using namespace ::VexaLauncher::UI;

namespace winrt::VexaLauncher::implementation
{
    namespace
    {
        LONGLONG EdgeQpcNow()
        {
            LARGE_INTEGER li{};
            QueryPerformanceCounter(&li);
            return li.QuadPart;
        }
    }

    EdgeDrawerWindow::EdgeDrawerWindow()
    {
        InitializeComponent();
        ExtendsContentIntoTitleBar(true);
        QueryPerformanceFrequency(&m_qpcFreq);

        auto native = this->try_as<IWindowNative>();
        if (native) native->get_WindowHandle(&m_hwnd);
        if (m_hwnd)
        {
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

            LONG_PTR ex = GetWindowLongPtrW(m_hwnd, GWL_EXSTYLE);
            SetWindowLongPtrW(m_hwnd, GWL_EXSTYLE, (ex | WS_EX_TOOLWINDOW) & ~WS_EX_APPWINDOW);

            LONG_PTR style = GetWindowLongPtrW(m_hwnd, GWL_STYLE);
            LONG_PTR cleanStyle = (style & ~(WS_CAPTION | WS_THICKFRAME | WS_BORDER | WS_DLGFRAME)) | WS_POPUP;
            SetWindowLongPtrW(m_hwnd, GWL_STYLE, cleanStyle);
            SetWindowPos(m_hwnd, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_FRAMECHANGED);

            ApplyFramelessDwmAttributes(true);
            m_appWindow.Hide();
        }

        m_pollTimer.Interval(std::chrono::milliseconds(60));
        m_pollTimer.Tick([this](auto const&, auto const&) { OnPollTick(); });
    }

    void EdgeDrawerWindow::BindStore(LauncherDataStore* store)
    {
        m_store = store;
        RebuildAppsList();
    }

    bool EdgeDrawerWindow::IsRightEdge() const
    {
        return !m_store || !EqualsIgnoreCase(m_store->config.edgeDrawerSide, L"Left");
    }

    void EdgeDrawerWindow::ApplyFramelessDwmAttributes(bool isDark)
    {
        if (!m_hwnd) return;
        int dark = isDark ? 1 : 0;
        DwmSetWindowAttribute(m_hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark, sizeof(dark));
        int corner = DWMWCP_ROUND;
        DwmSetWindowAttribute(m_hwnd, DWMWA_WINDOW_CORNER_PREFERENCE, &corner, sizeof(corner));
        COLORREF noBorder = DWMWA_COLOR_NONE;
        DwmSetWindowAttribute(m_hwnd, DWMWA_BORDER_COLOR, &noBorder, sizeof(noBorder));
        MARGINS m = { -1, -1, -1, -1 };
        DwmExtendFrameIntoClientArea(m_hwnd, &m);
    }

    void EdgeDrawerWindow::ShowDrawer()
    {
        m_isShown = true;
        ApplyConfig();
        if (m_appWindow) m_appWindow.Show(false);
        ApplyFramelessDwmAttributes(DrawerRoot().ActualTheme() != ElementTheme::Light);
        m_pollTimer.Start();
    }

    void EdgeDrawerWindow::HideDrawer()
    {
        m_isShown = false;
        StopAnimation();
        m_pollTimer.Stop();
        if (m_appWindow) m_appWindow.Hide();
    }

    void EdgeDrawerWindow::ApplyTheme(ElementTheme theme)
    {
        DrawerRoot().RequestedTheme(theme);
        bool isDark = (theme == ElementTheme::Dark)
            || (theme == ElementTheme::Default && DrawerRoot().ActualTheme() != ElementTheme::Light);
        ApplyFramelessDwmAttributes(isDark);
    }

    void EdgeDrawerWindow::ApplyConfig()
    {
        bool isRight = IsRightEdge();
        LeftHandleCol().Width(isRight ? GridLengthHelper::FromPixels(10) : GridLengthHelper::FromPixels(0));
        RightHandleCol().Width(isRight ? GridLengthHelper::FromPixels(0) : GridLengthHelper::FromPixels(10));
        LeftHandle().Visibility(isRight ? Visibility::Visible : Visibility::Collapsed);
        RightHandle().Visibility(isRight ? Visibility::Collapsed : Visibility::Visible);
        BodyGrid().Padding(isRight ? Thickness{ 4, 10, 10, 10 } : Thickness{ 10, 10, 4, 10 });

        bool autoHide = m_store ? m_store->config.edgeDrawerAutoHide : true;
        if (!autoHide || m_isPinnedOpen) { m_isExpanded = true; m_openProgress = 1.0f; }
        else if (!m_isExpanded) { m_openProgress = 0.0f; }

        RecalculateBounds();
        ApplyCurrentPosition();
        UpdatePinVisual();
    }

    void EdgeDrawerWindow::RecalculateBounds()
    {
        if (!m_hwnd || !m_appWindow) return;
        double scale = GetWindowDpiScale(m_hwnd);
        m_widthPx = static_cast<int>(std::lround(DrawerWidthDip * scale));
        m_heightPx = static_cast<int>(std::lround(DrawerHeightDip * scale));
        m_peekPx = std::max(8, static_cast<int>(std::lround(PeekWidthDip * scale)));

        RECT work = GetPrimaryWorkArea();
        int availH = std::max(0, static_cast<int>(work.bottom - work.top) - m_heightPx);
        int pctRaw = m_store ? m_store->config.edgeDrawerVerticalPercent : 40;
        double pct = std::clamp(pctRaw, 5, 95) / 100.0;
        m_winY = work.top + static_cast<int>(std::lround(availH * pct));

        m_appWindow.Resize(SizeInt32{ m_widthPx, m_heightPx });

        int inset = std::max(2, static_cast<int>(std::ceil(2.5 * scale)));
        int rad = static_cast<int>(26.0 * scale);
        HRGN rgn = CreateRoundRectRgn(inset, inset, m_widthPx - inset, m_heightPx - inset, rad, rad);
        if (rgn && SetWindowRgn(m_hwnd, rgn, TRUE) == 0) DeleteObject(rgn);
    }

    void EdgeDrawerWindow::ApplyCurrentPosition()
    {
        if (!m_appWindow) return;
        RECT work = GetPrimaryWorkArea();
        bool isRight = IsRightEdge();
        int margin = 4;
        int collapsedX = isRight ? (work.right - m_peekPx) : (work.left - m_widthPx + m_peekPx);
        int expandedX = isRight ? (work.right - m_widthPx - margin) : (work.left + margin);
        m_currentX = static_cast<int>(std::lround(collapsedX + (expandedX - collapsedX) * m_openProgress));
        m_appWindow.Move(PointInt32{ m_currentX, m_winY });
    }

    void EdgeDrawerWindow::EnsureAnimating()
    {
        if (m_isShown && !m_isAnimating)
        {
            m_isAnimating = true;
            m_lastFrameTicks = EdgeQpcNow();
            m_renderingToken = CompositionTarget::Rendering([this](auto const&, auto const&) { OnCompositionRendering(); });
        }
    }

    void EdgeDrawerWindow::StopAnimation()
    {
        if (m_isAnimating)
        {
            m_isAnimating = false;
            CompositionTarget::Rendering(m_renderingToken);
            m_renderingToken = {};
        }
    }

    void EdgeDrawerWindow::OnCompositionRendering()
    {
        if (!m_isShown) { StopAnimation(); return; }
        LONGLONG now = EdgeQpcNow();
        float dt = std::clamp(static_cast<float>(now - m_lastFrameTicks) / static_cast<float>(m_qpcFreq.QuadPart), 0.001f, 0.05f);
        m_lastFrameTicks = now;

        bool autoHide = m_store ? m_store->config.edgeDrawerAutoHide : true;
        float target = (!autoHide || m_isPinnedOpen || m_isExpanded) ? 1.0f : 0.0f;
        float diff = target - m_openProgress;
        if (std::fabs(diff) > 0.004f)
        {
            m_openProgress += diff * (1.0f - std::exp(-20.0f * dt));
            ApplyCurrentPosition();
        }
        else
        {
            m_openProgress = target;
            ApplyCurrentPosition();
            StopAnimation();
        }
    }

    void EdgeDrawerWindow::OnPollTick()
    {
        if (!m_isShown || !m_store || !m_store->config.edgeDrawerAutoHide || m_isPinnedOpen) return;
        POINT pt{};
        if (!GetCursorPos(&pt)) return;

        RECT work = GetPrimaryWorkArea();
        bool inY = pt.y >= m_winY - 6 && pt.y <= m_winY + m_heightPx + 6;
        if (!m_isExpanded)
        {
            bool atEdge = IsRightEdge() ? (pt.x >= work.right - m_peekPx - 4) : (pt.x <= work.left + m_peekPx + 4);
            if (inY && atEdge) { m_isExpanded = true; m_outsideSinceTicks = 0; EnsureAnimating(); }
            return;
        }

        bool inside = pt.x >= m_currentX - 12 && pt.x <= m_currentX + m_widthPx + 12 && inY;
        if (inside || m_contextMenuOpen) { m_outsideSinceTicks = 0; return; }

        LONGLONG now = EdgeQpcNow();
        if (m_outsideSinceTicks == 0) { m_outsideSinceTicks = now; return; }
        if (static_cast<double>(now - m_outsideSinceTicks) * 1000.0 / static_cast<double>(m_qpcFreq.QuadPart) >= 300.0)
        {
            m_isExpanded = false;
            m_outsideSinceTicks = 0;
            EnsureAnimating();
        }
    }

    void EdgeDrawerWindow::RebuildAppsList()
    {
        AppsStack().Children().Clear();
        if (!m_store)
        {
            EmptyStatePanel().Visibility(Visibility::Visible);
            AppsScroll().Visibility(Visibility::Collapsed);
            return;
        }

        std::unordered_map<std::wstring, const AppCategory*> catMap;
        for (const auto& c : m_store->categories) catMap[ToLower(c.id)] = &c;
        std::unordered_map<std::wstring, const LauncherAppItem*> appMap;
        for (const auto& a : m_store->apps) appMap[ToLower(a.id)] = &a;

        int added = 0;
        for (const auto& id : m_store->edgeDrawerAppIds)
        {
            auto it = appMap.find(ToLower(id));
            if (it == appMap.end()) continue;
            const auto& app = *it->second;
            std::wstring catName = L"未分类", catColor = L"#64748B";
            if (auto cit = catMap.find(ToLower(app.categoryId)); cit != catMap.end())
            {
                catName = cit->second->name;
                catColor = cit->second->colorHex;
            }

            Border row;
            row.CornerRadius({ 8, 8, 8, 8 });
            row.Padding({ 9, 7, 9, 7 });
            if (auto bg = TryThemeBrush(L"SubtleFillColorSecondaryBrush")) row.Background(bg);
            ToolTipService::SetToolTip(row, box_value(app.name + L"\n" + app.targetPath));

            row.PointerEntered([](IInspectable const& s, auto const&)
            {
                if (auto b = s.try_as<Border>())
                    if (auto br = TryThemeBrush(L"SubtleFillColorTertiaryBrush")) b.Background(br);
            });
            row.PointerExited([](IInspectable const& s, auto const&)
            {
                if (auto b = s.try_as<Border>())
                    if (auto br = TryThemeBrush(L"SubtleFillColorSecondaryBrush")) b.Background(br);
            });

            Grid g; g.ColumnSpacing(10);
            ColumnDefinition c0; c0.Width(GridLengthHelper::FromPixels(30));
            ColumnDefinition c1; c1.Width(GridLengthHelper::FromValueAndType(1, GridUnitType::Star));
            g.ColumnDefinitions().Append(c0); g.ColumnDefinitions().Append(c1);
            g.Children().Append(CreateAppIconVisual(app, catColor, 28, 14, 7));

            StackPanel txt; txt.VerticalAlignment(VerticalAlignment::Center); txt.Spacing(1); Grid::SetColumn(txt, 1);
            TextBlock nt; nt.Text(app.name); nt.FontSize(12.5);
            if (auto st = TryThemeStyle(L"BodyStrongTextBlockStyle")) nt.Style(st);
            nt.TextTrimming(TextTrimming::CharacterEllipsis);
            TextBlock ct; ct.Text(catName); ct.FontSize(10.5);
            if (auto sec = TryThemeBrush(L"TextFillColorSecondaryBrush")) ct.Foreground(sec);
            ct.TextTrimming(TextTrimming::CharacterEllipsis);
            txt.Children().Append(nt); txt.Children().Append(ct);
            g.Children().Append(txt);
            row.Child(g);

            auto appId = app.id;
            row.Tapped([this, appId](auto const&, auto const&) { if (OnLaunchApp) OnLaunchApp(appId, false); });
            row.RightTapped([this, appId, appName = app.name](IInspectable const& s, Microsoft::UI::Xaml::Input::RightTappedRoutedEventArgs const& e)
            {
                e.Handled(true);
                auto fe = s.try_as<FrameworkElement>();
                if (!fe) return;
                MenuFlyout fly;
                fly.Closed([this](auto const&, auto const&) { m_contextMenuOpen = false; });

                MenuFlyoutItem mLaunch; mLaunch.Text(L"启动 " + appName); FontIcon fi1; fi1.Glyph(L"\uE768"); mLaunch.Icon(fi1);
                mLaunch.Click([this, appId](auto const&, auto const&) { if (OnLaunchApp) OnLaunchApp(appId, false); });
                fly.Items().Append(mLaunch);

                MenuFlyoutItem mAdmin; mAdmin.Text(L"以管理员身份运行"); FontIcon fi2; fi2.Glyph(L"\uEA18"); mAdmin.Icon(fi2);
                mAdmin.Click([this, appId](auto const&, auto const&) { if (OnLaunchApp) OnLaunchApp(appId, true); });
                fly.Items().Append(mAdmin);

                fly.Items().Append(MenuFlyoutSeparator());

                MenuFlyoutItem mRem; mRem.Text(L"从小窗口移除"); FontIcon fi3; fi3.Glyph(L"\uE74D"); mRem.Icon(fi3);
                mRem.Click([this, appId](auto const&, auto const&) { if (OnRemoveFromDrawer) OnRemoveFromDrawer(appId); });
                fly.Items().Append(mRem);

                m_contextMenuOpen = true;
                fly.ShowAt(fe);
            });

            AppsStack().Children().Append(row);
            ++added;
        }

        EmptyStatePanel().Visibility(added == 0 ? Visibility::Visible : Visibility::Collapsed);
        AppsScroll().Visibility(added > 0 ? Visibility::Visible : Visibility::Collapsed);
    }

    void EdgeDrawerWindow::UpdatePinVisual()
    {
        PinOpenIcon().Glyph(m_isPinnedOpen ? L"\uE840" : L"\uE718");
        ToolTipService::SetToolTip(PinOpenBtn(), box_value(m_isPinnedOpen ? L"已固定展开（点击恢复自动贴边隐藏）" : L"钉住窗口（暂停自动贴边隐藏）"));
    }

    void EdgeDrawerWindow::OnTogglePinOpenClick(IInspectable const&, RoutedEventArgs const&)
    {
        m_isPinnedOpen = !m_isPinnedOpen;
        if (m_isPinnedOpen) m_isExpanded = true;
        UpdatePinVisual();
        EnsureAnimating();
    }

    void EdgeDrawerWindow::OnManageAppsClick(IInspectable const&, RoutedEventArgs const&)
    {
        if (OnManageApps) OnManageApps();
    }

    void EdgeDrawerWindow::OnDrawerDragOver(IInspectable const&, DragEventArgs const& e)
    {
        if (e.DataView().Contains(StandardDataFormats::StorageItems()))
        {
            e.AcceptedOperation(DataPackageOperation::Copy);
            DropHighlight().Visibility(Visibility::Visible);
        }
    }

    void EdgeDrawerWindow::OnDrawerDragLeave(IInspectable const&, DragEventArgs const&)
    {
        DropHighlight().Visibility(Visibility::Collapsed);
    }

    fire_and_forget EdgeDrawerWindow::OnDrawerDrop(IInspectable const&, DragEventArgs const& e)
    {
        auto def = e.GetDeferral();
        DropHighlight().Visibility(Visibility::Collapsed);
        std::vector<std::wstring> paths;
        try
        {
            if (e.DataView().Contains(StandardDataFormats::StorageItems()))
            {
                auto items = co_await e.DataView().GetStorageItemsAsync();
                for (auto const& it : items)
                    if (!it.Path().empty()) paths.push_back(std::wstring(it.Path()));
            }
        }
        catch (...) {}
        def.Complete();
        if (!paths.empty() && OnFilesDropped) OnFilesDropped(paths);
    }

    void EdgeDrawerWindow::ShutdownDrawer()
    {
        HideDrawer();
        try { Close(); } catch (...) {}
    }
}
