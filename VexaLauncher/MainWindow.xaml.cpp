#include "pch.h"
#include "MainWindow.xaml.h"
#if __has_include("MainWindow.g.cpp")
#include "MainWindow.g.cpp"
#endif
#include "Helpers/Win32Utils.h"
#include "Services/AppScannerService.h"
#include "Services/StartupService.h"
#include "UI/SettingsPanelBuilder.h"

using namespace winrt;
using namespace winrt::Microsoft::UI;
using namespace winrt::Microsoft::UI::Composition::SystemBackdrops;
using namespace winrt::Microsoft::UI::Windowing;
using namespace winrt::Microsoft::UI::Xaml;
using namespace winrt::Microsoft::UI::Xaml::Controls;
using namespace winrt::Microsoft::UI::Xaml::Input;
using namespace winrt::Microsoft::UI::Xaml::Media;
using namespace winrt::Windows::ApplicationModel::DataTransfer;
using namespace winrt::Windows::Graphics;
using namespace ::VexaLauncher::Helpers;
using namespace ::VexaLauncher::Models;
using namespace ::VexaLauncher::Services;
using namespace ::VexaLauncher::Dock;
using namespace ::VexaLauncher::UI;

namespace winrt::VexaLauncher::implementation
{
    namespace
    {
        constexpr const wchar_t* kSectionFrequent = L"frequent";
        constexpr const wchar_t* kSectionAll = L"all";
        constexpr const wchar_t* kSectionSettings = L"settings";
        constexpr const wchar_t* kCategoryPrefix = L"cat:";

        GridView MakeWrapGrid(bool insideScrollViewer)
        {
            GridView gv;
            gv.SelectionMode(ListViewSelectionMode::None);
            gv.IsItemClickEnabled(false);
            if (insideScrollViewer)
            {
                ScrollViewer::SetVerticalScrollMode(gv, ScrollMode::Disabled);
                ScrollViewer::SetVerticalScrollBarVisibility(gv, ScrollBarVisibility::Disabled);
            }
            return gv;
        }
    }

    MainWindow::MainWindow() : MainWindow(false) {}

    MainWindow::MainWindow(bool launchedFromBoot)
        : m_launchedFromBoot(launchedFromBoot), m_icons(m_storage.DataDirectory())
    {
        InitializeComponent();

        auto native = this->try_as<IWindowNative>();
        if (native) native->get_WindowHandle(&m_hwnd);
        if (m_hwnd)
        {
            auto winId = GetWindowIdFromWindow(m_hwnd);
            m_appWindow = AppWindow::GetFromWindowId(winId);
        }
        ConfigureWindowShell();

        m_messageHook = std::make_unique<WindowMessageHook>(m_hwnd);
        UINT activateInstanceMsg = RegisterWindowMessageW(L"VexaLauncher_ActivateExistingInstance");
        m_messageHook->AddHandler([this, activateInstanceMsg](UINT msg, WPARAM wParam, LPARAM) -> bool
        {
            if (activateInstanceMsg != 0 && msg == activateInstanceMsg)
            {
                DispatcherQueue().TryEnqueue([this]() { ShowMainWindow(false); });
                return true;
            }
            if (msg == WM_SYSCOMMAND && (wParam & 0xFFF0) == SC_MINIMIZE && m_store.config.minimizeToTray)
            {
                DispatcherQueue().TryEnqueue([this]() { HideMainWindowToTray(); });
                return true;
            }
            return false;
        });

        m_hotkeyService = std::make_unique<HotkeyService>(*m_messageHook);
        m_hotkeyService->OnHotkeyPressed = [this]()
        {
            DispatcherQueue().TryEnqueue([this]() { ToggleMainWindowVisibility(true); });
        };

        m_trayService = std::make_unique<TrayIconService>(*m_messageHook);
        m_trayService->IsMainWindowVisibleProvider = [this]() { return m_hwnd && IsWindowVisible(m_hwnd) != FALSE; };
        m_trayService->IsDockVisibleProvider = [this]() { return m_dockController && m_dockController->IsDockVisible(); };
        m_trayService->IsEdgeDrawerVisibleProvider = [this]() { return m_edgeDrawer && m_edgeDrawer->IsDrawerVisible(); };
        m_trayService->OnToggleMainWindow = [this]() { DispatcherQueue().TryEnqueue([this]() { ToggleMainWindowVisibility(false); }); };
        m_trayService->OnShowMainWindow = [this]() { DispatcherQueue().TryEnqueue([this]() { ShowMainWindow(false); }); };
        m_trayService->OnToggleDock = [this]()
        {
            DispatcherQueue().TryEnqueue([this]()
            {
                m_store.config.showDock = !m_store.config.showDock;
                SyncDockState();
                SaveStore();
                if (m_currentSection == kSectionSettings) RefreshActiveView();
            });
        };
        m_trayService->OnToggleEdgeDrawer = [this]()
        {
            DispatcherQueue().TryEnqueue([this]()
            {
                m_store.config.showEdgeDrawer = !m_store.config.showEdgeDrawer;
                SyncEdgeDrawerState();
                SaveStore();
                if (m_currentSection == kSectionSettings) RefreshActiveView();
            });
        };
        m_trayService->OnManageDock = [this]()
        {
            DispatcherQueue().TryEnqueue([this]()
            {
                ShowMainWindow(false);
                ShowQuickListDialogAsync(QuickListTargetMode::Dock);
            });
        };
        m_trayService->OnOpenSettings = [this]()
        {
            DispatcherQueue().TryEnqueue([this]()
            {
                ShowMainWindow(false);
                SelectSection(kSectionSettings);
            });
        };
        m_trayService->OnExit = [this]() { DispatcherQueue().TryEnqueue([this]() { ExitApplication(); }); };

        m_toastTimer.Interval(std::chrono::milliseconds(3200));
        m_toastTimer.Tick([this](auto const&, auto const&) { m_toastTimer.Stop(); ToastBar().IsOpen(false); });

        if (m_appWindow)
        {
            m_appWindow.Closing([this](auto const&, AppWindowClosingEventArgs const& args)
            {
                if (!m_isForceExiting && m_store.config.closeToTray)
                {
                    args.Cancel(true);
                    HideMainWindowToTray();
                }
            });
        }

        Closed([this](auto const&, auto const&)
        {
            m_aliveFlag->store(false);
            if (m_dockController) { m_dockController->Dispose(); m_dockController.reset(); }
            if (m_edgeDrawer) { m_edgeDrawer->ShutdownDrawer(); m_edgeDrawer = nullptr; }
            m_trayService.reset();
            m_hotkeyService.reset();
            m_messageHook.reset();
        });

        InitializeLauncher();
    }

    void MainWindow::ConfigureWindowShell()
    {
        ExtendsContentIntoTitleBar(true);
        SetTitleBar(AppTitleBar());
        if (!m_appWindow) return;

        m_appWindow.Resize(SizeInt32{ 1180, 760 });
        m_appWindow.Title(L"Vexa Launcher");

        if (HICON hIcon = static_cast<HICON>(LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(1), IMAGE_ICON, 0, 0, LR_DEFAULTSIZE | LR_SHARED)))
        {
            m_appWindow.SetIcon(GetIconIdFromIcon(hIcon));
        }

