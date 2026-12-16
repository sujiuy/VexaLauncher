#include "pch.h"
#include "UI/SettingsPanelBuilder.h"
#include "UI/UiHelpers.h"
#include "Helpers/Win32Utils.h"
#include "Services/HotkeyService.h"

using namespace winrt;
using namespace winrt::Microsoft::UI::Input;
using namespace winrt::Microsoft::UI::Xaml;
using namespace winrt::Microsoft::UI::Xaml::Automation;
using namespace winrt::Microsoft::UI::Xaml::Controls;
using namespace winrt::Microsoft::UI::Xaml::Input;
using namespace winrt::Microsoft::UI::Xaml::Media;
using namespace winrt::Windows::System;
using namespace winrt::Windows::UI::Core;
using namespace VexaLauncher::Models;
using namespace VexaLauncher::Helpers;
using namespace VexaLauncher::Services;

namespace VexaLauncher::UI
{
    namespace
    {
        Border MakeCard(const StackPanel& body)
        {
            Border b;
            b.CornerRadius({ 10, 10, 10, 10 });
            b.BorderThickness({ 1, 1, 1, 1 });
            b.Padding({ 18, 14, 18, 14 });
            if (auto bg = TryThemeBrush(L"CardBackgroundFillColorDefaultBrush")) b.Background(bg);
            if (auto st = TryThemeBrush(L"CardStrokeColorDefaultBrush")) b.BorderBrush(st);
            b.Child(body);
            return b;
        }

        Grid MakeSettingRow(const wchar_t* title, const wchar_t* desc, const UIElement& rightControl)
        {
            Grid row; row.ColumnSpacing(16);
            ColumnDefinition c0; c0.Width(GridLengthHelper::FromValueAndType(1, GridUnitType::Star));
            ColumnDefinition c1; c1.Width(GridLengthHelper::Auto());
            row.ColumnDefinitions().Append(c0); row.ColumnDefinitions().Append(c1);

            StackPanel left; left.VerticalAlignment(VerticalAlignment::Center);
            TextBlock t; t.Text(title); if (auto st = TryThemeStyle(L"BodyStrongTextBlockStyle")) t.Style(st);
            TextBlock d; d.Text(desc); if (auto st = TryThemeStyle(L"CaptionTextBlockStyle")) d.Style(st);
            if (auto sec = TryThemeBrush(L"TextFillColorSecondaryBrush")) d.Foreground(sec);
            d.TextWrapping(TextWrapping::Wrap);
            left.Children().Append(t); left.Children().Append(d);

            if (auto fe = rightControl.try_as<FrameworkElement>())
            {
                Grid::SetColumn(fe, 1);
                fe.VerticalAlignment(VerticalAlignment::Center);
            }
            row.Children().Append(left);
            row.Children().Append(rightControl);
            return row;
        }

        StackPanel MakeSection(const wchar_t* headerTitle, const Border& card, const Button& headerBtn = nullptr)
        {
            StackPanel sec; sec.Spacing(8);
            Grid hdr;
            TextBlock ht; ht.Text(headerTitle); ht.VerticalAlignment(VerticalAlignment::Center);
            if (auto st = TryThemeStyle(L"BodyStrongTextBlockStyle")) ht.Style(st);
            hdr.Children().Append(ht);
            if (headerBtn)
            {
                headerBtn.HorizontalAlignment(HorizontalAlignment::Right);
                hdr.Children().Append(headerBtn);
            }
            sec.Children().Append(hdr);
            sec.Children().Append(card);
            return sec;
        }

        ComboBox MakeCombo(std::initializer_list<std::pair<const wchar_t*, const wchar_t*>> items, const std::wstring& selectedTag)
        {
            ComboBox cb; cb.Width(168);
            int idx = 0, sel = 0;
            for (const auto& [label, tag] : items)
            {
                ComboBoxItem ci; ci.Content(box_value(label)); ci.Tag(box_value(tag));
                cb.Items().Append(ci);
                if (EqualsIgnoreCase(tag, selectedTag)) sel = idx;
                ++idx;
            }
            if (cb.Items().Size() > 0) cb.SelectedIndex(sel);
            return cb;
        }

