#include "pch.h"
#include "UI/UiHelpers.h"
#include "Helpers/Win32Utils.h"

using namespace winrt;
using namespace winrt::Windows::Foundation;
using namespace winrt::Microsoft::UI::Xaml;
using namespace winrt::Microsoft::UI::Xaml::Controls;
using namespace winrt::Microsoft::UI::Xaml::Input;
using namespace winrt::Microsoft::UI::Xaml::Media;
using namespace winrt::Microsoft::UI::Xaml::Media::Imaging;
using namespace winrt::Microsoft::UI::Xaml::Shapes;
using namespace VexaLauncher::Models;
using namespace VexaLauncher::Helpers;

namespace VexaLauncher::UI
{
    namespace
    {
        std::wstring BuildTooltip(const LauncherAppItem& app)
        {
            std::wstring tip = app.name;
            if (!app.description.empty()) tip += L"\n" + app.description;
            if (!app.targetPath.empty()) tip += L"\n" + app.targetPath;
            return tip;
        }

        std::wstring BuildSubtitle(const LauncherAppItem& app)
        {
            if (!app.description.empty()) return app.description;
            std::filesystem::path p(app.targetPath);
            auto fn = p.filename().wstring();
            return fn.empty() ? app.targetPath : fn;
        }

        void ApplyStyle(const FrameworkElement& el, const wchar_t* key)
        {
            if (auto st = TryThemeStyle(key)) el.Style(st);
        }

        void AttachHoverHighlight(const Border& card)
        {
            card.PointerEntered([](IInspectable const& s, auto const&)
            {
                if (auto b = s.try_as<Border>())
                {
                    if (auto br = TryThemeBrush(L"CardBackgroundFillColorSecondaryBrush")) b.Background(br);
                    if (auto st = TryThemeBrush(L"AccentFillColorDefaultBrush")) b.BorderBrush(st);
                }
            });
            card.PointerExited([](IInspectable const& s, auto const&)
            {
                if (auto b = s.try_as<Border>())
                {
                    if (auto br = TryThemeBrush(L"CardBackgroundFillColorDefaultBrush")) b.Background(br);
                    if (auto st = TryThemeBrush(L"CardStrokeColorDefaultBrush")) b.BorderBrush(st);
                }
            });
        }
    }

    Brush TryThemeBrush(const wchar_t* resourceKey)
    {
        auto res = Application::Current().Resources();
        if (res.HasKey(box_value(resourceKey)))
            return res.Lookup(box_value(resourceKey)).try_as<Brush>();
        return nullptr;
    }

    Style TryThemeStyle(const wchar_t* resourceKey)
    {
        auto res = Application::Current().Resources();
        if (res.HasKey(box_value(resourceKey)))
            return res.Lookup(box_value(resourceKey)).try_as<Style>();
        return nullptr;
    }

    SolidColorBrush HexToBrush(const std::wstring& hex, uint8_t alpha)
    {
        auto c = ParseHexColor(hex, { 255, 59, 130, 246 });
        c.A = alpha;
        return SolidColorBrush(c);
    }

    Grid CreateAppIconVisual(const LauncherAppItem& app, const std::wstring& categoryColorHex,
        double size, double fallbackFontSize, double cornerRadius)
    {
        Grid box;
        box.Width(size);
        box.Height(size);
        box.VerticalAlignment(VerticalAlignment::Center);
        box.HorizontalAlignment(HorizontalAlignment::Center);

        std::error_code ec;
        if (!app.cachedIconPngPath.empty() && std::filesystem::exists(app.cachedIconPngPath, ec))
        {
            try
            {
                BitmapImage bmp;
                bmp.DecodePixelWidth(64);
                bmp.UriSource(Windows::Foundation::Uri(app.cachedIconPngPath));
                Image img;
                img.Source(bmp);
                img.Stretch(Stretch::Uniform);
                box.Children().Append(img);
                return box;
            }
            catch (...) {}
        }

        Border fb;
        fb.CornerRadius(CornerRadius{ cornerRadius, cornerRadius, cornerRadius, cornerRadius });
        fb.Background(HexToBrush(categoryColorHex, 38));
        FontIcon fi;
        fi.Glyph(app.fallbackGlyph.empty() ? L"\uE737" : app.fallbackGlyph);
        fi.FontSize(fallbackFontSize);
        fi.Foreground(HexToBrush(categoryColorHex, 255));
        fi.HorizontalAlignment(HorizontalAlignment::Center);
        fi.VerticalAlignment(VerticalAlignment::Center);
        fb.Child(fi);
        box.Children().Append(fb);
        return box;
    }

