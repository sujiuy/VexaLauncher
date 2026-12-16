#include "pch.h"
#include "UI/Dialogs.h"
#include "UI/UiHelpers.h"
#include "Helpers/Win32Utils.h"
#include "Services/AppScannerService.h"

using namespace winrt;
using namespace winrt::Windows::Foundation;
using namespace winrt::Microsoft::UI::Xaml;
using namespace winrt::Microsoft::UI::Xaml::Controls;
using namespace winrt::Microsoft::UI::Xaml::Media;
using namespace VexaLauncher::Models;
using namespace VexaLauncher::Helpers;
using namespace VexaLauncher::Services;

namespace VexaLauncher::UI
{
    namespace
    {
        ContentDialog CreateStyledDialog(const XamlRoot& root, ElementTheme theme, double maxWidth = 560.0)
        {
            ContentDialog dlg;
            dlg.XamlRoot(root);
            dlg.RequestedTheme(theme);
            if (auto st = TryThemeStyle(L"DefaultContentDialogStyle")) dlg.Style(st);
            if (maxWidth > 548.0) dlg.Resources().Insert(box_value(L"ContentDialogMaxWidth"), box_value(maxWidth));
            dlg.DefaultButton(ContentDialogButton::Primary);
            return dlg;
        }
    }

    IAsyncOperation<bool> ShowConfirmDialogAsync(XamlRoot xamlRoot, ElementTheme theme,
        const std::wstring& title, const std::wstring& content, const std::wstring& primaryText)
    {
        auto dlg = CreateStyledDialog(xamlRoot, theme);
        dlg.Title(box_value(title));
        TextBlock tb; tb.Text(content); tb.TextWrapping(TextWrapping::Wrap);
        dlg.Content(tb);
        dlg.PrimaryButtonText(primaryText);
        dlg.CloseButtonText(L"取消");
        auto res = co_await dlg.ShowAsync();
        co_return res == ContentDialogResult::Primary;
    }