        auto display = DisplayArea::GetFromWindowId(m_appWindow.Id(), DisplayAreaFallback::Primary);
        if (display)
        {
            auto wa = display.WorkArea();
            int x = wa.X + (wa.Width - 1180) / 2;
            int y = wa.Y + (wa.Height - 760) / 2;
            m_appWindow.Move(PointInt32{ std::max(wa.X, x), std::max(wa.Y, y) });
        }
    }

    void MainWindow::InitializeLauncher()
    {
        m_store = m_storage.Load();
        bool startupOn = StartupService::IsEnabled();
        m_store.config.launchAtStartup = startupOn;
        if (startupOn) StartupService::RefreshPathIfEnabled();

        ApplyTheme(m_store.config.themeMode);
        ApplyBackdrop(m_store.config.backdropMode);
        ApplyHotkey(m_store.config.globalHotkey, false);
        ApplyTrayVisibility(m_store.config.showTrayIcon);
        InitializeDockWindow();
        InitializeEdgeDrawer();

        FirstRunBanner().IsOpen(!m_store.config.hasCompletedFirstRun);
        RebuildNavigationMenu();
        RefreshActiveView();
        StartAsyncIconExtraction();

        if (m_launchedFromBoot)
        {
            if (m_store.config.startMinimizedOnBoot)
            {
                if (!m_store.config.showTrayIcon && !m_store.config.showDock && !m_store.config.showEdgeDrawer)
                    m_trayService->SetVisible(true);
                if (m_appWindow) m_appWindow.Hide();
            }
            else
            {
                ShowMainWindow(false);
            }
        }
    }

    void MainWindow::StartAsyncIconExtraction()
    {
        auto disp = DispatcherQueue();
        auto alive = m_aliveFlag;
        auto* iconsPtr = &m_icons;

        std::vector<std::tuple<std::wstring, std::wstring, std::wstring>> batch;
        for (const auto& a : m_store.apps)
            if (a.cachedIconPngPath.empty()) batch.emplace_back(a.id, a.targetPath, a.customIconPath);
        if (batch.empty()) return;

        std::thread([this, disp, alive, iconsPtr, batch = std::move(batch)]()
        {
            std::vector<std::pair<std::wstring, std::wstring>> resolved;
            for (const auto& [id, tp, ci] : batch)
            {
                if (!alive->load()) return;
                auto png = iconsPtr->GetOrExtractIconPng(tp, ci);
                if (!png.empty()) resolved.emplace_back(id, std::move(png));
            }
            if (resolved.empty() || !alive->load()) return;

            disp.TryEnqueue([this, alive, resolved = std::move(resolved)]()
            {
                if (!alive->load()) return;
                bool any = false;
                for (const auto& [id, png] : resolved)
                {
                    if (auto* app = FindAppById(id))
                    {
                        if (app->cachedIconPngPath != png) { app->cachedIconPngPath = png; any = true; }
                    }
                }
                if (any)
                {
                    if (m_currentSection != kSectionSettings) RefreshActiveView();
                    if (m_edgeDrawer) m_edgeDrawer->RebuildAppsList();
                }
            });
        }).detach();
    }

    void MainWindow::SaveStore()
    {
        m_storage.Save(m_store);
    }

    void MainWindow::ApplyTheme(const std::wstring& mode)
    {
        ElementTheme theme = ElementTheme::Default;
        if (EqualsIgnoreCase(mode, L"Light")) theme = ElementTheme::Light;
        else if (EqualsIgnoreCase(mode, L"Dark")) theme = ElementTheme::Dark;

        RootGrid().RequestedTheme(theme);
        bool isDark = (theme == ElementTheme::Dark)
            || (theme == ElementTheme::Default && RootGrid().ActualTheme() != ElementTheme::Light);

        if (m_dockController) m_dockController->ApplyTheme(isDark);
        if (m_edgeDrawer) m_edgeDrawer->ApplyTheme(theme);
    }

    void MainWindow::ApplyBackdrop(const std::wstring& mode)
    {
        try
        {
            if (EqualsIgnoreCase(mode, L"Acrylic"))
            {
                SystemBackdrop(DesktopAcrylicBackdrop());
            }
            else if (EqualsIgnoreCase(mode, L"Mica"))
            {
                MicaBackdrop mica; mica.Kind(MicaKind::Base);
                SystemBackdrop(mica);
            }
            else
            {
                MicaBackdrop mica; mica.Kind(MicaKind::BaseAlt);
                SystemBackdrop(mica);
            }
        }
        catch (...) {}
    }

    void MainWindow::ApplyHotkey(const std::wstring& hotkeyText, bool notify)
    {
        if (!m_hotkeyService) return;
        auto [ok, msg] = m_hotkeyService->ApplyPreset(hotkeyText);
        if (notify) ShowToast(msg, ok ? InfoBarSeverity::Success : InfoBarSeverity::Warning);
    }

    void MainWindow::ApplyLaunchAtStartup(bool enable)
    {
        std::wstring err;
        if (StartupService::SetEnabled(enable, err))
        {
            m_store.config.launchAtStartup = enable;
            SaveStore();
            ShowToast(enable ? L"已开启 Windows 开机自动启动" : L"已关闭开机自动启动", InfoBarSeverity::Success);
        }
        else
        {
            m_store.config.launchAtStartup = StartupService::IsEnabled();
            if (m_currentSection == kSectionSettings) RefreshActiveView();
            ShowToast(err.empty() ? L"更新开机启动项失败" : err, InfoBarSeverity::Error);
        }
    }

    void MainWindow::ApplyTrayVisibility(bool visible)
    {
        if (m_trayService) m_trayService->SetVisible(visible);
    }

    void MainWindow::InitializeDockWindow()
    {
        if (m_dockController) return;
        m_dockController = std::make_unique<MacDockController>(m_store, m_icons, DispatcherQueue());
        bool isDark = (RootGrid().RequestedTheme() == ElementTheme::Dark)
            || (RootGrid().RequestedTheme() == ElementTheme::Default && RootGrid().ActualTheme() != ElementTheme::Light);
        m_dockController->ApplyTheme(isDark);
        m_dockController->OnToggleMainWindow = [this]() { ToggleMainWindowVisibility(false); };
        m_dockController->OnManageDock = [this]() { ShowMainWindow(false); ShowQuickListDialogAsync(QuickListTargetMode::Dock); };
        m_dockController->OnHideDock = [this]()
        {
            m_store.config.showDock = false;
            SyncDockState();
            SaveStore();
            if (m_currentSection == kSectionSettings) RefreshActiveView();
        };
        m_dockController->OnLaunchApp = [this](const std::wstring& id, bool admin) { LaunchItemById(id, admin); };
        m_dockController->OnMoveDockApp = [this](const std::wstring& id, int delta) { MoveDockAppOrder(id, delta); };
        m_dockController->OnRemoveDockApp = [this](const std::wstring& id) { RemoveDockApp(id); };
        m_dockController->OnFilesDropped = [this](const std::vector<std::wstring>& files)
        {
            int n = AddDroppedPaths(files, true, false);
            if (n > 0) ShowToast(L"已将 " + std::to_wstring(n) + L" 个程序加入底部 Dock", InfoBarSeverity::Success);
        };
        SyncDockState();
    }

    void MainWindow::SyncDockState()
    {
        if (!m_dockController) return;
        if (m_store.config.showDock) { m_dockController->ApplyConfig(); m_dockController->ShowDock(); }
        else m_dockController->HideDock();
    }

    void MainWindow::InitializeEdgeDrawer()
    {
        if (m_edgeDrawer) return;
        m_edgeDrawer = make_self<EdgeDrawerWindow>();
        m_edgeDrawer->BindStore(&m_store);
        m_edgeDrawer->ApplyTheme(RootGrid().RequestedTheme());
        m_edgeDrawer->OnManageApps = [this]() { ShowMainWindow(false); ShowQuickListDialogAsync(QuickListTargetMode::EdgeDrawer); };
        m_edgeDrawer->OnLaunchApp = [this](const std::wstring& id, bool admin) { LaunchItemById(id, admin); };
        m_edgeDrawer->OnRemoveFromDrawer = [this](const std::wstring& id) { RemoveEdgeDrawerApp(id); };
        m_edgeDrawer->OnFilesDropped = [this](const std::vector<std::wstring>& files)
        {
            int n = AddDroppedPaths(files, false, true);
            if (n > 0) ShowToast(L"已将 " + std::to_wstring(n) + L" 个程序加入贴边快捷小窗", InfoBarSeverity::Success);
        };
        SyncEdgeDrawerState();
    }

    void MainWindow::SyncEdgeDrawerState()
    {
        if (!m_edgeDrawer) return;
        if (m_store.config.showEdgeDrawer) m_edgeDrawer->ShowDrawer();
        else m_edgeDrawer->HideDrawer();
    }

    void MainWindow::RebuildNavigationMenu()
    {
        auto items = MainNav().MenuItems();
        items.Clear();

        NavigationViewItem freq; freq.Content(box_value(L"常用软件")); freq.Tag(box_value(kSectionFrequent));
        FontIcon fiFreq; fiFreq.Glyph(L"\uE734"); freq.Icon(fiFreq);
        items.Append(freq);

        NavigationViewItem all; all.Content(box_value(L"全部软件")); all.Tag(box_value(kSectionAll));
        FontIcon fiAll; fiAll.Glyph(L"\uE71D"); all.Icon(fiAll);
        items.Append(all);

        items.Append(NavigationViewItemSeparator());
        NavigationViewItemHeader hdr; hdr.Content(box_value(L"软件分类"));
        items.Append(hdr);

        for (const auto& cat : m_store.categories)
        {
            int cnt = 0;
            for (const auto& a : m_store.apps) if (EqualsIgnoreCase(a.categoryId, cat.id)) ++cnt;

            NavigationViewItem nav;
            nav.Content(box_value(cat.name));
            nav.Tag(box_value(std::wstring(kCategoryPrefix) + cat.id));
            FontIcon ic; ic.Glyph(cat.glyph); ic.Foreground(HexToBrush(cat.colorHex));
            nav.Icon(ic);
            if (cnt > 0)
            {
                InfoBadge badge; badge.Value(cnt);
                nav.InfoBadge(badge);
            }
            nav.ContextFlyout(BuildCategoryContextFlyout(cat.id, cat.CanDelete()));
            items.Append(nav);
        }
        SyncNavigationSelection();
    }

    void MainWindow::SyncNavigationSelection()
    {
        if (m_currentSection == kSectionSettings)
        {
            MainNav().SelectedItem(MainNav().SettingsItem());
            return;
        }
        for (auto const& obj : MainNav().MenuItems())
        {
            if (auto item = obj.try_as<NavigationViewItem>())
            {
                auto tag = unbox_value_or<hstring>(item.Tag(), L"");
                if (EqualsIgnoreCase(tag.c_str(), m_currentSection))
                {
                    MainNav().SelectedItem(item);
                    return;
                }
            }
        }
    }

    void MainWindow::SelectSection(const std::wstring& section)
    {
        m_currentSection = section;
        SyncNavigationSelection();
        RefreshActiveView();
    }

    void MainWindow::RefreshActiveView()
    {
        PageHostGrid().Children().Clear();

        if (!m_searchQuery.empty() && m_currentSection != kSectionSettings)
        {
            SectionTitleText().Text(L"搜索结果");
            SectionSubtitleText().Text(L"正在筛选关键词：「" + m_searchQuery + L"」");
            BuildCatalogView();
            return;
        }

        if (m_currentSection == kSectionSettings)
        {
            SectionTitleText().Text(L"设置");
            SectionSubtitleText().Text(L"个性化主题、开机启动、全局快捷键、Dock 与贴边小窗");
            BuildSettingsView();
        }
        else if (m_currentSection == kSectionFrequent)
        {
            SectionTitleText().Text(L"常用软件");
            SectionSubtitleText().Text(L"固定收藏、高频排行与最近启动一览");
            BuildFrequentView();
        }
        else if (m_currentSection == kSectionAll)
        {
            SectionTitleText().Text(L"全部软件");
            SectionSubtitleText().Text(L"共收录 " + std::to_wstring(m_store.apps.size()) + L" 款软件");
            BuildCatalogView();
        }
        else if (m_currentSection.starts_with(kCategoryPrefix))
        {
            auto catId = m_currentSection.substr(wcslen(kCategoryPrefix));
            auto [catName, _] = GetCategoryMeta(catId);
            auto list = GetFilteredCatalogApps();
            SectionTitleText().Text(catName);
            SectionSubtitleText().Text(L"该分类下共有 " + std::to_wstring(list.size()) + L" 款软件");
            BuildCatalogView();
        }
        else
        {
            m_currentSection = kSectionFrequent;
            BuildFrequentView();
        }
    }

    void MainWindow::BuildFrequentView()
    {
        ScrollViewer sv; sv.VerticalScrollBarVisibility(ScrollBarVisibility::Auto); sv.Padding({ 0, 0, 8, 24 });
        StackPanel root; root.Spacing(22);

        // Stats Strip
        int pinnedCnt = 0, totalLaunches = 0;
        std::vector<const LauncherAppItem*> pinned, frequent, recent;
        for (const auto& a : m_store.apps)
        {
            totalLaunches += a.launchCount;
            if (a.isPinned) { ++pinnedCnt; pinned.push_back(&a); }
            if (a.launchCount > 0) frequent.push_back(&a);
            if (a.lastLaunchedUnix > 0) recent.push_back(&a);
        }
        std::sort(frequent.begin(), frequent.end(), [](auto* a, auto* b) { return a->launchCount > b->launchCount; });
        if (frequent.size() > 12) frequent.resize(12);
        std::sort(recent.begin(), recent.end(), [](auto* a, auto* b) { return a->lastLaunchedUnix > b->lastLaunchedUnix; });
        if (recent.size() > 8) recent.resize(8);

        Grid stats; stats.ColumnSpacing(12);
        for (int i = 0; i < 3; ++i) { ColumnDefinition c; c.Width(GridLengthHelper::FromValueAndType(1, GridUnitType::Star)); stats.ColumnDefinitions().Append(c); }
        auto mkStat = [](int col, const wchar_t* glyph, const wchar_t* color, int val, const wchar_t* label)
        {
            Border b; Grid::SetColumn(b, col); b.CornerRadius({ 10, 10, 10, 10 }); b.BorderThickness({ 1, 1, 1, 1 }); b.Padding({ 16, 12, 16, 12 });
            if (auto bg = TryThemeBrush(L"CardBackgroundFillColorDefaultBrush")) b.Background(bg);
            if (auto st = TryThemeBrush(L"CardStrokeColorDefaultBrush")) b.BorderBrush(st);
            StackPanel sp; sp.Orientation(Orientation::Horizontal); sp.Spacing(12);
            Border ib; ib.Width(38); ib.Height(38); ib.CornerRadius({ 10, 10, 10, 10 }); ib.Background(HexToBrush(color, 34));
            FontIcon fi; fi.Glyph(glyph); fi.FontSize(17); fi.Foreground(HexToBrush(color)); fi.HorizontalAlignment(HorizontalAlignment::Center); fi.VerticalAlignment(VerticalAlignment::Center);
            ib.Child(fi);
            StackPanel t; t.VerticalAlignment(VerticalAlignment::Center);
            TextBlock v; v.Text(std::to_wstring(val)); if (auto s = TryThemeStyle(L"SubtitleTextBlockStyle")) v.Style(s);
            TextBlock l; l.Text(label); if (auto s = TryThemeStyle(L"CaptionTextBlockStyle")) l.Style(s);
            if (auto sec = TryThemeBrush(L"TextFillColorSecondaryBrush")) l.Foreground(sec);
            t.Children().Append(v); t.Children().Append(l);
            sp.Children().Append(ib); sp.Children().Append(t); b.Child(sp);
            return b;
        };
        stats.Children().Append(mkStat(0, L"\uE735", L"#F59E0B", pinnedCnt, L"已固定常用软件"));
        stats.Children().Append(mkStat(1, L"\uE71D", L"#2563EB", static_cast<int>(m_store.apps.size()), L"已收录全部软件"));
        stats.Children().Append(mkStat(2, L"\uE945", L"#059669", totalLaunches, L"累计启动次数"));
        root.Children().Append(stats);

        auto cb = MakeCardCallbacks();
        auto addSection = [&](const wchar_t* glyph, const wchar_t* color, const wchar_t* title, const wchar_t* emptyMsg, const std::vector<const LauncherAppItem*>& items)
        {
            StackPanel sec; sec.Spacing(10);
            StackPanel hdr; hdr.Orientation(Orientation::Horizontal); hdr.Spacing(8);
            FontIcon fi; fi.Glyph(glyph); fi.FontSize(15); fi.Foreground(HexToBrush(color));
            TextBlock ht; ht.Text(title); if (auto s = TryThemeStyle(L"SubtitleTextBlockStyle")) ht.Style(s);
            hdr.Children().Append(fi); hdr.Children().Append(ht); sec.Children().Append(hdr);

            if (items.empty())
            {
                Border eb; eb.CornerRadius({ 10, 10, 10, 10 }); eb.BorderThickness({ 1, 1, 1, 1 }); eb.Padding({ 20, 18, 20, 18 });
                if (auto bg = TryThemeBrush(L"CardBackgroundFillColorDefaultBrush")) eb.Background(bg);
                if (auto st = TryThemeBrush(L"CardStrokeColorDefaultBrush")) eb.BorderBrush(st);
                TextBlock et; et.Text(emptyMsg); et.TextWrapping(TextWrapping::Wrap);
                if (auto secB = TryThemeBrush(L"TextFillColorSecondaryBrush")) et.Foreground(secB);
                eb.Child(et); sec.Children().Append(eb);
            }
            else
            {
                auto gv = MakeWrapGrid(true);
                for (const auto* app : items)
                {
                    auto [cn, cc] = GetCategoryMeta(app->categoryId);
                    auto card = CreateAppCard(*app, cn, cc, cb);
                    card.Margin({ 0, 0, 10, 10 });
                    gv.Items().Append(card);
                }
                sec.Children().Append(gv);
            }
            root.Children().Append(sec);
        };

        addSection(L"\uE735", L"#F59E0B", L"已固定常用", L"还没有固定的常用软件。点击任意软件卡片右上角的星标，即可快速固定到这里。", pinned);
        addSection(L"\uE945", L"#059669", L"最常使用", L"启动软件后，这里会自动记录使用频率并展示你最常使用的应用。", frequent);

        if (!recent.empty())
        {
            StackPanel sec; sec.Spacing(10);
            StackPanel hdr; hdr.Orientation(Orientation::Horizontal); hdr.Spacing(8);
            FontIcon fi; fi.Glyph(L"\uE823"); fi.FontSize(15); fi.Foreground(HexToBrush(L"#2563EB"));
            TextBlock ht; ht.Text(L"最近启动"); if (auto s = TryThemeStyle(L"SubtitleTextBlockStyle")) ht.Style(s);
            hdr.Children().Append(fi); hdr.Children().Append(ht); sec.Children().Append(hdr);

            auto gv = MakeWrapGrid(true);
            for (const auto* app : recent)
            {
                auto [_, cc] = GetCategoryMeta(app->categoryId);
                auto pill = CreateRecentPill(*app, cc, cb);
                pill.Margin({ 0, 0, 10, 10 });
                gv.Items().Append(pill);
            }
            sec.Children().Append(gv);
            root.Children().Append(sec);
        }

        sv.Content(root);
        PageHostGrid().Children().Append(sv);
    }

    void MainWindow::BuildCatalogView()
    {
        Grid root; root.RowSpacing(14);
        RowDefinition r0; r0.Height(GridLengthHelper::Auto());
        RowDefinition r1; r1.Height(GridLengthHelper::FromValueAndType(1, GridUnitType::Star));
        root.RowDefinitions().Append(r0); root.RowDefinitions().Append(r1);

        // Toolbar
        Grid bar;
        if (m_searchQuery.empty() && m_currentSection.starts_with(kCategoryPrefix))
        {
            auto catId = m_currentSection.substr(wcslen(kCategoryPrefix));
            Button editCat; editCat.Content(box_value(L"编辑当前分类"));
            editCat.Click([this, catId](auto const&, auto const&) { ShowCategoryDialogAsync(catId); });
            bar.Children().Append(editCat);
        }

        StackPanel rightBar; rightBar.HorizontalAlignment(HorizontalAlignment::Right); rightBar.Orientation(Orientation::Horizontal); rightBar.Spacing(10);
        ComboBox sortCombo; sortCombo.Width(136);
        std::array<std::pair<const wchar_t*, const wchar_t*>, 4> sorts = { {
            { L"按名称排序", L"Name" }, { L"按启动次数", L"LaunchCount" },
            { L"按最近使用", L"LastLaunched" }, { L"按添加时间", L"AddedAt" }
        } };
        int sortSel = 0;
        for (int i = 0; i < 4; ++i)
        {
            ComboBoxItem ci; ci.Content(box_value(sorts[i].first)); ci.Tag(box_value(sorts[i].second));
            sortCombo.Items().Append(ci);
            if (EqualsIgnoreCase(m_store.config.sortBy, sorts[i].second)) sortSel = i;
        }
        sortCombo.SelectedIndex(sortSel);
        sortCombo.SelectionChanged([this, sortCombo](auto const&, auto const&)
        {
            if (auto ci = sortCombo.SelectedItem().try_as<ComboBoxItem>())
            {
                m_store.config.sortBy = unbox_value_or<hstring>(ci.Tag(), L"Name").c_str();
                SaveStore();
                RefreshActiveView();
            }
        });
        rightBar.Children().Append(sortCombo);

        Border modeWrap; modeWrap.CornerRadius({ 6, 6, 6, 6 }); modeWrap.Padding({ 2, 2, 2, 2 }); modeWrap.BorderThickness({ 1, 1, 1, 1 });
        if (auto bg = TryThemeBrush(L"CardBackgroundFillColorDefaultBrush")) modeWrap.Background(bg);
        if (auto st = TryThemeBrush(L"CardStrokeColorDefaultBrush")) modeWrap.BorderBrush(st);
        StackPanel modeRow; modeRow.Orientation(Orientation::Horizontal); modeRow.Spacing(2);
        auto mkMode = [&](const wchar_t* glyph, const wchar_t* tip, const wchar_t* mode)
        {
            Button b; b.Width(32); b.Height(30); b.Padding({ 0,0,0,0 }); b.BorderThickness({ 0,0,0,0 });
            ToolTipService::SetToolTip(b, box_value(tip));
            if (EqualsIgnoreCase(m_store.config.viewMode, mode))
            {
                if (auto st = TryThemeStyle(L"AccentButtonStyle")) b.Style(st);
            }
            else b.Background(SolidColorBrush(Microsoft::UI::Colors::Transparent()));
            FontIcon fi; fi.Glyph(glyph); fi.FontSize(14); b.Content(fi);
            std::wstring m = mode;
            b.Click([this, m](auto const&, auto const&) { m_store.config.viewMode = m; SaveStore(); RefreshActiveView(); });
            return b;
        };
        modeRow.Children().Append(mkMode(L"\uE80A", L"大图标网格", L"Grid"));
        modeRow.Children().Append(mkMode(L"\uE71D", L"紧凑瓷贴", L"Compact"));
        modeRow.Children().Append(mkMode(L"\uE8FD", L"详细列表", L"List"));
        modeWrap.Child(modeRow);
        rightBar.Children().Append(modeWrap);
        bar.Children().Append(rightBar);
        root.Children().Append(bar);

        // Content
        auto apps = GetFilteredCatalogApps();
        if (apps.empty())
        {
            Border empty; Grid::SetRow(empty, 1); empty.VerticalAlignment(VerticalAlignment::Top); empty.Margin({ 0, 24, 0, 0 });
            empty.Padding({ 32, 36, 32, 36 }); empty.CornerRadius({ 12, 12, 12, 12 }); empty.BorderThickness({ 1, 1, 1, 1 });
            if (auto bg = TryThemeBrush(L"CardBackgroundFillColorDefaultBrush")) empty.Background(bg);
            if (auto st = TryThemeBrush(L"CardStrokeColorDefaultBrush")) empty.BorderBrush(st);

            StackPanel sp; sp.HorizontalAlignment(HorizontalAlignment::Center); sp.Spacing(12);
            FontIcon fi; fi.Glyph(L"\uE71D"); fi.FontSize(36); fi.HorizontalAlignment(HorizontalAlignment::Center);
            TextBlock t1; t1.Text(m_searchQuery.empty() ? L"当前分类暂无软件" : L"没有找到匹配的软件");
            if (auto st = TryThemeStyle(L"SubtitleTextBlockStyle")) t1.Style(st); t1.HorizontalAlignment(HorizontalAlignment::Center);
            TextBlock t2; t2.Text(L"点击上方「添加软件」或「扫描本机」，也可直接把 .exe / .lnk 拖入窗口。");
            if (auto sec = TryThemeBrush(L"TextFillColorSecondaryBrush")) t2.Foreground(sec); t2.HorizontalAlignment(HorizontalAlignment::Center);
            sp.Children().Append(fi); sp.Children().Append(t1); sp.Children().Append(t2);
            empty.Child(sp); root.Children().Append(empty);
        }
        else
        {
            auto cb = MakeCardCallbacks();
            if (EqualsIgnoreCase(m_store.config.viewMode, L"List"))
            {
                ScrollViewer sv; Grid::SetRow(sv, 1); sv.VerticalScrollBarVisibility(ScrollBarVisibility::Auto); sv.Padding({ 0, 0, 8, 20 });
                StackPanel sp; sp.Spacing(6);
                for (const auto* a : apps) { auto [cn, cc] = GetCategoryMeta(a->categoryId); sp.Children().Append(CreateListRow(*a, cn, cc, cb)); }
                sv.Content(sp); root.Children().Append(sv);
            }
            else if (EqualsIgnoreCase(m_store.config.viewMode, L"Compact"))
            {
                auto gv = MakeWrapGrid(false); Grid::SetRow(gv, 1); gv.Padding({ 0, 0, 4, 20 });
                for (const auto* a : apps)
                {
                    auto [_, cc] = GetCategoryMeta(a->categoryId);
                    auto tile = CreateCompactTile(*a, cc, cb); tile.Margin({ 0, 0, 10, 10 });
                    gv.Items().Append(tile);
                }
                root.Children().Append(gv);
            }
            else
            {
                auto gv = MakeWrapGrid(false); Grid::SetRow(gv, 1); gv.Padding({ 0, 0, 4, 20 });
                for (const auto* a : apps)
                {
                    auto [cn, cc] = GetCategoryMeta(a->categoryId);
                    auto card = CreateAppCard(*a, cn, cc, cb); card.Margin({ 0, 0, 10, 10 });
                    gv.Items().Append(card);
                }
                root.Children().Append(gv);
            }
        }

        PageHostGrid().Children().Append(root);
    }

    void MainWindow::BuildSettingsView()
    {
        SettingsCallbacks cb{};
        cb.onThemeChanged = [this](const std::wstring& t) { ApplyTheme(t); };
        cb.onBackdropChanged = [this](const std::wstring& b) { ApplyBackdrop(b); };
        cb.onLaunchAtStartupChanged = [this](bool en) { ApplyLaunchAtStartup(en); };
        cb.onConfigSaved = [this]() { SaveStore(); };
        cb.onHotkeyChanged = [this](const std::wstring& hk) { ApplyHotkey(hk, true); };
        cb.onHotkeyRecordingChanged = [this](bool rec)
        {
            m_isRecordingHotkey = rec;
            if (rec) { if (m_hotkeyService) m_hotkeyService->Unregister(); }
            else ApplyHotkey(m_store.config.globalHotkey, false);
        };
        cb.onTrayVisibilityChanged = [this](bool vis) { ApplyTrayVisibility(vis); };
        cb.onDockSettingsChanged = [this]() { SyncDockState(); };
        cb.onManageDock = [this]() { ShowQuickListDialogAsync(QuickListTargetMode::Dock); };
        cb.onEdgeDrawerSettingsChanged = [this]() { SyncEdgeDrawerState(); };
        cb.onManageEdgeDrawer = [this]() { ShowQuickListDialogAsync(QuickListTargetMode::EdgeDrawer); };
        cb.onAddCategory = [this]() { ShowCategoryDialogAsync({}); };
        cb.onEditCategory = [this](const std::wstring& id) { ShowCategoryDialogAsync(id); };
        cb.onDeleteCategory = [this](const std::wstring& id) { ConfirmDeleteCategoryAsync(id); };
        cb.onMoveCategory = [this](const std::wstring& id, int delta) { MoveCategoryOrder(id, delta); };
        cb.onExportBackup = [this]() { ExportBackup(); };
        cb.onImportBackup = [this]() { ImportBackup(); };
        cb.onOpenDataFolder = [this]() { OpenFolderInExplorer(m_storage.DataDirectory()); };
        cb.onResetStats = [this]() { ConfirmResetStatsAsync(); };

        PageHostGrid().Children().Append(SettingsPanelBuilder::Build(m_store, cb));
    }

    AppCardCallbacks MainWindow::MakeCardCallbacks()
    {
        return {
            m_store.config.singleClickLaunch,
            [this](const std::wstring& id) { LaunchItemById(id, false); },
            [this](const std::wstring& id) { TogglePinById(id); },
            [this](const std::wstring& id, FrameworkElement const& anchor) { ShowAppContextMenu(id, anchor); }
        };
    }

    LauncherAppItem* MainWindow::FindAppById(const std::wstring& id)
    {
        for (auto& a : m_store.apps) if (EqualsIgnoreCase(a.id, id)) return &a;
        return nullptr;
    }

    AppCategory* MainWindow::FindCategoryById(const std::wstring& id)
    {
        for (auto& c : m_store.categories) if (EqualsIgnoreCase(c.id, id)) return &c;
        return nullptr;
    }

    std::pair<std::wstring, std::wstring> MainWindow::GetCategoryMeta(const std::wstring& catId) const
    {
        for (const auto& c : m_store.categories)
            if (EqualsIgnoreCase(c.id, catId)) return { c.name, c.colorHex };
        return { L"未分类", L"#64748B" };
    }

    std::vector<const LauncherAppItem*> MainWindow::GetFilteredCatalogApps() const
    {
        std::vector<const LauncherAppItem*> out;
        std::wstring activeCat;
        if (m_searchQuery.empty() && m_currentSection.starts_with(kCategoryPrefix))
            activeCat = m_currentSection.substr(wcslen(kCategoryPrefix));

        for (const auto& a : m_store.apps)
        {
            if (!m_searchQuery.empty())
            {
                auto [cn, _] = GetCategoryMeta(a.categoryId);
                if (!ContainsIgnoreCase(a.name, m_searchQuery) && !ContainsIgnoreCase(a.tags, m_searchQuery)
                    && !ContainsIgnoreCase(a.description, m_searchQuery) && !ContainsIgnoreCase(cn, m_searchQuery)
                    && !ContainsIgnoreCase(a.targetPath, m_searchQuery))
                    continue;
            }
            else if (!activeCat.empty() && !EqualsIgnoreCase(a.categoryId, activeCat))
            {
                continue;
            }
            out.push_back(&a);
        }

        const auto& s = m_store.config.sortBy;
        std::sort(out.begin(), out.end(), [&](const LauncherAppItem* a, const LauncherAppItem* b)
        {
            if (EqualsIgnoreCase(s, L"LaunchCount") && a->launchCount != b->launchCount) return a->launchCount > b->launchCount;
            if (EqualsIgnoreCase(s, L"LastLaunched") && a->lastLaunchedUnix != b->lastLaunchedUnix) return a->lastLaunchedUnix > b->lastLaunchedUnix;
            if (EqualsIgnoreCase(s, L"AddedAt") && a->addedAtUnix != b->addedAtUnix) return a->addedAtUnix > b->addedAtUnix;
            return _wcsicmp(a->name.c_str(), b->name.c_str()) < 0;
        });
        return out;
    }

    void MainWindow::LaunchItemById(const std::wstring& appId, bool forceAdmin)
    {
        auto* app = FindAppById(appId);
        if (!app) return;
        auto res = LaunchApp(app->targetPath, app->arguments, app->workingDirectory, forceAdmin || app->runAsAdmin);
        if (!res.success) { ShowToast(res.message, InfoBarSeverity::Error); return; }

        app->launchCount++;
        app->lastLaunchedUnix = NowUnixSeconds();
        SaveStore();
        if (m_currentSection != kSectionSettings) RefreshActiveView();
        if (m_dockController) m_dockController->RebuildSlots();

        if (m_store.config.minimizeOnLaunch)
        {
            if (m_store.config.minimizeToTray) HideMainWindowToTray();
            else if (m_hwnd) ShowWindow(m_hwnd, SW_MINIMIZE);
        }
    }

    void MainWindow::TogglePinById(const std::wstring& appId)
    {
        auto* app = FindAppById(appId);
        if (!app) return;
        app->isPinned = !app->isPinned;
        SaveStore();
        RefreshActiveView();
    }

    void MainWindow::ToggleQuickListMembership(std::vector<std::wstring>& list, const std::wstring& appId, const std::wstring& label)
    {
        auto it = std::find_if(list.begin(), list.end(), [&](const std::wstring& id) { return EqualsIgnoreCase(id, appId); });
        if (it != list.end())
        {
            list.erase(it);
            ShowToast(L"已从" + label + L"移除", InfoBarSeverity::Informational);
        }
        else
        {
            list.push_back(appId);
            ShowToast(L"已添加到" + label, InfoBarSeverity::Success);
        }
        SaveStore();
        if (m_dockController) m_dockController->RebuildSlots();
        if (m_edgeDrawer) m_edgeDrawer->RebuildAppsList();
    }

    void MainWindow::ShowAppContextMenu(const std::wstring& appId, FrameworkElement const& anchor)
    {
        auto* app = FindAppById(appId);
        if (!app) return;

        MenuFlyout fly;
        auto addItem = [&](const std::wstring& text, const wchar_t* glyph, std::function<void()> fn)
        {
            MenuFlyoutItem it; it.Text(text); FontIcon fi; fi.Glyph(glyph); it.Icon(fi);
            it.Click([fn](auto const&, auto const&) { fn(); });
            fly.Items().Append(it);
        };

        addItem(L"启动 " + app->name, L"\uE768", [this, appId]() { LaunchItemById(appId, false); });
        addItem(L"以管理员身份运行", L"\uEA18", [this, appId]() { LaunchItemById(appId, true); });
        fly.Items().Append(MenuFlyoutSeparator());
        addItem(app->isPinned ? L"取消固定常用" : L"固定到常用软件", L"\uE735", [this, appId]() { TogglePinById(appId); });

        bool inDock = std::any_of(m_store.dockAppIds.begin(), m_store.dockAppIds.end(), [&](const auto& id) { return EqualsIgnoreCase(id, appId); });
        addItem(inDock ? L"从底部 Dock 移除" : L"固定到底部 Dock", L"\uE90C", [this, appId]() { ToggleQuickListMembership(m_store.dockAppIds, appId, L"底部 Dock"); });

        bool inEdge = std::any_of(m_store.edgeDrawerAppIds.begin(), m_store.edgeDrawerAppIds.end(), [&](const auto& id) { return EqualsIgnoreCase(id, appId); });
        addItem(inEdge ? L"从贴边小窗移除" : L"加入贴边快捷小窗", L"\uE8A7", [this, appId]() { ToggleQuickListMembership(m_store.edgeDrawerAppIds, appId, L"贴边小窗"); });

        fly.Items().Append(MenuFlyoutSeparator());
        std::wstring tp = app->targetPath;
        addItem(L"打开文件所在位置", L"\uE8DA", [this, tp]() { auto r = OpenFileLocation(tp); if (!r.success) ShowToast(r.message, InfoBarSeverity::Warning); });
        addItem(L"复制启动路径", L"\uE8C8", [this, tp]() { CopyTextToClipboard(tp); ShowToast(L"已复制启动路径到剪贴板", InfoBarSeverity::Informational); });
        fly.Items().Append(MenuFlyoutSeparator());
        addItem(L"编辑软件信息", L"\uE70F", [this, appId]() { ShowAddOrEditAppDialogAsync(appId); });
        addItem(L"从启动器移除", L"\uE74D", [this, appId]() { ConfirmDeleteAppAsync(appId); });

        fly.ShowAt(anchor);
    }

    MenuFlyout MainWindow::BuildCategoryContextFlyout(const std::wstring& catId, bool canDelete)
    {
        MenuFlyout fly;
        MenuFlyoutItem edit; edit.Text(L"编辑分类"); FontIcon fi1; fi1.Glyph(L"\uE70F"); edit.Icon(fi1);
        edit.Click([this, catId](auto const&, auto const&) { ShowCategoryDialogAsync(catId); });
        fly.Items().Append(edit);
        if (canDelete)
        {
            MenuFlyoutItem up; up.Text(L"上移分类"); FontIcon fi2; fi2.Glyph(L"\uE74A"); up.Icon(fi2);
            up.Click([this, catId](auto const&, auto const&) { MoveCategoryOrder(catId, -1); });
            MenuFlyoutItem dn; dn.Text(L"下移分类"); FontIcon fi3; fi3.Glyph(L"\uE74B"); dn.Icon(fi3);
            dn.Click([this, catId](auto const&, auto const&) { MoveCategoryOrder(catId, +1); });
            MenuFlyoutItem del; del.Text(L"删除分类"); FontIcon fi4; fi4.Glyph(L"\uE74D"); del.Icon(fi4);
            del.Click([this, catId](auto const&, auto const&) { ConfirmDeleteCategoryAsync(catId); });
            fly.Items().Append(up); fly.Items().Append(dn); fly.Items().Append(MenuFlyoutSeparator()); fly.Items().Append(del);
        }
        return fly;
    }

    fire_and_forget MainWindow::ShowAddOrEditAppDialogAsync(std::wstring editAppId)
    {
        if (m_isDialogOpen) co_return;
        m_isDialogOpen = true;
        bool isEdit = !editAppId.empty();
        LauncherAppItem draft{};
        if (isEdit) { if (auto* existing = FindAppById(editAppId)) draft = *existing; else { m_isDialogOpen = false; co_return; } }
        std::wstring defCat = m_currentSection.starts_with(kCategoryPrefix) ? m_currentSection.substr(wcslen(kCategoryPrefix)) : std::wstring(UncategorizedCategoryId);

        bool ok = false;
        try { ok = co_await ::VexaLauncher::UI::ShowAppEditDialogAsync(m_hwnd, RootGrid().XamlRoot(), RootGrid().RequestedTheme(), m_store.categories, defCat, draft, isEdit); } catch (...) {}
        m_isDialogOpen = false;
        if (!ok) co_return;

        if (isEdit) { if (auto* existing = FindAppById(editAppId)) { draft.cachedIconPngPath.clear(); *existing = draft; } }
        else m_store.apps.push_back(draft);

        SaveStore();
        RebuildNavigationMenu();
        RefreshActiveView();
        StartAsyncIconExtraction();
        if (m_dockController) m_dockController->RebuildSlots();
        if (m_edgeDrawer) m_edgeDrawer->RebuildAppsList();
        ShowToast(isEdit ? (L"已保存对「" + draft.name + L"」的修改") : (L"已添加软件「" + draft.name + L"」"), InfoBarSeverity::Success);
    }

    fire_and_forget MainWindow::ShowScanAppsDialogAsync()
    {
        if (m_isDialogOpen) co_return;
        m_isDialogOpen = true;
        std::vector<ScannedAppCandidate> picked;
        bool ok = false;
        try { ok = co_await ::VexaLauncher::UI::ShowScanAppsDialogAsync(RootGrid().XamlRoot(), RootGrid().RequestedTheme(), m_store.apps, m_store.categories, m_icons, picked); } catch (...) {}
        m_isDialogOpen = false;
        if (!ok || picked.empty()) co_return;

        std::unordered_set<std::wstring> existingKeys;
        for (const auto& a : m_store.apps) existingKeys.insert(AppScannerService::NormalizeTargetKey(a.targetPath, a.arguments));
        int added = 0;
        for (const auto& c : picked)
        {
            auto key = AppScannerService::NormalizeTargetKey(c.targetPath, c.arguments);
            if (!existingKeys.insert(key).second) continue;
            LauncherAppItem item{};
            item.id = NewGuidHex();
            item.name = c.name;
            item.targetPath = c.targetPath;
            item.arguments = c.arguments;
            item.workingDirectory = c.workingDirectory;
            item.categoryId = c.suggestedCategoryId;
            item.addedAtUnix = NowUnixSeconds();
            m_store.apps.push_back(std::move(item));
            ++added;
        }
        m_store.config.hasCompletedFirstRun = true;
        FirstRunBanner().IsOpen(false);
        SaveStore();
        RebuildNavigationMenu();
        RefreshActiveView();
        StartAsyncIconExtraction();
        ShowToast(added > 0 ? (L"成功导入 " + std::to_wstring(added) + L" 款软件并自动完成分类") : L"所选软件已存在于启动器中", InfoBarSeverity::Success);
    }

    fire_and_forget MainWindow::ShowCategoryDialogAsync(std::wstring editCatId)
    {
        if (m_isDialogOpen) co_return;
        m_isDialogOpen = true;
        bool isEdit = !editCatId.empty();
        AppCategory draft{};
        if (isEdit) { if (auto* existing = FindCategoryById(editCatId)) draft = *existing; else { m_isDialogOpen = false; co_return; } }

        bool ok = false;
        try { ok = co_await ::VexaLauncher::UI::ShowCategoryEditDialogAsync(RootGrid().XamlRoot(), RootGrid().RequestedTheme(), draft, isEdit); } catch (...) {}
        m_isDialogOpen = false;
        if (!ok) co_return;

        if (isEdit) { if (auto* existing = FindCategoryById(editCatId)) *existing = draft; }
        else
        {
            auto pos = std::find_if(m_store.categories.begin(), m_store.categories.end(), [](const AppCategory& c) { return c.isSystemDefault; });
            m_store.categories.insert(pos, draft);
        }
        SaveStore();
        RebuildNavigationMenu();
        RefreshActiveView();
        ShowToast(isEdit ? (L"已更新分类「" + draft.name + L"」") : (L"已创建分类「" + draft.name + L"」"), InfoBarSeverity::Success);
    }

    fire_and_forget MainWindow::ConfirmDeleteAppAsync(std::wstring appId)
    {
        if (m_isDialogOpen) co_return;
        auto* app = FindAppById(appId);
        if (!app) co_return;
        std::wstring name = app->name;
        m_isDialogOpen = true;
        bool yes = false;
        try { yes = co_await ShowConfirmDialogAsync(RootGrid().XamlRoot(), RootGrid().RequestedTheme(), L"移除软件", L"确定要从启动器中移除「" + name + L"」吗？（不会卸载本机软件本身）", L"移除"); } catch (...) {}
        m_isDialogOpen = false;
        if (!yes) co_return;

        std::erase_if(m_store.apps, [&](const LauncherAppItem& a) { return EqualsIgnoreCase(a.id, appId); });
        std::erase_if(m_store.dockAppIds, [&](const std::wstring& id) { return EqualsIgnoreCase(id, appId); });
        std::erase_if(m_store.edgeDrawerAppIds, [&](const std::wstring& id) { return EqualsIgnoreCase(id, appId); });
        SaveStore();
        RebuildNavigationMenu();
        RefreshActiveView();
        if (m_dockController) m_dockController->RebuildSlots();
        if (m_edgeDrawer) m_edgeDrawer->RebuildAppsList();
        ShowToast(L"已移除软件「" + name + L"」", InfoBarSeverity::Informational);
    }

    fire_and_forget MainWindow::ConfirmDeleteCategoryAsync(std::wstring catId)
    {
        if (m_isDialogOpen) co_return;
        auto* cat = FindCategoryById(catId);
        if (!cat || !cat->CanDelete()) co_return;
        std::wstring name = cat->name;
        m_isDialogOpen = true;
        bool yes = false;
        try { yes = co_await ShowConfirmDialogAsync(RootGrid().XamlRoot(), RootGrid().RequestedTheme(), L"删除分类", L"删除分类「" + name + L"」后，其下的软件将自动转移到「未分类」。确定继续？", L"删除"); } catch (...) {}
        m_isDialogOpen = false;
        if (!yes) co_return;

        for (auto& a : m_store.apps) if (EqualsIgnoreCase(a.categoryId, catId)) a.categoryId = UncategorizedCategoryId;
        std::erase_if(m_store.categories, [&](const AppCategory& c) { return EqualsIgnoreCase(c.id, catId); });
        if (EqualsIgnoreCase(m_currentSection, std::wstring(kCategoryPrefix) + catId)) m_currentSection = kSectionAll;
        SaveStore();
        RebuildNavigationMenu();
        RefreshActiveView();
        ShowToast(L"已删除分类「" + name + L"」", InfoBarSeverity::Informational);
    }

    fire_and_forget MainWindow::ConfirmResetStatsAsync()
    {
        if (m_isDialogOpen) co_return;
        m_isDialogOpen = true;
        bool yes = false;
        try { yes = co_await ShowConfirmDialogAsync(RootGrid().XamlRoot(), RootGrid().RequestedTheme(), L"重置启动统计", L"将清空所有软件的启动次数与最近使用记录（保留软件列表与固定常用）。确定重置？", L"确认重置"); } catch (...) {}
        m_isDialogOpen = false;
        if (!yes) co_return;

        for (auto& a : m_store.apps) { a.launchCount = 0; a.lastLaunchedUnix = 0; }
        SaveStore();
        RefreshActiveView();
        if (m_dockController) m_dockController->RebuildSlots();
        ShowToast(L"已重置所有启动次数统计", InfoBarSeverity::Success);
    }

    fire_and_forget MainWindow::ShowQuickListDialogAsync(QuickListTargetMode mode)
    {
        if (m_isDialogOpen) co_return;
        m_isDialogOpen = true;
        try
        {
            co_await ShowQuickListManageDialogAsync(m_hwnd, RootGrid().XamlRoot(), RootGrid().RequestedTheme(), mode, m_store, m_icons, [this]()
            {
                SaveStore();
                RebuildNavigationMenu();
                if (m_dockController) m_dockController->RebuildSlots();
                if (m_edgeDrawer) m_edgeDrawer->RebuildAppsList();
            });
        }
        catch (...) {}
        m_isDialogOpen = false;
        if (m_currentSection != kSectionSettings) RefreshActiveView();
    }

    void MainWindow::MoveCategoryOrder(const std::wstring& catId, int delta)
    {
        auto it = std::find_if(m_store.categories.begin(), m_store.categories.end(), [&](const AppCategory& c) { return EqualsIgnoreCase(c.id, catId); });
        if (it == m_store.categories.end() || !it->CanDelete()) return;
        ptrdiff_t idx = std::distance(m_store.categories.begin(), it);
        ptrdiff_t target = idx + delta;
        if (target < 0 || target >= static_cast<ptrdiff_t>(m_store.categories.size()) || !m_store.categories[target].CanDelete()) return;
        std::swap(m_store.categories[idx], m_store.categories[target]);
        SaveStore();
        RebuildNavigationMenu();
        if (m_currentSection == kSectionSettings) RefreshActiveView();
    }

    void MainWindow::MoveDockAppOrder(const std::wstring& appId, int delta)
    {
        auto it = std::find_if(m_store.dockAppIds.begin(), m_store.dockAppIds.end(), [&](const auto& id) { return EqualsIgnoreCase(id, appId); });
        if (it == m_store.dockAppIds.end()) return;
        ptrdiff_t idx = std::distance(m_store.dockAppIds.begin(), it);
        ptrdiff_t target = idx + delta;
        if (target < 0 || target >= static_cast<ptrdiff_t>(m_store.dockAppIds.size())) return;
        std::swap(m_store.dockAppIds[idx], m_store.dockAppIds[target]);
        SaveStore();
        if (m_dockController) m_dockController->RebuildSlots();
    }

    void MainWindow::RemoveDockApp(const std::wstring& appId)
    {
        std::erase_if(m_store.dockAppIds, [&](const auto& id) { return EqualsIgnoreCase(id, appId); });
        SaveStore();
        if (m_dockController) m_dockController->RebuildSlots();
    }

    void MainWindow::RemoveEdgeDrawerApp(const std::wstring& appId)
    {
        std::erase_if(m_store.edgeDrawerAppIds, [&](const auto& id) { return EqualsIgnoreCase(id, appId); });
        SaveStore();
        if (m_edgeDrawer) m_edgeDrawer->RebuildAppsList();
    }

    int MainWindow::AddDroppedPaths(const std::vector<std::wstring>& paths, bool addToDock, bool addToEdge)
    {
        std::wstring prefCat = m_currentSection.starts_with(kCategoryPrefix) ? m_currentSection.substr(wcslen(kCategoryPrefix)) : std::wstring{};
        int added = 0;
        for (const auto& p : paths)
        {
            auto created = AppScannerService::CreateAppFromPath(p, m_store.categories, prefCat);
            if (!created) continue;
            auto key = AppScannerService::NormalizeTargetKey(created->targetPath, created->arguments);
            std::wstring targetId;
            for (const auto& existing : m_store.apps)
            {
                if (AppScannerService::NormalizeTargetKey(existing.targetPath, existing.arguments) == key) { targetId = existing.id; break; }
            }
            if (targetId.empty())
            {
                targetId = created->id;
                m_store.apps.push_back(std::move(*created));
                ++added;
            }
            if (addToDock && std::none_of(m_store.dockAppIds.begin(), m_store.dockAppIds.end(), [&](const auto& id) { return EqualsIgnoreCase(id, targetId); }))
            {
                m_store.dockAppIds.push_back(targetId);
                if (added == 0) ++added;
            }
            if (addToEdge && std::none_of(m_store.edgeDrawerAppIds.begin(), m_store.edgeDrawerAppIds.end(), [&](const auto& id) { return EqualsIgnoreCase(id, targetId); }))
            {
                m_store.edgeDrawerAppIds.push_back(targetId);
                if (added == 0) ++added;
            }
        }
        if (added > 0)
        {
            SaveStore();
            RebuildNavigationMenu();
            if (m_currentSection != kSectionSettings) RefreshActiveView();
            StartAsyncIconExtraction();
            if (m_dockController) m_dockController->RebuildSlots();
            if (m_edgeDrawer) m_edgeDrawer->RebuildAppsList();
        }
        return added;
    }

    void MainWindow::ExportBackup()
    {
        if (auto dest = ShowSaveFileDialog(m_hwnd, L"导出配置备份", L"vexa-launcher-backup.json", L"json", { { L"JSON 配置文件", L"*.json" } }))
        {
            bool ok = m_storage.Export(*dest, m_store);
            ShowToast(ok ? (L"已导出配置备份到 " + *dest) : L"导出配置失败", ok ? InfoBarSeverity::Success : InfoBarSeverity::Error);
        }
    }

    void MainWindow::ImportBackup()
    {
        if (auto src = ShowOpenFileDialog(m_hwnd, L"导入配置备份", { { L"JSON 配置文件", L"*.json" } }))
        {
            if (auto imported = m_storage.Import(*src))
            {
                m_store = std::move(*imported);
                SaveStore();
                ApplyTheme(m_store.config.themeMode);
                ApplyBackdrop(m_store.config.backdropMode);
                ApplyHotkey(m_store.config.globalHotkey, false);
                ApplyTrayVisibility(m_store.config.showTrayIcon);
                SyncDockState();
                SyncEdgeDrawerState();
                RebuildNavigationMenu();
                RefreshActiveView();
                StartAsyncIconExtraction();
                ShowToast(L"已成功导入配置备份", InfoBarSeverity::Success);
            }
            else ShowToast(L"所选文件不是有效的配置备份", InfoBarSeverity::Error);
        }
    }

    void MainWindow::ShowToast(const std::wstring& message, InfoBarSeverity severity)
    {
        m_toastTimer.Stop();
        ToastBar().Severity(severity);
        ToastBar().Title(severity == InfoBarSeverity::Success ? L"操作成功" : (severity == InfoBarSeverity::Error ? L"发生错误" : L"提示"));
        ToastBar().Message(message);
        ToastBar().IsOpen(true);
        m_toastTimer.Start();
    }

    void MainWindow::ShowMainWindow(bool focusSearch)
    {
        if (m_hwnd)
        {
            ShowWindow(m_hwnd, SW_SHOW);
            ShowWindow(m_hwnd, SW_RESTORE);
        }
        Activate();
        if (m_hwnd) SetForegroundWindow(m_hwnd);
        if (focusSearch) SearchBox().Focus(FocusState::Programmatic);
    }

    void MainWindow::HideMainWindowToTray()
    {
        if (m_trayService) m_trayService->SetVisible(true);
        if (m_hwnd) ShowWindow(m_hwnd, SW_HIDE);
    }

    void MainWindow::ToggleMainWindowVisibility(bool focusSearch)
    {
        bool vis = m_hwnd && IsWindowVisible(m_hwnd) != FALSE;
        bool iconic = m_hwnd && IsIconic(m_hwnd) != FALSE;
        bool fg = m_hwnd && GetForegroundWindow() == m_hwnd;
        if (!vis || iconic || !fg) ShowMainWindow(focusSearch);
        else if (m_store.config.minimizeToTray || m_store.config.closeToTray) HideMainWindowToTray();
        else if (m_hwnd) ShowWindow(m_hwnd, SW_MINIMIZE);
    }

    void MainWindow::ExitApplication()
    {
        m_isForceExiting = true;
        if (m_dockController) { m_dockController->Dispose(); m_dockController.reset(); }
        if (m_edgeDrawer) { m_edgeDrawer->ShutdownDrawer(); m_edgeDrawer = nullptr; }
        m_trayService.reset();
        Close();
    }

    void MainWindow::OnNavItemInvoked(NavigationView const&, NavigationViewItemInvokedEventArgs const& args)
    {
        if (args.IsSettingsInvoked()) { SelectSection(kSectionSettings); return; }
        auto container = args.InvokedItemContainer().try_as<NavigationViewItem>();
        if (!container) return;
        std::wstring tag = unbox_value_or<hstring>(container.Tag(), L"").c_str();
        if (tag == L"action:add_category") { ShowCategoryDialogAsync({}); SyncNavigationSelection(); }
        else if (tag == L"action:scan_apps") { ShowScanAppsDialogAsync(); SyncNavigationSelection(); }
        else if (tag == L"action:manage_dock") { ShowQuickListDialogAsync(QuickListTargetMode::Dock); SyncNavigationSelection(); }
        else if (tag == L"action:manage_edge") { ShowQuickListDialogAsync(QuickListTargetMode::EdgeDrawer); SyncNavigationSelection(); }
        else if (!tag.empty()) SelectSection(tag);
    }

    void MainWindow::OnSearchTextChanged(AutoSuggestBox const& sender, AutoSuggestBoxTextChangedEventArgs const&)
    {
        m_searchQuery = Trim(std::wstring(sender.Text()));
        if (m_currentSection != kSectionSettings || !m_searchQuery.empty()) RefreshActiveView();
    }

    void MainWindow::OnSearchQuerySubmitted(AutoSuggestBox const&, AutoSuggestBoxQuerySubmittedEventArgs const&)
    {
        auto list = GetFilteredCatalogApps();
        if (!list.empty()) LaunchItemById(list[0]->id, false);
    }

    void MainWindow::OnAddAppClick(IInspectable const&, RoutedEventArgs const&) { ShowAddOrEditAppDialogAsync({}); }
    void MainWindow::OnScanAppsClick(IInspectable const&, RoutedEventArgs const&) { ShowScanAppsDialogAsync(); }

    void MainWindow::OnDismissFirstRunBanner(InfoBar const&, IInspectable const&)
    {
        m_store.config.hasCompletedFirstRun = true;
        SaveStore();
    }

    void MainWindow::OnFocusSearchAccelerator(KeyboardAccelerator const&, KeyboardAcceleratorInvokedEventArgs const& args)
    {
        if (m_isRecordingHotkey || m_isDialogOpen) return;
        SearchBox().Focus(FocusState::Programmatic);
        args.Handled(true);
    }

    void MainWindow::OnAddAppAccelerator(KeyboardAccelerator const&, KeyboardAcceleratorInvokedEventArgs const& args)
    {
        if (m_isRecordingHotkey || m_isDialogOpen) return;
        ShowAddOrEditAppDialogAsync({});
        args.Handled(true);
    }

    void MainWindow::OnEscapeAccelerator(KeyboardAccelerator const&, KeyboardAcceleratorInvokedEventArgs const& args)
    {
        if (m_isRecordingHotkey || m_isDialogOpen) return;
        if (!m_searchQuery.empty()) { SearchBox().Text(L""); args.Handled(true); }
    }

    void MainWindow::OnRootDragOver(IInspectable const&, DragEventArgs const& e)
    {
        if (e.DataView().Contains(StandardDataFormats::StorageItems()))
        {
            e.AcceptedOperation(DataPackageOperation::Copy);
            DropOverlay().Visibility(Visibility::Visible);
        }
    }

    void MainWindow::OnRootDragLeave(IInspectable const&, DragEventArgs const&)
    {
        DropOverlay().Visibility(Visibility::Collapsed);
    }

    fire_and_forget MainWindow::OnRootDrop(IInspectable const&, DragEventArgs const& e)
    {
        auto def = e.GetDeferral();
        DropOverlay().Visibility(Visibility::Collapsed);
        std::vector<std::wstring> paths;
        try
        {
            if (e.DataView().Contains(StandardDataFormats::StorageItems()))
            {
                auto items = co_await e.DataView().GetStorageItemsAsync();
                for (auto const& it : items) if (!it.Path().empty()) paths.push_back(std::wstring(it.Path()));
            }
        }
        catch (...) {}
        def.Complete();
        int n = AddDroppedPaths(paths, false, false);
        ShowToast(n > 0 ? (L"已通过拖拽添加 " + std::to_wstring(n) + L" 个项目") : L"拖入的项目已存在或暂不支持",
            n > 0 ? InfoBarSeverity::Success : InfoBarSeverity::Warning);
    }
}