    Border CreateAppCard(const LauncherAppItem& app, const std::wstring& categoryName,
        const std::wstring& categoryColorHex, const AppCardCallbacks& cb)
    {
        Border card;
        card.Width(188);
        card.Height(134);
        card.CornerRadius({ 10, 10, 10, 10 });
        card.Padding({ 12, 10, 12, 10 });
        card.BorderThickness({ 1, 1, 1, 1 });
        if (auto bg = TryThemeBrush(L"CardBackgroundFillColorDefaultBrush")) card.Background(bg);
        if (auto bd = TryThemeBrush(L"CardStrokeColorDefaultBrush")) card.BorderBrush(bd);
        ToolTipService::SetToolTip(card, box_value(BuildTooltip(app)));
        AttachHoverHighlight(card);

        Grid root;
        root.RowSpacing(8);
        RowDefinition r0; r0.Height(GridLengthHelper::Auto());
        RowDefinition r1; r1.Height(GridLengthHelper::FromValueAndType(1, GridUnitType::Star));
        RowDefinition r2; r2.Height(GridLengthHelper::Auto());
        root.RowDefinitions().Append(r0);
        root.RowDefinitions().Append(r1);
        root.RowDefinitions().Append(r2);

        // Top row: Icon + Pin & More
        Grid top;
        ColumnDefinition c0; c0.Width(GridLengthHelper::Auto());
        ColumnDefinition c1; c1.Width(GridLengthHelper::FromValueAndType(1, GridUnitType::Star));
        ColumnDefinition c2; c2.Width(GridLengthHelper::Auto());
        top.ColumnDefinitions().Append(c0);
        top.ColumnDefinitions().Append(c1);
        top.ColumnDefinitions().Append(c2);

        Border iconWrap;
        iconWrap.Width(44);
        iconWrap.Height(44);
        iconWrap.CornerRadius({ 10, 10, 10, 10 });
        iconWrap.Padding({ 5, 5, 5, 5 });
        if (auto sb = TryThemeBrush(L"SubtleFillColorSecondaryBrush")) iconWrap.Background(sb);
        iconWrap.Child(CreateAppIconVisual(app, categoryColorHex, 34, 20, 8));
        top.Children().Append(iconWrap);

        StackPanel btns;
        btns.Orientation(Orientation::Horizontal);
        btns.Spacing(2);
        btns.VerticalAlignment(VerticalAlignment::Top);
        Grid::SetColumn(btns, 2);

        auto appId = app.id;
        Button pinBtn;
        pinBtn.Width(28); pinBtn.Height(28); pinBtn.Padding({ 0, 0, 0, 0 });
        pinBtn.Background(SolidColorBrush(Microsoft::UI::Colors::Transparent()));
        pinBtn.BorderThickness({ 0, 0, 0, 0 });
        ToolTipService::SetToolTip(pinBtn, box_value(app.isPinned ? L"取消固定常用" : L"固定到常用软件"));
        FontIcon pinIcon;
        pinIcon.Glyph(app.isPinned ? L"\uE735" : L"\uE734");
        pinIcon.FontSize(13);
        if (app.isPinned) pinIcon.Foreground(HexToBrush(L"#F59E0B"));
        else if (auto sec = TryThemeBrush(L"TextFillColorSecondaryBrush")) pinIcon.Foreground(sec);
        pinBtn.Content(pinIcon);
        pinBtn.Click([onPin = cb.onTogglePin, appId](auto const&, RoutedEventArgs const&) { if (onPin) onPin(appId); });
        btns.Children().Append(pinBtn);

        Button moreBtn;
        moreBtn.Width(28); moreBtn.Height(28); moreBtn.Padding({ 0, 0, 0, 0 });
        moreBtn.Background(SolidColorBrush(Microsoft::UI::Colors::Transparent()));
        moreBtn.BorderThickness({ 0, 0, 0, 0 });
        ToolTipService::SetToolTip(moreBtn, box_value(L"更多操作"));
        FontIcon moreIcon; moreIcon.Glyph(L"\uE712"); moreIcon.FontSize(13);
        if (auto sec = TryThemeBrush(L"TextFillColorSecondaryBrush")) moreIcon.Foreground(sec);
        moreBtn.Content(moreIcon);
        moreBtn.Click([onMenu = cb.onContextMenu, appId](IInspectable const& s, RoutedEventArgs const&)
        {
            if (onMenu) if (auto fe = s.try_as<FrameworkElement>()) onMenu(appId, fe);
        });
        btns.Children().Append(moreBtn);
        top.Children().Append(btns);
        root.Children().Append(top);

        // Middle: Name + Subtitle
        StackPanel mid;
        mid.Spacing(2);
        mid.VerticalAlignment(VerticalAlignment::Center);
        Grid::SetRow(mid, 1);

        StackPanel titleRow;
        titleRow.Orientation(Orientation::Horizontal);
        titleRow.Spacing(5);
        TextBlock nameTb;
        nameTb.Text(app.name);
        ApplyStyle(nameTb, L"BodyStrongTextBlockStyle");
        nameTb.TextTrimming(TextTrimming::CharacterEllipsis);
        nameTb.MaxLines(1);
        titleRow.Children().Append(nameTb);
        if (app.runAsAdmin)
        {
            FontIcon shield; shield.Glyph(L"\uEA18"); shield.FontSize(11);
            shield.Foreground(HexToBrush(L"#D97706")); shield.VerticalAlignment(VerticalAlignment::Center);
            ToolTipService::SetToolTip(shield, box_value(L"默认以管理员身份运行"));
            titleRow.Children().Append(shield);
        }
        mid.Children().Append(titleRow);

        TextBlock subTb;
        subTb.Text(BuildSubtitle(app));
        ApplyStyle(subTb, L"CaptionTextBlockStyle");
        if (auto sec = TryThemeBrush(L"TextFillColorSecondaryBrush")) subTb.Foreground(sec);
        subTb.TextTrimming(TextTrimming::CharacterEllipsis);
        subTb.MaxLines(1);
        mid.Children().Append(subTb);
        root.Children().Append(mid);

        // Footer: Category Pill & Launch Count
        Grid footer;
        Grid::SetRow(footer, 2);
        Border catPill;
        catPill.HorizontalAlignment(HorizontalAlignment::Left);
        catPill.CornerRadius({ 4, 4, 4, 4 });
        catPill.Padding({ 6, 2, 6, 2 });
        catPill.Background(HexToBrush(categoryColorHex, 36));
        StackPanel catRow; catRow.Orientation(Orientation::Horizontal); catRow.Spacing(5);
        Shapes::Ellipse dot; dot.Width(6); dot.Height(6); dot.Fill(HexToBrush(categoryColorHex)); dot.VerticalAlignment(VerticalAlignment::Center);
        TextBlock catTb; catTb.Text(categoryName); catTb.FontSize(11);
        catRow.Children().Append(dot); catRow.Children().Append(catTb);
        catPill.Child(catRow);
        footer.Children().Append(catPill);

        if (app.launchCount > 0)
        {
            TextBlock cnt;
            cnt.HorizontalAlignment(HorizontalAlignment::Right);
            cnt.VerticalAlignment(VerticalAlignment::Center);
            cnt.Text(std::to_wstring(app.launchCount) + L" 次");
            cnt.FontSize(11);
            if (auto ter = TryThemeBrush(L"TextFillColorTertiaryBrush")) cnt.Foreground(ter);
            footer.Children().Append(cnt);
        }
        root.Children().Append(footer);
        card.Child(root);

        if (cb.singleClickLaunch)
        {
            card.Tapped([onLaunch = cb.onLaunch, appId, pinBtn, moreBtn](auto const&, TappedRoutedEventArgs const& e)
            {
                auto src = e.OriginalSource().try_as<DependencyObject>();
                while (src)
                {
                    if (src == pinBtn || src == moreBtn) return;
                    src = VisualTreeHelper::GetParent(src);
                }
                if (onLaunch) onLaunch(appId);
            });
        }
        else
        {
            card.DoubleTapped([onLaunch = cb.onLaunch, appId](auto const&, auto const&) { if (onLaunch) onLaunch(appId); });
        }
        card.RightTapped([onMenu = cb.onContextMenu, appId](IInspectable const& s, RightTappedRoutedEventArgs const& e)
        {
            e.Handled(true);
            if (onMenu) if (auto fe = s.try_as<FrameworkElement>()) onMenu(appId, fe);
        });
        return card;
    }