    IAsyncOperation<bool> ShowAppEditDialogAsync(HWND ownerHwnd, XamlRoot xamlRoot, ElementTheme theme,
        const std::vector<AppCategory>& categories, const std::wstring& defaultCategoryId,
        LauncherAppItem& inOutItem, bool isEditing)
    {
        auto dlg = CreateStyledDialog(xamlRoot, theme, 580.0);
        dlg.Title(box_value(isEditing ? L"编辑软件信息" : L"添加软件"));
        dlg.PrimaryButtonText(isEditing ? L"保存修改" : L"添加到启动器");
        dlg.CloseButtonText(L"取消");

        ScrollViewer sv; sv.MaxHeight(470); sv.VerticalScrollBarVisibility(ScrollBarVisibility::Auto);
        StackPanel sp; sp.Spacing(12); sp.Width(480); sp.Padding({ 0, 4, 12, 4 });

        TextBox nameBox; nameBox.Header(box_value(L"软件名称 *")); nameBox.PlaceholderText(L"例如：Visual Studio Code"); nameBox.Text(inOutItem.name);

        Grid pathRow; pathRow.ColumnSpacing(8);
        ColumnDefinition pc0; pc0.Width(GridLengthHelper::FromValueAndType(1, GridUnitType::Star));
        ColumnDefinition pc1; pc1.Width(GridLengthHelper::Auto());
        pathRow.ColumnDefinitions().Append(pc0); pathRow.ColumnDefinitions().Append(pc1);
        TextBox pathBox; pathBox.Header(box_value(L"程序路径或网址 *")); pathBox.PlaceholderText(L"例如：C:\\Program Files\\...\\app.exe 或 https://..."); pathBox.Text(inOutItem.targetPath);
        Button browseBtn; browseBtn.Content(box_value(L"浏览...")); browseBtn.VerticalAlignment(VerticalAlignment::Bottom); Grid::SetColumn(browseBtn, 1);
        pathRow.Children().Append(pathBox); pathRow.Children().Append(browseBtn);

        ComboBox catCombo; catCombo.Header(box_value(L"所属分类")); catCombo.HorizontalAlignment(HorizontalAlignment::Stretch);
        std::wstring wantedCat = inOutItem.categoryId.empty() ? defaultCategoryId : inOutItem.categoryId;
        int selIdx = 0;
        for (size_t i = 0; i < categories.size(); ++i)
        {
            ComboBoxItem ci; ci.Content(box_value(categories[i].name)); ci.Tag(box_value(categories[i].id));
            catCombo.Items().Append(ci);
            if (EqualsIgnoreCase(categories[i].id, wantedCat)) selIdx = static_cast<int>(i);
        }
        if (catCombo.Items().Size() > 0) catCombo.SelectedIndex(selIdx);

        TextBox argsBox; argsBox.Header(box_value(L"启动参数（可选）")); argsBox.Text(inOutItem.arguments);
        TextBox wdBox; wdBox.Header(box_value(L"工作目录（可选）")); wdBox.Text(inOutItem.workingDirectory);
        TextBox descBox; descBox.Header(box_value(L"简介说明（可选）")); descBox.Text(inOutItem.description);
        TextBox tagsBox; tagsBox.Header(box_value(L"搜索标签（可选，空格分隔）")); tagsBox.Text(inOutItem.tags);

        Grid iconRow; iconRow.ColumnSpacing(8);
        ColumnDefinition ic0; ic0.Width(GridLengthHelper::FromValueAndType(1, GridUnitType::Star));
        ColumnDefinition ic1; ic1.Width(GridLengthHelper::Auto());
        iconRow.ColumnDefinitions().Append(ic0); iconRow.ColumnDefinitions().Append(ic1);
        TextBox iconBox; iconBox.Header(box_value(L"自定义图标路径（可选，留空自动提取）")); iconBox.Text(inOutItem.customIconPath);
        Button iconBrowse; iconBrowse.Content(box_value(L"选择图片")); iconBrowse.VerticalAlignment(VerticalAlignment::Bottom); Grid::SetColumn(iconBrowse, 1);
        iconRow.Children().Append(iconBox); iconRow.Children().Append(iconBrowse);

        StackPanel flags; flags.Orientation(Orientation::Horizontal); flags.Spacing(20);
        CheckBox pinChk; pinChk.Content(box_value(L"固定到常用软件")); pinChk.IsChecked(inOutItem.isPinned);
        CheckBox adminChk; adminChk.Content(box_value(L"默认以管理员身份运行")); adminChk.IsChecked(inOutItem.runAsAdmin);
        flags.Children().Append(pinChk); flags.Children().Append(adminChk);

        TextBlock errTb; errTb.Foreground(HexToBrush(L"#EF4444")); errTb.Visibility(Visibility::Collapsed);

        browseBtn.Click([ownerHwnd, pathBox, nameBox, argsBox, wdBox](auto const&, auto const&)
        {
            if (auto picked = ShowOpenFileDialog(ownerHwnd, L"选择可执行程序或快捷方式",
                { { L"应用程序与快捷方式", L"*.exe;*.lnk;*.bat;*.cmd;*.msc" }, { L"所有文件", L"*.*" } }))
            {
                std::filesystem::path p(*picked);
                if (EqualsIgnoreCase(p.extension().wstring(), L".lnk"))
                {
                    if (auto info = ResolveShortcut(*picked))
                    {
                        pathBox.Text(info->targetPath.empty() ? *picked : info->targetPath);
                        if (!info->arguments.empty()) argsBox.Text(info->arguments);
                        if (!info->workingDirectory.empty()) wdBox.Text(info->workingDirectory);
                    }
                    else pathBox.Text(*picked);
                }
                else pathBox.Text(*picked);

                if (Trim(std::wstring(nameBox.Text())).empty()) nameBox.Text(p.stem().wstring());
            }
        });

        iconBrowse.Click([ownerHwnd, iconBox](auto const&, auto const&)
        {
            if (auto picked = ShowOpenFileDialog(ownerHwnd, L"选择图标或图片文件",
                { { L"图片与图标", L"*.png;*.ico;*.jpg;*.jpeg;*.bmp" }, { L"所有文件", L"*.*" } }))
            {
                iconBox.Text(*picked);
            }
        });

        sp.Children().Append(nameBox); sp.Children().Append(pathRow); sp.Children().Append(catCombo);
        sp.Children().Append(argsBox); sp.Children().Append(wdBox); sp.Children().Append(descBox);
        sp.Children().Append(tagsBox); sp.Children().Append(iconRow); sp.Children().Append(flags);
        sp.Children().Append(errTb);
        sv.Content(sp);
        dlg.Content(sv);

        dlg.PrimaryButtonClick([nameBox, pathBox, errTb](auto const&, ContentDialogButtonClickEventArgs const& e)
        {
            if (Trim(std::wstring(nameBox.Text())).empty() || Trim(std::wstring(pathBox.Text())).empty())
            {
                e.Cancel(true);
                errTb.Text(L"请填写软件名称和程序路径。");
                errTb.Visibility(Visibility::Visible);
            }
        });

        auto res = co_await dlg.ShowAsync();
        if (res != ContentDialogResult::Primary) co_return false;

        if (inOutItem.id.empty()) inOutItem.id = NewGuidHex();
        inOutItem.name = Trim(std::wstring(nameBox.Text()));
        inOutItem.targetPath = TrimQuotes(std::wstring(pathBox.Text()));
        if (auto ci = catCombo.SelectedItem().try_as<ComboBoxItem>())
            inOutItem.categoryId = unbox_value_or<hstring>(ci.Tag(), UncategorizedCategoryId).c_str();
        inOutItem.arguments = Trim(std::wstring(argsBox.Text()));
        inOutItem.workingDirectory = TrimQuotes(std::wstring(wdBox.Text()));
        inOutItem.description = Trim(std::wstring(descBox.Text()));
        inOutItem.tags = Trim(std::wstring(tagsBox.Text()));
        inOutItem.customIconPath = TrimQuotes(std::wstring(iconBox.Text()));
        inOutItem.isPinned = pinChk.IsChecked() && pinChk.IsChecked().Value();
        inOutItem.runAsAdmin = adminChk.IsChecked() && adminChk.IsChecked().Value();
        if (inOutItem.addedAtUnix <= 0) inOutItem.addedAtUnix = NowUnixSeconds();
        co_return true;
    }