        ToggleSwitch MakeToggle(bool isOn, const wchar_t* onText, const wchar_t* offText, const wchar_t* autoId = nullptr)
        {
            ToggleSwitch ts; ts.MinWidth(0); ts.IsOn(isOn); ts.OnContent(box_value(onText)); ts.OffContent(box_value(offText));
            if (autoId) AutomationProperties::SetAutomationId(ts, autoId);
            return ts;
        }

        Border MakeSep()
        {
            Border line; line.Height(1); line.Opacity(0.5);
            if (auto br = TryThemeBrush(L"DividerStrokeColorDefaultBrush")) line.Background(br);
            return line;
        }
    }

    ScrollViewer SettingsPanelBuilder::Build(LauncherDataStore& store, const SettingsCallbacks& cb)
    {
        ScrollViewer sv;
        sv.VerticalScrollBarVisibility(ScrollBarVisibility::Auto);
        sv.Padding({ 0, 0, 12, 28 });

        StackPanel root; root.Spacing(18); root.HorizontalAlignment(HorizontalAlignment::Stretch);

        // 1. Appearance & Backdrop
        {
            StackPanel body; body.Spacing(14);
            auto themeCombo = MakeCombo({ { L"跟随系统", L"System" }, { L"浅色模式", L"Light" }, { L"深色模式", L"Dark" } }, store.config.themeMode);
            themeCombo.SelectionChanged([&store, cb, themeCombo](auto const&, auto const&)
            {
                if (auto ci = themeCombo.SelectedItem().try_as<ComboBoxItem>())
                {
                    store.config.themeMode = unbox_value_or<hstring>(ci.Tag(), L"System").c_str();
                    if (cb.onThemeChanged) cb.onThemeChanged(store.config.themeMode);
                    if (cb.onConfigSaved) cb.onConfigSaved();
                }
            });
            auto bdCombo = MakeCombo({ { L"Mica Alt（推荐）", L"MicaAlt" }, { L"Mica 云母", L"Mica" }, { L"Acrylic 亚克力", L"Acrylic" } }, store.config.backdropMode);
            bdCombo.SelectionChanged([&store, cb, bdCombo](auto const&, auto const&)
            {
                if (auto ci = bdCombo.SelectedItem().try_as<ComboBoxItem>())
                {
                    store.config.backdropMode = unbox_value_or<hstring>(ci.Tag(), L"MicaAlt").c_str();
                    if (cb.onBackdropChanged) cb.onBackdropChanged(store.config.backdropMode);
                    if (cb.onConfigSaved) cb.onConfigSaved();
                }
            });
            body.Children().Append(MakeSettingRow(L"应用主题", L"选择启动器的浅色或深色界面外观", themeCombo));
            body.Children().Append(MakeSep());
            body.Children().Append(MakeSettingRow(L"窗口背景材质", L"使用 Windows 11 原生云母（Mica）或亚克力背景效果", bdCombo));
            root.Children().Append(MakeSection(L"外观与材质", MakeCard(body)));
        }

        // 2. Startup, Launch Behavior & Global Hotkey
        {
            StackPanel body; body.Spacing(14);
            auto bootMinToggle = MakeToggle(store.config.startMinimizedOnBoot, L"静默", L"显示窗口");
            bootMinToggle.IsEnabled(store.config.launchAtStartup);
            bootMinToggle.Toggled([&store, cb, bootMinToggle](auto const&, auto const&)
            {
                store.config.startMinimizedOnBoot = bootMinToggle.IsOn();
                if (cb.onConfigSaved) cb.onConfigSaved();
            });

            auto startupToggle = MakeToggle(store.config.launchAtStartup, L"开启", L"关闭", L"LaunchAtStartupToggle");
            startupToggle.Toggled([cb, startupToggle, bootMinToggle](auto const&, auto const&)
            {
                bool on = startupToggle.IsOn();
                bootMinToggle.IsEnabled(on);
                if (cb.onLaunchAtStartupChanged) cb.onLaunchAtStartupChanged(on);
            });

            auto singleToggle = MakeToggle(store.config.singleClickLaunch, L"单击", L"双击");
            singleToggle.Toggled([&store, cb, singleToggle](auto const&, auto const&)
            {
                store.config.singleClickLaunch = singleToggle.IsOn();
                if (cb.onConfigSaved) cb.onConfigSaved();
            });

            auto minToggle = MakeToggle(store.config.minimizeOnLaunch, L"开启", L"关闭");
            minToggle.Toggled([&store, cb, minToggle](auto const&, auto const&)
            {
                store.config.minimizeOnLaunch = minToggle.IsOn();
                if (cb.onConfigSaved) cb.onConfigSaved();
            });

            // Hotkey recorder (supports single key or combo)
            StackPanel hkBox; hkBox.Orientation(Orientation::Horizontal); hkBox.Spacing(8);
            Button hkBtn; hkBtn.MinWidth(168);
            Button hkClear; hkClear.Content(box_value(L"清除"));
            auto recording = std::make_shared<bool>(false);

            auto updateHkLabel = [&store, hkBtn, hkClear, recording]()
            {
                auto k = store.config.globalHotkey;
                bool disabled = k.empty() || EqualsIgnoreCase(k, L"None");
                if (*recording) hkBtn.Content(box_value(L"请按下任意键... (Esc取消)"));
                else if (disabled) hkBtn.Content(box_value(L"未设置（点击录制）"));
                else
                {
                    std::wstring pretty;
                    for (wchar_t ch : k) { if (ch == L'+') pretty += L" + "; else pretty += ch; }
                    hkBtn.Content(box_value(pretty));
                }
                hkClear.IsEnabled(!disabled && !*recording);
            };
            updateHkLabel();

            hkBtn.Click([cb, hkBtn, recording, updateHkLabel](auto const&, auto const&)
            {
                *recording = !*recording;
                if (cb.onHotkeyRecordingChanged) cb.onHotkeyRecordingChanged(*recording);
                updateHkLabel();
                if (*recording) hkBtn.Focus(FocusState::Programmatic);
            });
            hkBtn.LostFocus([cb, recording, updateHkLabel](auto const&, auto const&)
            {
                if (*recording)
                {
                    *recording = false;
                    if (cb.onHotkeyRecordingChanged) cb.onHotkeyRecordingChanged(false);
                    updateHkLabel();
                }
            });
            hkBtn.PreviewKeyDown([&store, cb, recording, updateHkLabel](auto const&, KeyRoutedEventArgs const& e)
            {
                if (!*recording) return;
                e.Handled(true);
                if (e.Key() == VirtualKey::Escape)
                {
                    *recording = false;
                    if (cb.onHotkeyRecordingChanged) cb.onHotkeyRecordingChanged(false);
                    updateHkLabel();
                    return;
                }
                if (HotkeyService::IsModifierKey(e.Key())) return;
                auto isDown = [](VirtualKey k) {
                    return (InputKeyboardSource::GetKeyStateForCurrentThread(k) & CoreVirtualKeyStates::Down) == CoreVirtualKeyStates::Down;
                };
                auto fmt = HotkeyService::FormatFromVirtualKey(e.Key(),
                    isDown(VirtualKey::Control), isDown(VirtualKey::Menu), isDown(VirtualKey::Shift),
                    isDown(VirtualKey::LeftWindows) || isDown(VirtualKey::RightWindows));
                if (fmt.empty()) return;

                *recording = false;
                store.config.globalHotkey = fmt;
                updateHkLabel();
                if (cb.onHotkeyRecordingChanged) cb.onHotkeyRecordingChanged(false);
                if (cb.onHotkeyChanged) cb.onHotkeyChanged(fmt);
                if (cb.onConfigSaved) cb.onConfigSaved();
            });
            hkClear.Click([&store, cb, recording, updateHkLabel](auto const&, auto const&)
            {
                *recording = false;
                store.config.globalHotkey = L"None";
                updateHkLabel();
                if (cb.onHotkeyRecordingChanged) cb.onHotkeyRecordingChanged(false);
                if (cb.onHotkeyChanged) cb.onHotkeyChanged(L"None");
                if (cb.onConfigSaved) cb.onConfigSaved();
            });
            hkBox.Children().Append(hkBtn); hkBox.Children().Append(hkClear);

            body.Children().Append(MakeSettingRow(L"开机自动启动", L"登录 Windows 桌面时自动启动 Vexa Launcher（写入当前用户启动项，无需管理员权限）", startupToggle));
            body.Children().Append(MakeSep());
            body.Children().Append(MakeSettingRow(L"开机静默启动到后台", L"开机自启时不弹出主窗口，直接驻留托盘并按设置显示底部 Dock 或贴边小窗", bootMinToggle));
            body.Children().Append(MakeSep());
            body.Children().Append(MakeSettingRow(L"单击卡片直接启动软件", L"关闭后需双击软件卡片才会启动（适合避免误触）", singleToggle));
            body.Children().Append(MakeSep());
            body.Children().Append(MakeSettingRow(L"启动软件后自动最小化", L"点击启动目标软件后自动将启动器收起到任务栏", minToggle));
            body.Children().Append(MakeSep());
            body.Children().Append(MakeSettingRow(L"全局呼出快捷键（支持单键或组合键）", L"点击右侧录制框后直接按下任意单键（如 F2、`）或组合键（如 Alt+Q、Ctrl+Alt+Space）", hkBox));
            root.Children().Append(MakeSection(L"启动行为与快捷键", MakeCard(body)));
        }

        // 3. System Tray & Window Behavior
        {
            StackPanel body; body.Spacing(14);
            auto showTray = MakeToggle(store.config.showTrayIcon, L"显示", L"关闭");
            auto minTray = MakeToggle(store.config.minimizeToTray, L"托盘", L"任务栏");
            auto closeTray = MakeToggle(store.config.closeToTray, L"托盘", L"退出");

            showTray.Toggled([&store, cb, showTray](auto const&, auto const&)
            {
                store.config.showTrayIcon = showTray.IsOn();
                if (cb.onTrayVisibilityChanged) cb.onTrayVisibilityChanged(showTray.IsOn());
                if (cb.onConfigSaved) cb.onConfigSaved();
            });
            minTray.Toggled([&store, cb, minTray, showTray](auto const&, auto const&)
            {
                store.config.minimizeToTray = minTray.IsOn();
                if (minTray.IsOn() && !store.config.showTrayIcon)
                {
                    store.config.showTrayIcon = true;
                    showTray.IsOn(true);
                    if (cb.onTrayVisibilityChanged) cb.onTrayVisibilityChanged(true);
                }
                if (cb.onConfigSaved) cb.onConfigSaved();
            });
            closeTray.Toggled([&store, cb, closeTray, showTray](auto const&, auto const&)
            {
                store.config.closeToTray = closeTray.IsOn();
                if (closeTray.IsOn() && !store.config.showTrayIcon)
                {
                    store.config.showTrayIcon = true;
                    showTray.IsOn(true);
                    if (cb.onTrayVisibilityChanged) cb.onTrayVisibilityChanged(true);
                }
                if (cb.onConfigSaved) cb.onConfigSaved();
            });

            body.Children().Append(MakeSettingRow(L"显示系统托盘图标", L"在任务栏右下角常驻显示托盘图标，支持单击呼出主界面与右键菜单", showTray));
            body.Children().Append(MakeSep());
            body.Children().Append(MakeSettingRow(L"点击最小化按钮时隐藏到托盘", L"开启后点击窗口「最小化」按钮将隐藏到系统托盘（关闭则保留在任务栏）", minTray));
            body.Children().Append(MakeSep());
            body.Children().Append(MakeSettingRow(L"点击关闭按钮时最小化到托盘", L"开启后点击窗口右上角 × 不会退出，而是隐藏到托盘（托盘右键可彻底退出）", closeTray));
            root.Children().Append(MakeSection(L"系统托盘与窗口行为", MakeCard(body)));
        }

        // 4. macOS Bottom Dock
        {
            Button manageDockBtn;
            if (auto st = TryThemeStyle(L"AccentButtonStyle")) manageDockBtn.Style(st);
            manageDockBtn.Content(box_value(L"+ 自定义 Dock 程序"));
            manageDockBtn.Click([cb](auto const&, auto const&) { if (cb.onManageDock) cb.onManageDock(); });

            StackPanel body; body.Spacing(14);
            auto showDock = MakeToggle(store.config.showDock, L"开启", L"关闭");
            showDock.Toggled([&store, cb, showDock](auto const&, auto const&)
            {
                store.config.showDock = showDock.IsOn();
                if (cb.onDockSettingsChanged) cb.onDockSettingsChanged();
                if (cb.onConfigSaved) cb.onConfigSaved();
            });
            auto dockSize = MakeCombo({ { L"紧凑（小图标）", L"Small" }, { L"标准（推荐）", L"Medium" }, { L"宽大（大图标）", L"Large" } }, store.config.dockSize);
            dockSize.SelectionChanged([&store, cb, dockSize](auto const&, auto const&)
            {
                if (auto ci = dockSize.SelectedItem().try_as<ComboBoxItem>())
                {
                    store.config.dockSize = unbox_value_or<hstring>(ci.Tag(), L"Medium").c_str();
                    if (cb.onDockSettingsChanged) cb.onDockSettingsChanged();
                    if (cb.onConfigSaved) cb.onConfigSaved();
                }
            });
            auto dockTop = MakeToggle(store.config.dockAlwaysOnTop, L"置顶", L"普通");
            dockTop.Toggled([&store, cb, dockTop](auto const&, auto const&)
            {
                store.config.dockAlwaysOnTop = dockTop.IsOn();
                if (cb.onDockSettingsChanged) cb.onDockSettingsChanged();
                if (cb.onConfigSaved) cb.onConfigSaved();
            });
            auto dockAuto = MakeToggle(store.config.dockAutoHide, L"开启", L"常驻");
            dockAuto.Toggled([&store, cb, dockAuto](auto const&, auto const&)
            {
                store.config.dockAutoHide = dockAuto.IsOn();
                if (cb.onDockSettingsChanged) cb.onDockSettingsChanged();
                if (cb.onConfigSaved) cb.onConfigSaved();
            });

            body.Children().Append(MakeSettingRow(L"启用底部 Dock 快捷栏", L"在屏幕底部悬浮显示液态玻璃快捷启动栏，支持悬停波浪放大与直接拖拽添加软件", showDock));
            body.Children().Append(MakeSep());
            body.Children().Append(MakeSettingRow(L"Dock 图标尺寸", L"调整底部 Dock 快捷图标大小与栏体高度", dockSize));
            body.Children().Append(MakeSep());
            body.Children().Append(MakeSettingRow(L"Dock 始终置顶显示", L"保持底部 Dock 悬浮在其他应用窗口之上，随时一键切换或启动软件", dockTop));
            body.Children().Append(MakeSep());
            body.Children().Append(MakeSettingRow(L"自动隐藏底部 Dock（类 macOS 边缘呼出）", L"平时自动向下收起不遮挡内容，鼠标移至屏幕底部居中区域平滑滑出", dockAuto));
            root.Children().Append(MakeSection(L"底部悬浮 Dock（类 macOS 风格）", MakeCard(body), manageDockBtn));
        }

        // 5. Screen-Edge Mini Drawer
        {
            Button manageEdgeBtn;
            if (auto st = TryThemeStyle(L"AccentButtonStyle")) manageEdgeBtn.Style(st);
            manageEdgeBtn.Content(box_value(L"+ 自定义小窗软件"));
            manageEdgeBtn.Click([cb](auto const&, auto const&) { if (cb.onManageEdgeDrawer) cb.onManageEdgeDrawer(); });

            StackPanel body; body.Spacing(14);
            auto showEdge = MakeToggle(store.config.showEdgeDrawer, L"开启", L"关闭");
            showEdge.Toggled([&store, cb, showEdge](auto const&, auto const&)
            {
                store.config.showEdgeDrawer = showEdge.IsOn();
                if (cb.onEdgeDrawerSettingsChanged) cb.onEdgeDrawerSettingsChanged();
                if (cb.onConfigSaved) cb.onConfigSaved();
            });
            auto edgeSide = MakeCombo({ { L"屏幕右侧边缘", L"Right" }, { L"屏幕左侧边缘", L"Left" } }, store.config.edgeDrawerSide);
            edgeSide.SelectionChanged([&store, cb, edgeSide](auto const&, auto const&)
            {
                if (auto ci = edgeSide.SelectedItem().try_as<ComboBoxItem>())
                {
                    store.config.edgeDrawerSide = unbox_value_or<hstring>(ci.Tag(), L"Right").c_str();
                    if (cb.onEdgeDrawerSettingsChanged) cb.onEdgeDrawerSettingsChanged();
                    if (cb.onConfigSaved) cb.onConfigSaved();
                }
            });
            auto edgeAuto = MakeToggle(store.config.edgeDrawerAutoHide, L"自动隐藏", L"常驻展开");
            edgeAuto.Toggled([&store, cb, edgeAuto](auto const&, auto const&)
            {
                store.config.edgeDrawerAutoHide = edgeAuto.IsOn();
                if (cb.onEdgeDrawerSettingsChanged) cb.onEdgeDrawerSettingsChanged();
                if (cb.onConfigSaved) cb.onConfigSaved();
            });
            auto edgeVert = MakeCombo({ { L"靠上（20%）", L"20" }, { L"居中（40%）", L"40" }, { L"偏下（65%）", L"65" } },
                std::to_wstring(store.config.edgeDrawerVerticalPercent));
            edgeVert.SelectionChanged([&store, cb, edgeVert](auto const&, auto const&)
            {
                if (auto ci = edgeVert.SelectedItem().try_as<ComboBoxItem>())
                {
                    try { store.config.edgeDrawerVerticalPercent = std::stoi(std::wstring(unbox_value_or<hstring>(ci.Tag(), L"40"))); } catch (...) {}
                    if (cb.onEdgeDrawerSettingsChanged) cb.onEdgeDrawerSettingsChanged();
                    if (cb.onConfigSaved) cb.onConfigSaved();
                }
            });

            body.Children().Append(MakeSettingRow(L"启用屏幕贴边快捷小窗口", L"独立吸附在屏幕左侧或右侧边缘的小窗口，支持自定义添加任意软件与拖拽加入", showEdge));
            body.Children().Append(MakeSep());
            body.Children().Append(MakeSettingRow(L"吸附屏幕边缘位置", L"选择快捷小窗口贴靠在屏幕右侧或左侧边缘", edgeSide));
            body.Children().Append(MakeSep());
            body.Children().Append(MakeSettingRow(L"贴边自动隐藏", L"平时自动收起到屏幕边缘仅保留细微触发条，鼠标移入滑出、移开自动收起", edgeAuto));
            body.Children().Append(MakeSep());
            body.Children().Append(MakeSettingRow(L"垂直停靠高度", L"调节快捷小窗口在屏幕侧边的上下停靠位置", edgeVert));
            root.Children().Append(MakeSection(L"贴边隐藏快捷小窗口", MakeCard(body), manageEdgeBtn));
        }

        // 6. Category Management
        {
            Button addCatBtn; addCatBtn.Content(box_value(L"+ 新建分类"));
            addCatBtn.Click([cb](auto const&, auto const&) { if (cb.onAddCategory) cb.onAddCategory(); });

            StackPanel catList; catList.Spacing(4);
            for (const auto& cat : store.categories)
            {
                int count = 0;
                for (const auto& a : store.apps) if (EqualsIgnoreCase(a.categoryId, cat.id)) ++count;

                Grid row; row.Padding({ 6, 5, 6, 5 }); row.ColumnSpacing(10);
                auto addC = [&](GridLength gl) { ColumnDefinition c; c.Width(gl); row.ColumnDefinitions().Append(c); };
                addC(GridLengthHelper::Auto());
                addC(GridLengthHelper::FromValueAndType(1, GridUnitType::Star));
                addC(GridLengthHelper::Auto());
                addC(GridLengthHelper::Auto());

                Border badge; badge.Width(30); badge.Height(30); badge.CornerRadius({ 7, 7, 7, 7 });
                badge.Background(HexToBrush(cat.colorHex, 38));
                FontIcon fi; fi.Glyph(cat.glyph); fi.FontSize(14); fi.Foreground(HexToBrush(cat.colorHex));
                fi.HorizontalAlignment(HorizontalAlignment::Center); fi.VerticalAlignment(VerticalAlignment::Center);
                badge.Child(fi); row.Children().Append(badge);

                TextBlock nm; nm.Text(cat.name); nm.VerticalAlignment(VerticalAlignment::Center);
                if (auto st = TryThemeStyle(L"BodyStrongTextBlockStyle")) nm.Style(st);
                Grid::SetColumn(nm, 1); row.Children().Append(nm);

                TextBlock ct; ct.Text(std::to_wstring(count) + L" 款软件"); ct.VerticalAlignment(VerticalAlignment::Center);
                if (auto st = TryThemeStyle(L"CaptionTextBlockStyle")) ct.Style(st);
                if (auto sec = TryThemeBrush(L"TextFillColorSecondaryBrush")) ct.Foreground(sec);
                Grid::SetColumn(ct, 2); row.Children().Append(ct);

                StackPanel ops; ops.Orientation(Orientation::Horizontal); ops.Spacing(4); Grid::SetColumn(ops, 3);
                auto catId = cat.id;
                auto mkBtn = [&](const wchar_t* glyph, const wchar_t* tip, bool en, std::function<void()> fn, bool red = false)
                {
                    Button b; b.Width(30); b.Height(30); b.Padding({ 0,0,0,0 }); b.BorderThickness({ 0,0,0,0 });
                    b.Background(SolidColorBrush(Microsoft::UI::Colors::Transparent())); b.IsEnabled(en);
                    ToolTipService::SetToolTip(b, box_value(tip));
                    FontIcon ic; ic.Glyph(glyph); ic.FontSize(12); if (red) ic.Foreground(HexToBrush(L"#DC2626"));
                    b.Content(ic);
                    b.Click([fn](auto const&, auto const&) { if (fn) fn(); });
                    return b;
                };
                ops.Children().Append(mkBtn(L"\uE74A", L"上移", cat.CanDelete(), [cb, catId]() { if (cb.onMoveCategory) cb.onMoveCategory(catId, -1); }));
                ops.Children().Append(mkBtn(L"\uE74B", L"下移", cat.CanDelete(), [cb, catId]() { if (cb.onMoveCategory) cb.onMoveCategory(catId, +1); }));
                ops.Children().Append(mkBtn(L"\uE70F", L"编辑", true, [cb, catId]() { if (cb.onEditCategory) cb.onEditCategory(catId); }));
                ops.Children().Append(mkBtn(L"\uE74D", L"删除", cat.CanDelete(), [cb, catId]() { if (cb.onDeleteCategory) cb.onDeleteCategory(catId); }, true));
                row.Children().Append(ops);
                catList.Children().Append(row);
            }
            root.Children().Append(MakeSection(L"软件分类管理", MakeCard(catList), addCatBtn));
        }

        // 7. Data Backup & Maintenance
        {
            StackPanel body; body.Spacing(12);
            TextBlock desc; desc.Text(L"所有软件分类、固定常用项与启动频率均保存在本地 JSON 文件中，支持随时导出备份或迁移到其他电脑。");
            if (auto st = TryThemeStyle(L"CaptionTextBlockStyle")) desc.Style(st);
            if (auto sec = TryThemeBrush(L"TextFillColorSecondaryBrush")) desc.Foreground(sec);
            desc.TextWrapping(TextWrapping::Wrap);

            StackPanel btns; btns.Orientation(Orientation::Horizontal); btns.Spacing(10);
            auto mkAct = [](const wchar_t* label, std::function<void()> fn)
            {
                Button b; b.Content(box_value(label)); b.Click([fn](auto const&, auto const&) { if (fn) fn(); });
                return b;
            };
            btns.Children().Append(mkAct(L"导出配置备份", cb.onExportBackup));
            btns.Children().Append(mkAct(L"导入配置备份", cb.onImportBackup));
            btns.Children().Append(mkAct(L"打开数据目录", cb.onOpenDataFolder));
            btns.Children().Append(mkAct(L"重置启动统计", cb.onResetStats));
            body.Children().Append(desc); body.Children().Append(btns);
            root.Children().Append(MakeSection(L"数据备份与维护", MakeCard(body)));
        }

        sv.Content(root);
        return sv;
    }
}