    Border CreateCompactTile(const LauncherAppItem& app, const std::wstring& categoryColorHex, const AppCardCallbacks& cb)
    {
        Border tile;
        tile.Width(122); tile.Height(106);
        tile.CornerRadius({ 10, 10, 10, 10 });
        tile.Padding({ 8, 10, 8, 10 });
        tile.BorderThickness({ 1, 1, 1, 1 });
        if (auto bg = TryThemeBrush(L"CardBackgroundFillColorDefaultBrush")) tile.Background(bg);
        if (auto bd = TryThemeBrush(L"CardStrokeColorDefaultBrush")) tile.BorderBrush(bd);
        ToolTipService::SetToolTip(tile, box_value(BuildTooltip(app)));
        AttachHoverHighlight(tile);

        Grid g;
        if (app.isPinned)
        {
            FontIcon star; star.Glyph(L"\uE735"); star.FontSize(10); star.Foreground(HexToBrush(L"#F59E0B"));
            star.HorizontalAlignment(HorizontalAlignment::Right); star.VerticalAlignment(VerticalAlignment::Top);
            g.Children().Append(star);
        }
        StackPanel sp; sp.VerticalAlignment(VerticalAlignment::Center); sp.HorizontalAlignment(HorizontalAlignment::Center); sp.Spacing(8);
        sp.Children().Append(CreateAppIconVisual(app, categoryColorHex, 40, 18, 8));

        TextBlock tb; tb.Text(app.name); ApplyStyle(tb, L"CaptionTextBlockStyle");
        tb.FontWeight(Windows::UI::Text::FontWeights::SemiBold());
        tb.TextAlignment(TextAlignment::Center); tb.TextTrimming(TextTrimming::CharacterEllipsis);
        tb.MaxLines(2); tb.Width(104);
        sp.Children().Append(tb);
        g.Children().Append(sp);
        tile.Child(g);

        auto appId = app.id;
        if (cb.singleClickLaunch) tile.Tapped([fn = cb.onLaunch, appId](auto const&, auto const&) { if (fn) fn(appId); });
        else tile.DoubleTapped([fn = cb.onLaunch, appId](auto const&, auto const&) { if (fn) fn(appId); });
        tile.RightTapped([fn = cb.onContextMenu, appId](IInspectable const& s, RightTappedRoutedEventArgs const& e)
        {
            e.Handled(true);
            if (fn) if (auto fe = s.try_as<FrameworkElement>()) fn(appId, fe);
        });
        return tile;
    }