    IAsyncOperation<bool> ShowCategoryEditDialogAsync(XamlRoot xamlRoot, ElementTheme theme,
        AppCategory& inOutCategory, bool isEditing)
    {
        auto dlg = CreateStyledDialog(xamlRoot, theme, 500.0);
        dlg.Title(box_value(isEditing ? L"编辑软件分类" : L"新建软件分类"));
        dlg.PrimaryButtonText(isEditing ? L"保存分类" : L"创建分类");
        dlg.CloseButtonText(L"取消");

        StackPanel sp; sp.Spacing(14); sp.Width(420);
        TextBox nameBox; nameBox.Header(box_value(L"分类名称 *")); nameBox.PlaceholderText(L"例如：效率工具 / AI 应用"); nameBox.Text(inOutCategory.name);

        auto selectedGlyph = std::make_shared<std::wstring>(inOutCategory.glyph.empty() ? L"\uE8B7" : inOutCategory.glyph);
        auto selectedColor = std::make_shared<std::wstring>(inOutCategory.colorHex.empty() ? L"#2563EB" : inOutCategory.colorHex);

        static const std::array<const wchar_t*, 12> kGlyphs = {
            L"\uE8A5", L"\uE943", L"\uE90F", L"\uE768", L"\uE8BD", L"\uE790",
            L"\uE7FC", L"\uE8B7", L"\uE774", L"\uE734", L"\uE945", L"\uE71D"
        };
        static const std::array<const wchar_t*, 8> kColors = {
            L"#2563EB", L"#7C3AED", L"#059669", L"#E11D48", L"#0284C7", L"#D97706", L"#9333EA", L"#64748B"
        };

        TextBlock gLbl; gLbl.Text(L"分类图标");
        StackPanel gRow1, gRow2; gRow1.Orientation(Orientation::Horizontal); gRow1.Spacing(6); gRow2.Orientation(Orientation::Horizontal); gRow2.Spacing(6);
        auto glyphBtns = std::make_shared<std::vector<std::pair<std::wstring, Button>>>();
        auto refreshGlyphs = [glyphBtns, selectedGlyph]()
        {
            for (auto& [g, b] : *glyphBtns)
            {
                bool active = (g == *selectedGlyph);
                b.BorderThickness(active ? Thickness{ 2, 2, 2, 2 } : Thickness{ 1, 1, 1, 1 });
                if (active) { if (auto ac = TryThemeBrush(L"AccentFillColorDefaultBrush")) b.BorderBrush(ac); }
                else { if (auto st = TryThemeBrush(L"CardStrokeColorDefaultBrush")) b.BorderBrush(st); }
            }
        };
        for (size_t i = 0; i < kGlyphs.size(); ++i)
        {
            std::wstring g = kGlyphs[i];
            Button b; b.Width(42); b.Height(36); b.Padding({ 0, 0, 0, 0 });
            FontIcon fi; fi.Glyph(g); fi.FontSize(16); b.Content(fi);
            b.Click([selectedGlyph, g, refreshGlyphs](auto const&, auto const&) { *selectedGlyph = g; refreshGlyphs(); });
            glyphBtns->push_back({ g, b });
            (i < 6 ? gRow1 : gRow2).Children().Append(b);
        }
        refreshGlyphs();

        TextBlock cLbl; cLbl.Text(L"主题色");
        StackPanel cRow; cRow.Orientation(Orientation::Horizontal); cRow.Spacing(8);
        auto colorBtns = std::make_shared<std::vector<std::pair<std::wstring, Button>>>();
        auto refreshColors = [colorBtns, selectedColor]()
        {
            for (auto& [hex, b] : *colorBtns)
            {
                bool active = EqualsIgnoreCase(hex, *selectedColor);
                b.BorderThickness(active ? Thickness{ 3, 3, 3, 3 } : Thickness{ 1, 1, 1, 1 });
            }
        };
        for (const wchar_t* hex : kColors)
        {
            std::wstring h = hex;
            Button b; b.Width(32); b.Height(32); b.Padding({ 0, 0, 0, 0 }); b.CornerRadius({ 16, 16, 16, 16 });
            b.Background(HexToBrush(h));
            b.BorderBrush(SolidColorBrush(Microsoft::UI::Colors::White()));
            b.Click([selectedColor, h, refreshColors](auto const&, auto const&) { *selectedColor = h; refreshColors(); });
            colorBtns->push_back({ h, b });
            cRow.Children().Append(b);
        }
        refreshColors();

        TextBlock errTb; errTb.Foreground(HexToBrush(L"#EF4444")); errTb.Visibility(Visibility::Collapsed);
        sp.Children().Append(nameBox); sp.Children().Append(gLbl); sp.Children().Append(gRow1); sp.Children().Append(gRow2);
        sp.Children().Append(cLbl); sp.Children().Append(cRow); sp.Children().Append(errTb);
        dlg.Content(sp);

        dlg.PrimaryButtonClick([nameBox, errTb](auto const&, ContentDialogButtonClickEventArgs const& e)
        {
            if (Trim(std::wstring(nameBox.Text())).empty())
            {
                e.Cancel(true); errTb.Text(L"请输入分类名称。"); errTb.Visibility(Visibility::Visible);
            }
        });

        auto res = co_await dlg.ShowAsync();
        if (res != ContentDialogResult::Primary) co_return false;

        if (inOutCategory.id.empty()) inOutCategory.id = L"cat_" + NewGuidHex().substr(0, 8);
        inOutCategory.name = Trim(std::wstring(nameBox.Text()));
        inOutCategory.glyph = *selectedGlyph;
        inOutCategory.colorHex = *selectedColor;
        co_return true;
    }