    Border CreateListRow(const LauncherAppItem& app, const std::wstring& categoryName,
        const std::wstring& categoryColorHex, const AppCardCallbacks& cb)
    {
        Border row;
        row.CornerRadius({ 8, 8, 8, 8 }); row.Padding({ 12, 8, 12, 8 }); row.BorderThickness({ 1, 1, 1, 1 });
        if (auto bg = TryThemeBrush(L"CardBackgroundFillColorDefaultBrush")) row.Background(bg);
        if (auto bd = TryThemeBrush(L"CardStrokeColorDefaultBrush")) row.BorderBrush(bd);
        ToolTipService::SetToolTip(row, box_value(BuildTooltip(app)));
        AttachHoverHighlight(row);

        Grid g; g.ColumnSpacing(12);
        auto addCol = [&](GridLength gl) { ColumnDefinition c; c.Width(gl); g.ColumnDefinitions().Append(c); };
        addCol(GridLengthHelper::FromPixels(36));
        addCol(GridLengthHelper::FromValueAndType(1, GridUnitType::Star));
        addCol(GridLengthHelper::Auto());
        addCol(GridLengthHelper::FromPixels(72));
        addCol(GridLengthHelper::FromPixels(86));
        addCol(GridLengthHelper::Auto());

        auto icon = CreateAppIconVisual(app, categoryColorHex, 34, 15, 6);
        g.Children().Append(icon);

        StackPanel txt; txt.VerticalAlignment(VerticalAlignment::Center); txt.Spacing(2); Grid::SetColumn(txt, 1);
        TextBlock n; n.Text(app.name); ApplyStyle(n, L"BodyStrongTextBlockStyle"); n.TextTrimming(TextTrimming::CharacterEllipsis);
        TextBlock s; s.Text(BuildSubtitle(app)); ApplyStyle(s, L"CaptionTextBlockStyle");
        if (auto sec = TryThemeBrush(L"TextFillColorSecondaryBrush")) s.Foreground(sec);
        s.TextTrimming(TextTrimming::CharacterEllipsis);
        txt.Children().Append(n); txt.Children().Append(s);
        g.Children().Append(txt);

        Border pill; pill.CornerRadius({ 4, 4, 4, 4 }); pill.Padding({ 8, 3, 8, 3 }); pill.VerticalAlignment(VerticalAlignment::Center);
        pill.Background(HexToBrush(categoryColorHex, 36)); Grid::SetColumn(pill, 2);
        TextBlock ct; ct.Text(categoryName); ct.FontSize(11); pill.Child(ct);
        g.Children().Append(pill);

        TextBlock cnt; cnt.VerticalAlignment(VerticalAlignment::Center); cnt.HorizontalAlignment(HorizontalAlignment::Right);
        cnt.Text(app.launchCount > 0 ? (std::to_wstring(app.launchCount) + L" 次") : L"—");
        ApplyStyle(cnt, L"CaptionTextBlockStyle");
        if (auto sec = TryThemeBrush(L"TextFillColorSecondaryBrush")) cnt.Foreground(sec);
        Grid::SetColumn(cnt, 3); g.Children().Append(cnt);

        TextBlock last; last.VerticalAlignment(VerticalAlignment::Center); last.HorizontalAlignment(HorizontalAlignment::Right);
        last.Text(FormatRelativeTime(app.lastLaunchedUnix)); ApplyStyle(last, L"CaptionTextBlockStyle");
        if (auto ter = TryThemeBrush(L"TextFillColorTertiaryBrush")) last.Foreground(ter);
        Grid::SetColumn(last, 4); g.Children().Append(last);

        StackPanel acts; acts.Orientation(Orientation::Horizontal); acts.Spacing(4); acts.VerticalAlignment(VerticalAlignment::Center);
        Grid::SetColumn(acts, 5);
        auto appId = app.id;
        Button pinBtn; pinBtn.Width(30); pinBtn.Height(30); pinBtn.Padding({ 0, 0, 0, 0 });
        pinBtn.Background(SolidColorBrush(Microsoft::UI::Colors::Transparent())); pinBtn.BorderThickness({ 0, 0, 0, 0 });
        FontIcon pi; pi.Glyph(app.isPinned ? L"\uE735" : L"\uE734"); pi.FontSize(13);
        if (app.isPinned) pi.Foreground(HexToBrush(L"#F59E0B"));
        pinBtn.Content(pi);
        pinBtn.Click([fn = cb.onTogglePin, appId](auto const&, auto const&) { if (fn) fn(appId); });
        acts.Children().Append(pinBtn);

        Button moreBtn; moreBtn.Width(30); moreBtn.Height(30); moreBtn.Padding({ 0, 0, 0, 0 });
        moreBtn.Background(SolidColorBrush(Microsoft::UI::Colors::Transparent())); moreBtn.BorderThickness({ 0, 0, 0, 0 });
        FontIcon mi; mi.Glyph(L"\uE712"); mi.FontSize(13); moreBtn.Content(mi);
        moreBtn.Click([fn = cb.onContextMenu, appId](IInspectable const& src, auto const&)
        {
            if (fn) if (auto fe = src.try_as<FrameworkElement>()) fn(appId, fe);
        });
        acts.Children().Append(moreBtn);
        g.Children().Append(acts);
        row.Child(g);

        if (cb.singleClickLaunch)
        {
            row.Tapped([fn = cb.onLaunch, appId, pinBtn, moreBtn](auto const&, TappedRoutedEventArgs const& e)
            {
                auto src = e.OriginalSource().try_as<DependencyObject>();
                while (src) { if (src == pinBtn || src == moreBtn) return; src = VisualTreeHelper::GetParent(src); }
                if (fn) fn(appId);
            });
        }
        else row.DoubleTapped([fn = cb.onLaunch, appId](auto const&, auto const&) { if (fn) fn(appId); });
        row.RightTapped([fn = cb.onContextMenu, appId](IInspectable const& src, RightTappedRoutedEventArgs const& e)
        {
            e.Handled(true);
            if (fn) if (auto fe = src.try_as<FrameworkElement>()) fn(appId, fe);
        });
        return row;
    }