    IAsyncOperation<bool> ShowScanAppsDialogAsync(XamlRoot xamlRoot, ElementTheme theme,
        const std::vector<LauncherAppItem>& existingApps, const std::vector<AppCategory>& categories,
        IconService&, std::vector<ScannedAppCandidate>& outSelected)
    {
        auto dlg = CreateStyledDialog(xamlRoot, theme, 760.0);
        dlg.Title(box_value(L"扫描本机已安装软件"));
        dlg.PrimaryButtonText(L"导入所选软件");
        dlg.IsPrimaryButtonEnabled(false);
        dlg.CloseButtonText(L"取消");

        Grid root; root.Width(660); root.Height(460); root.RowSpacing(10);
        auto addRow = [&](GridLength gl) { RowDefinition r; r.Height(gl); root.RowDefinitions().Append(r); };
        addRow(GridLengthHelper::Auto());
        addRow(GridLengthHelper::Auto());
        addRow(GridLengthHelper::FromValueAndType(1, GridUnitType::Star));
        addRow(GridLengthHelper::Auto());

        TextBlock intro;
        intro.Text(L"自动扫描开始菜单与桌面快捷方式，过滤卸载与说明链接，并智能匹配软件分类。");
        if (auto st = TryThemeStyle(L"CaptionTextBlockStyle")) intro.Style(st);
        if (auto sec = TryThemeBrush(L"TextFillColorSecondaryBrush")) intro.Foreground(sec);
        root.Children().Append(intro);

        Grid filterBar; filterBar.ColumnSpacing(12); Grid::SetRow(filterBar, 1);
        ColumnDefinition fc0; fc0.Width(GridLengthHelper::FromValueAndType(1, GridUnitType::Star));
        ColumnDefinition fc1; fc1.Width(GridLengthHelper::Auto());
        filterBar.ColumnDefinitions().Append(fc0); filterBar.ColumnDefinitions().Append(fc1);
        TextBox filterBox; filterBox.PlaceholderText(L"按软件名称或路径筛选...");
        CheckBox selectAllChk; selectAllChk.Content(box_value(L"全选")); selectAllChk.MinWidth(0); selectAllChk.IsThreeState(true); selectAllChk.IsChecked(false);
        Grid::SetColumn(selectAllChk, 1);
        filterBar.Children().Append(filterBox); filterBar.Children().Append(selectAllChk);
        root.Children().Append(filterBar);

        Border listWrap; Grid::SetRow(listWrap, 2); listWrap.CornerRadius({ 8, 8, 8, 8 }); listWrap.BorderThickness({ 1, 1, 1, 1 });
        if (auto bg = TryThemeBrush(L"CardBackgroundFillColorDefaultBrush")) listWrap.Background(bg);
        if (auto bd = TryThemeBrush(L"CardStrokeColorDefaultBrush")) listWrap.BorderBrush(bd);

        Grid inner;
        ProgressRing ring; ring.IsActive(true); ring.Width(36); ring.Height(36);
        ring.HorizontalAlignment(HorizontalAlignment::Center); ring.VerticalAlignment(VerticalAlignment::Center);
        ScrollViewer sv; sv.Visibility(Visibility::Collapsed); sv.Padding({ 8, 6, 8, 6 });
        StackPanel rowsStack; rowsStack.Spacing(4);
        sv.Content(rowsStack);
        inner.Children().Append(ring); inner.Children().Append(sv);
        listWrap.Child(inner);
        root.Children().Append(listWrap);

        TextBlock summaryTb; Grid::SetRow(summaryTb, 3); summaryTb.Text(L"正在扫描本机软件...");
        if (auto st = TryThemeStyle(L"CaptionTextBlockStyle")) summaryTb.Style(st);
        if (auto sec = TryThemeBrush(L"TextFillColorSecondaryBrush")) summaryTb.Foreground(sec);
        root.Children().Append(summaryTb);
        dlg.Content(root);

        auto candidates = std::make_shared<std::vector<ScannedAppCandidate>>();
        auto suppress = std::make_shared<bool>(false);
        auto rowChecks = std::make_shared<std::vector<std::pair<size_t, CheckBox>>>();

        auto updateSummaryAndHeader = [dlg, candidates, selectAllChk, summaryTb, suppress, filterBox]()
        {
            int total = static_cast<int>(candidates->size());
            int newCnt = 0, selTotal = 0, visTotal = 0, visSel = 0;
            auto q = ToLower(Trim(std::wstring(filterBox.Text())));
            for (const auto& c : *candidates)
            {
                if (!c.alreadyExists) ++newCnt;
                if (c.isSelected) ++selTotal;
                bool match = q.empty() || ContainsIgnoreCase(c.name, q) || ContainsIgnoreCase(c.targetPath, q) || ContainsIgnoreCase(c.suggestedCategoryName, q);
                if (match) { ++visTotal; if (c.isSelected) ++visSel; }
            }
            summaryTb.Text(L"共扫描到 " + std::to_wstring(total) + L" 款桌面软件（其中 " + std::to_wstring(newCnt) + L" 款尚未收录），当前已勾选 " + std::to_wstring(selTotal) + L" 款");
            dlg.PrimaryButtonText(selTotal > 0 ? (L"导入所选软件 (" + std::to_wstring(selTotal) + L")") : L"导入所选软件");
            dlg.IsPrimaryButtonEnabled(selTotal > 0);

            *suppress = true;
            if (visTotal == 0 || visSel == 0) selectAllChk.IsChecked(false);
            else if (visSel == visTotal) selectAllChk.IsChecked(true);
            else selectAllChk.IsChecked(nullptr);
            *suppress = false;
        };

        auto rebuildRows = [candidates, rowsStack, rowChecks, filterBox, suppress, updateSummaryAndHeader]()
        {
            rowsStack.Children().Clear();
            rowChecks->clear();
            auto q = ToLower(Trim(std::wstring(filterBox.Text())));
            for (size_t i = 0; i < candidates->size(); ++i)
            {
                const auto& c = (*candidates)[i];
                if (!q.empty() && !ContainsIgnoreCase(c.name, q) && !ContainsIgnoreCase(c.targetPath, q) && !ContainsIgnoreCase(c.suggestedCategoryName, q))
                    continue;

                Grid row; row.Padding({ 6, 5, 6, 5 }); row.ColumnSpacing(10);
                ColumnDefinition rc0; rc0.Width(GridLengthHelper::Auto());
                ColumnDefinition rc1; rc1.Width(GridLengthHelper::FromValueAndType(1, GridUnitType::Star));
                ColumnDefinition rc2; rc2.Width(GridLengthHelper::Auto());
                row.ColumnDefinitions().Append(rc0); row.ColumnDefinitions().Append(rc1); row.ColumnDefinitions().Append(rc2);

                CheckBox chk; chk.MinWidth(0); chk.VerticalAlignment(VerticalAlignment::Center); chk.IsChecked(c.isSelected);
                chk.Click([candidates, i, chk, suppress, updateSummaryAndHeader](auto const&, auto const&)
                {
                    if (*suppress) return;
                    (*candidates)[i].isSelected = chk.IsChecked() && chk.IsChecked().Value();
                    updateSummaryAndHeader();
                });
                rowChecks->push_back({ i, chk });
                row.Children().Append(chk);

                StackPanel info; info.VerticalAlignment(VerticalAlignment::Center); Grid::SetColumn(info, 1);
                TextBlock nt; nt.Text(c.name + (c.alreadyExists ? L"（已收录）" : L""));
                if (auto st = TryThemeStyle(L"BodyStrongTextBlockStyle")) nt.Style(st);
                TextBlock pt; pt.Text(c.targetPath);
                if (auto st = TryThemeStyle(L"CaptionTextBlockStyle")) pt.Style(st);
                if (auto sec = TryThemeBrush(L"TextFillColorSecondaryBrush")) pt.Foreground(sec);
                pt.TextTrimming(TextTrimming::CharacterEllipsis);
                info.Children().Append(nt); info.Children().Append(pt);
                row.Children().Append(info);

                Border badge; Grid::SetColumn(badge, 2); badge.VerticalAlignment(VerticalAlignment::Center);
                badge.CornerRadius({ 4, 4, 4, 4 }); badge.Padding({ 8, 3, 8, 3 });
                if (auto sb = TryThemeBrush(L"SubtleFillColorSecondaryBrush")) badge.Background(sb);
                TextBlock bt; bt.Text(c.suggestedCategoryName); bt.FontSize(11); badge.Child(bt);
                row.Children().Append(badge);

                rowsStack.Children().Append(row);
            }
            updateSummaryAndHeader();
        };

        selectAllChk.Click([candidates, rowChecks, selectAllChk, suppress, updateSummaryAndHeader](auto const&, auto const&)
        {
            if (*suppress) return;
            bool target = selectAllChk.IsChecked() && selectAllChk.IsChecked().Value();
            *suppress = true;
            for (auto& [idx, chk] : *rowChecks)
            {
                (*candidates)[idx].isSelected = target;
                chk.IsChecked(target);
            }
            *suppress = false;
            updateSummaryAndHeader();
        });

        filterBox.TextChanged([rebuildRows](auto const&, auto const&) { rebuildRows(); });

        auto disp = Microsoft::UI::Dispatching::DispatcherQueue::GetForCurrentThread();
        auto existingCopy = existingApps;
        auto catsCopy = categories;
        std::thread([disp, existingCopy, catsCopy, candidates, ring, sv, rebuildRows]()
        {
            auto scanned = AppScannerService::ScanInstalledApps(existingCopy, catsCopy);
            disp.TryEnqueue([candidates, scanned = std::move(scanned), ring, sv, rebuildRows]() mutable
            {
                *candidates = std::move(scanned);
                ring.IsActive(false); ring.Visibility(Visibility::Collapsed);
                sv.Visibility(Visibility::Visible);
                rebuildRows();
            });
        }).detach();

        auto res = co_await dlg.ShowAsync();
        if (res != ContentDialogResult::Primary) co_return false;
        outSelected.clear();
        for (const auto& c : *candidates) if (c.isSelected) outSelected.push_back(c);
        co_return !outSelected.empty();
    }

    IAsyncOperation<bool> ShowQuickListManageDialogAsync(HWND ownerHwnd, XamlRoot xamlRoot, ElementTheme theme,
        QuickListTargetMode mode, LauncherDataStore& store, IconService& icons, std::function<void()> onStoreMutated)
    {
        bool isDock = (mode == QuickListTargetMode::Dock);
        auto dlg = CreateStyledDialog(xamlRoot, theme, 760.0);
        dlg.Title(box_value(isDock ? L"自定义管理底部 Dock 程序" : L"自定义管理贴边小窗软件"));
        dlg.PrimaryButtonText(L"完成");

        auto& targetIds = isDock ? store.dockAppIds : store.edgeDrawerAppIds;

        Grid root; root.Width(680); root.Height(440); root.ColumnSpacing(16);
        ColumnDefinition c0; c0.Width(GridLengthHelper::FromValueAndType(1, GridUnitType::Star));
        ColumnDefinition c1; c1.Width(GridLengthHelper::FromValueAndType(1, GridUnitType::Star));
        root.ColumnDefinitions().Append(c0); root.ColumnDefinitions().Append(c1);

        // Left: Selected list
        Grid leftPane; leftPane.RowSpacing(8);
        RowDefinition lr0; lr0.Height(GridLengthHelper::Auto());
        RowDefinition lr1; lr1.Height(GridLengthHelper::FromValueAndType(1, GridUnitType::Star));
        leftPane.RowDefinitions().Append(lr0); leftPane.RowDefinitions().Append(lr1);

        Grid leftHeader;
        TextBlock leftTitle; leftTitle.Text(isDock ? L"当前 Dock 顺序" : L"当前小窗软件顺序");
        if (auto st = TryThemeStyle(L"BodyStrongTextBlockStyle")) leftTitle.Style(st);
        leftTitle.VerticalAlignment(VerticalAlignment::Center);
        Button browseAddBtn; browseAddBtn.Content(box_value(L"+ 浏览程序")); browseAddBtn.HorizontalAlignment(HorizontalAlignment::Right);
        leftHeader.Children().Append(leftTitle); leftHeader.Children().Append(browseAddBtn);
        leftPane.Children().Append(leftHeader);

        Border leftBox; Grid::SetRow(leftBox, 1); leftBox.CornerRadius({ 8, 8, 8, 8 }); leftBox.BorderThickness({ 1, 1, 1, 1 });
        if (auto bg = TryThemeBrush(L"CardBackgroundFillColorDefaultBrush")) leftBox.Background(bg);
        if (auto bd = TryThemeBrush(L"CardStrokeColorDefaultBrush")) leftBox.BorderBrush(bd);
        ScrollViewer leftSv; leftSv.Padding({ 8, 8, 8, 8 });
        StackPanel leftStack; leftStack.Spacing(6);
        leftSv.Content(leftStack); leftBox.Child(leftSv);
        leftPane.Children().Append(leftBox);
        root.Children().Append(leftPane);

        // Right: Available library
        Grid rightPane; rightPane.RowSpacing(8); Grid::SetColumn(rightPane, 1);
        RowDefinition rr0; rr0.Height(GridLengthHelper::Auto());
        RowDefinition rr1; rr1.Height(GridLengthHelper::FromValueAndType(1, GridUnitType::Star));
        rightPane.RowDefinitions().Append(rr0); rightPane.RowDefinitions().Append(rr1);

        TextBox searchBox; searchBox.PlaceholderText(L"搜索启动器软件以加入...");
        rightPane.Children().Append(searchBox);

        Border rightBox; Grid::SetRow(rightBox, 1); rightBox.CornerRadius({ 8, 8, 8, 8 }); rightBox.BorderThickness({ 1, 1, 1, 1 });
        if (auto bg = TryThemeBrush(L"CardBackgroundFillColorDefaultBrush")) rightBox.Background(bg);
        if (auto bd = TryThemeBrush(L"CardStrokeColorDefaultBrush")) rightBox.BorderBrush(bd);
        ScrollViewer rightSv; rightSv.Padding({ 8, 8, 8, 8 });
        StackPanel rightStack; rightStack.Spacing(6);
        rightSv.Content(rightStack); rightBox.Child(rightSv);
        rightPane.Children().Append(rightBox);
        root.Children().Append(rightPane);
        dlg.Content(root);

        auto rebuild = std::make_shared<std::function<void()>>();
        *rebuild = [&store, &targetIds, leftStack, rightStack, searchBox, onStoreMutated, rebuild]()
        {
            leftStack.Children().Clear();
            rightStack.Children().Clear();

            std::unordered_map<std::wstring, const AppCategory*> catMap;
            for (const auto& c : store.categories) catMap[ToLower(c.id)] = &c;
            std::unordered_map<std::wstring, const LauncherAppItem*> appMap;
            for (const auto& a : store.apps) appMap[ToLower(a.id)] = &a;

            std::unordered_set<std::wstring> inTarget;
            for (size_t i = 0; i < targetIds.size(); ++i)
            {
                auto low = ToLower(targetIds[i]);
                inTarget.insert(low);
                auto it = appMap.find(low);
                if (it == appMap.end()) continue;
                const auto& app = *it->second;
                std::wstring col = catMap.contains(ToLower(app.categoryId)) ? catMap[ToLower(app.categoryId)]->colorHex : L"#64748B";

                Grid row; row.ColumnSpacing(8); row.Padding({ 6, 4, 6, 4 });
                ColumnDefinition d0; d0.Width(GridLengthHelper::Auto());
                ColumnDefinition d1; d1.Width(GridLengthHelper::FromValueAndType(1, GridUnitType::Star));
                ColumnDefinition d2; d2.Width(GridLengthHelper::Auto());
                row.ColumnDefinitions().Append(d0); row.ColumnDefinitions().Append(d1); row.ColumnDefinitions().Append(d2);

                row.Children().Append(CreateAppIconVisual(app, col, 24, 12, 6));
                TextBlock nm; nm.Text(app.name); nm.VerticalAlignment(VerticalAlignment::Center); nm.TextTrimming(TextTrimming::CharacterEllipsis); Grid::SetColumn(nm, 1);
                row.Children().Append(nm);

                StackPanel ops; ops.Orientation(Orientation::Horizontal); ops.Spacing(2); Grid::SetColumn(ops, 2);
                Button up; up.Width(26); up.Height(26); up.Padding({ 0,0,0,0 }); up.IsEnabled(i > 0); FontIcon ufi; ufi.Glyph(L"\uE74A"); ufi.FontSize(11); up.Content(ufi);
                up.Click([&targetIds, i, onStoreMutated, rebuild](auto const&, auto const&)
                {
                    if (i > 0 && i < targetIds.size()) { std::swap(targetIds[i], targetIds[i - 1]); if (onStoreMutated) onStoreMutated(); (*rebuild)(); }
                });
                Button dn; dn.Width(26); dn.Height(26); dn.Padding({ 0,0,0,0 }); dn.IsEnabled(i + 1 < targetIds.size()); FontIcon dfi; dfi.Glyph(L"\uE74B"); dfi.FontSize(11); dn.Content(dfi);
                dn.Click([&targetIds, i, onStoreMutated, rebuild](auto const&, auto const&)
                {
                    if (i + 1 < targetIds.size()) { std::swap(targetIds[i], targetIds[i + 1]); if (onStoreMutated) onStoreMutated(); (*rebuild)(); }
                });
                Button rm; rm.Width(26); rm.Height(26); rm.Padding({ 0,0,0,0 }); FontIcon rfi; rfi.Glyph(L"\uE74D"); rfi.FontSize(11); rfi.Foreground(HexToBrush(L"#DC2626")); rm.Content(rfi);
                rm.Click([&targetIds, i, onStoreMutated, rebuild](auto const&, auto const&)
                {
                    if (i < targetIds.size()) { targetIds.erase(targetIds.begin() + static_cast<ptrdiff_t>(i)); if (onStoreMutated) onStoreMutated(); (*rebuild)(); }
                });
                ops.Children().Append(up); ops.Children().Append(dn); ops.Children().Append(rm);
                row.Children().Append(ops);
                leftStack.Children().Append(row);
            }

            auto q = ToLower(Trim(std::wstring(searchBox.Text())));
            for (const auto& app : store.apps)
            {
                if (inTarget.contains(ToLower(app.id))) continue;
                if (!q.empty() && !ContainsIgnoreCase(app.name, q) && !ContainsIgnoreCase(app.tags, q)) continue;
                std::wstring col = catMap.contains(ToLower(app.categoryId)) ? catMap[ToLower(app.categoryId)]->colorHex : L"#64748B";

                Grid row; row.ColumnSpacing(8); row.Padding({ 6, 4, 6, 4 });
                ColumnDefinition d0; d0.Width(GridLengthHelper::Auto());
                ColumnDefinition d1; d1.Width(GridLengthHelper::FromValueAndType(1, GridUnitType::Star));
                ColumnDefinition d2; d2.Width(GridLengthHelper::Auto());
                row.ColumnDefinitions().Append(d0); row.ColumnDefinitions().Append(d1); row.ColumnDefinitions().Append(d2);

                row.Children().Append(CreateAppIconVisual(app, col, 24, 12, 6));
                TextBlock nm; nm.Text(app.name); nm.VerticalAlignment(VerticalAlignment::Center); nm.TextTrimming(TextTrimming::CharacterEllipsis); Grid::SetColumn(nm, 1);
                row.Children().Append(nm);
                Button addBtn; addBtn.Content(box_value(L"添加")); addBtn.Padding({ 10, 3, 10, 3 }); Grid::SetColumn(addBtn, 2);
                auto appId = app.id;
                addBtn.Click([&targetIds, appId, onStoreMutated, rebuild](auto const&, auto const&)
                {
                    targetIds.push_back(appId);
                    if (onStoreMutated) onStoreMutated();
                    (*rebuild)();
                });
                row.Children().Append(addBtn);
                rightStack.Children().Append(row);
            }
        };

        browseAddBtn.Click([ownerHwnd, &store, &targetIds, &icons, onStoreMutated, rebuild](auto const&, auto const&)
        {
            if (auto picked = ShowOpenFileDialog(ownerHwnd, L"选择要添加的程序或快捷方式",
                { { L"应用程序与快捷方式", L"*.exe;*.lnk;*.bat;*.cmd" }, { L"所有文件", L"*.*" } }))
            {
                if (auto item = AppScannerService::CreateAppFromPath(*picked, store.categories))
                {
                    item->cachedIconPngPath = icons.GetOrExtractIconPng(item->targetPath, item->customIconPath);
                    auto newId = item->id;
                    store.apps.push_back(std::move(*item));
                    targetIds.push_back(newId);
                    if (onStoreMutated) onStoreMutated();
                    (*rebuild)();
                }
            }
        });

        searchBox.TextChanged([rebuild](auto const&, auto const&) { (*rebuild)(); });
        (*rebuild)();

        co_await dlg.ShowAsync();
        co_return true;
    }
}