    Border CreateRecentPill(const LauncherAppItem& app, const std::wstring& categoryColorHex, const AppCardCallbacks& cb)
    {
        Border pill;
        pill.CornerRadius({ 8, 8, 8, 8 }); pill.Padding({ 10, 8, 10, 8 }); pill.MinWidth(170); pill.BorderThickness({ 1, 1, 1, 1 });
        if (auto bg = TryThemeBrush(L"CardBackgroundFillColorDefaultBrush")) pill.Background(bg);
        if (auto bd = TryThemeBrush(L"CardStrokeColorDefaultBrush")) pill.BorderBrush(bd);
        AttachHoverHighlight(pill);

        StackPanel sp; sp.Orientation(Orientation::Horizontal); sp.Spacing(10);
        sp.Children().Append(CreateAppIconVisual(app, categoryColorHex, 28, 15, 6));
        StackPanel txt; txt.VerticalAlignment(VerticalAlignment::Center);
        TextBlock n; n.Text(app.name); ApplyStyle(n, L"BodyStrongTextBlockStyle"); n.MaxWidth(130); n.TextTrimming(TextTrimming::CharacterEllipsis);
        TextBlock t; t.Text(FormatRelativeTime(app.lastLaunchedUnix)); ApplyStyle(t, L"CaptionTextBlockStyle");
        if (auto sec = TryThemeBrush(L"TextFillColorSecondaryBrush")) t.Foreground(sec);
        txt.Children().Append(n); txt.Children().Append(t);
        sp.Children().Append(txt);
        pill.Child(sp);

        auto appId = app.id;
        pill.Tapped([fn = cb.onLaunch, appId](auto const&, auto const&) { if (fn) fn(appId); });
        pill.RightTapped([fn = cb.onContextMenu, appId](IInspectable const& s, RightTappedRoutedEventArgs const& e)
        {
            e.Handled(true);
            if (fn) if (auto fe = s.try_as<FrameworkElement>()) fn(appId, fe);
        });
        return pill;
    }
}
