#include "pch.h"
#include "Dock/MacDockRenderer.h"
#include "Helpers/Win32Utils.h"

using namespace Gdiplus;

namespace VexaLauncher::Dock
{
    namespace
    {
        constexpr float kPi = 3.14159265358979323846f;

        RectF InflateRectF(const RectF& r, float dx, float dy)
        {
            return RectF(r.X - dx, r.Y - dy, std::max(0.0f, r.Width + dx * 2.0f), std::max(0.0f, r.Height + dy * 2.0f));
        }
    }

    float DockSlot::GetBounceOffset(float baseSize) const
    {
        if (bounceProgress < 0.0f || bounceProgress >= 1.0f) return 0.0f;
        float wave = std::fabs(std::sin(bounceProgress * kPi * 2.0f));
        float damping = 1.0f - bounceProgress * 0.45f;
        return wave * damping * (baseSize * 0.38f);
    }

    DockCanvasMetrics MacDockRenderer::CalculateCanvasDimensions(
        const std::vector<DockSlot>& slots, const std::wstring& sizePreset, float dpiScale, int maxWorkWidthPx)
    {
        float baseDip = 46.0f;
        if (Helpers::EqualsIgnoreCase(sizePreset, L"Small")) baseDip = 40.0f;
        else if (Helpers::EqualsIgnoreCase(sizePreset, L"Large")) baseDip = 54.0f;

        float basePx = baseDip * dpiScale;
        float gap = 8.0f * dpiScale;
        float padX = 12.0f * dpiScale;
        bool hasApps = std::any_of(slots.begin(), slots.end(), [](const DockSlot& s) { return s.kind == DockSlotKind::App; });
        int dividerCount = hasApps ? 2 : 1;
        float dividerW = 12.0f * dpiScale;

        int n = static_cast<int>(slots.size());
        float restContentW = n * basePx + std::max(0, n - 1) * gap + dividerCount * dividerW;
        float extraWaveW = basePx * 2.2f;
        float sideShadow = 24.0f * dpiScale;
        int desiredW = static_cast<int>(std::ceil(restContentW + padX * 2.0f + extraWaveW + sideShadow * 2.0f));
        int canvasW = std::min(std::max(desiredW, static_cast<int>(220.0f * dpiScale)), std::max(260, maxWorkWidthPx - 16));

        float topHeadroom = basePx * 1.68f + 46.0f * dpiScale;
        float shelfBottomPad = 14.0f * dpiScale;
        float bottomShadow = 12.0f * dpiScale;
        int canvasH = static_cast<int>(std::ceil(topHeadroom + basePx + shelfBottomPad + bottomShadow));
        return { basePx, canvasW, canvasH };
    }

    bool MacDockRenderer::ShouldInsertDividerBefore(const std::vector<DockSlot>& slots, size_t index, bool hasApps)
    {
        if (index == 0) return false;
        if (slots[index - 1].kind == DockSlotKind::Home) return true;
        if (hasApps && slots[index].kind == DockSlotKind::Manage) return true;
        return false;
    }

    void MacDockRenderer::BuildRoundedRectPath(GraphicsPath& path, const RectF& r, float radius)
    {
        float d = std::min(radius * 2.0f, std::min(r.Width, r.Height));
        if (d <= 0.5f) { path.AddRectangle(r); return; }
        path.AddArc(r.X, r.Y, d, d, 180.0f, 90.0f);
        path.AddArc(r.GetRight() - d, r.Y, d, d, 270.0f, 90.0f);
        path.AddArc(r.GetRight() - d, r.GetBottom() - d, d, d, 0.0f, 90.0f);
        path.AddArc(r.X, r.GetBottom() - d, d, d, 90.0f, 90.0f);
        path.CloseFigure();
    }

    void MacDockRenderer::RenderFrameInto(
        Bitmap& targetBitmap, std::vector<DockSlot>& slots, int canvasW, int canvasH,
        float baseSize, float dpiScale, bool isDark, bool hasHardwareBlur,
        int hoveredIndex, float hoverSpotX, float tooltipAlpha, float slideDownPx,
        RectF& outShelfRect, float& outCornerRadius)
    {
        Graphics g(&targetBitmap);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
        g.SetCompositingQuality(CompositingQualityHighQuality);
        g.SetPixelOffsetMode(PixelOffsetModeHighQuality);
        g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
        g.Clear(Color(0, 0, 0, 0));

        float gap = 8.0f * dpiScale;
        float padX = 12.0f * dpiScale;
        float padTop = 8.0f * dpiScale;
        float padBottom = 10.0f * dpiScale;
        float dividerW = 12.0f * dpiScale;
        float bottomMargin = 10.0f * dpiScale;

        bool hasApps = std::any_of(slots.begin(), slots.end(), [](const DockSlot& s) { return s.kind == DockSlotKind::App; });
        int dividerCount = hasApps ? 2 : 1;
        int n = static_cast<int>(slots.size());

        float restContentW = n * baseSize + std::max(0, n - 1) * gap + dividerCount * dividerW;
        float restCursorX = (canvasW - restContentW) * 0.5f;
        for (size_t i = 0; i < slots.size(); ++i)
        {
            if (i > 0) restCursorX += gap;
            if (ShouldInsertDividerBefore(slots, i, hasApps)) restCursorX += dividerW;
            slots[i].baseCenterX = restCursorX + baseSize * 0.5f;
            restCursorX += baseSize;
        }

        float totalScaled = 0.0f;
        for (const auto& s : slots) totalScaled += baseSize * s.scale;
        float dynamicContentW = totalScaled + std::max(0, n - 1) * gap + dividerCount * dividerW;
        float pillW = std::min(dynamicContentW + padX * 2.0f, canvasW - 12.0f * dpiScale);
        float pillH = baseSize + padTop + padBottom;
        float pillX = (canvasW - pillW) * 0.5f;
        float pillY = canvasH - bottomMargin - pillH + slideDownPx;
        outShelfRect = RectF(pillX, pillY, pillW, pillH);
        outCornerRadius = std::min(21.0f * dpiScale, pillH * 0.34f);

        DrawLiquidGlassPill(g, outShelfRect, outCornerRadius, isDark, hasHardwareBlur, hoveredIndex >= 0 ? hoverSpotX : -1.0f, tooltipAlpha, dpiScale);

        float iconBaselineY = pillY + pillH - padBottom;
        float cursorX = (canvasW - dynamicContentW) * 0.5f;

        for (size_t i = 0; i < slots.size(); ++i)
        {
            if (i > 0) cursorX += gap;
            if (ShouldInsertDividerBefore(slots, i, hasApps))
            {
                DrawDivider(g, cursorX + dividerW * 0.5f, pillY + padTop + 5.0f * dpiScale, pillH - padTop - padBottom - 10.0f * dpiScale, isDark, dpiScale);
                cursorX += dividerW;
            }

            auto& slot = slots[i];
            float iconSize = baseSize * slot.scale;
            float bounce = slot.GetBounceOffset(baseSize);
            float pressOffset = slot.isPressed ? 2.5f * dpiScale : 0.0f;
            float iconX = cursorX;
            float iconY = iconBaselineY - iconSize - bounce + pressOffset;

            RectF iconRect(iconX, iconY, iconSize, iconSize);
            slot.hitRect = RectF(iconX - gap * 0.45f, iconY - 4.0f * dpiScale, iconSize + gap * 0.9f, iconSize + padBottom + 4.0f * dpiScale);
            DrawSlotIcon(g, slot, iconRect, isDark, dpiScale);

            if (slot.kind == DockSlotKind::App && slot.hasLaunchCount)
            {
                float dotSize = 3.6f * dpiScale;
                float dotX = iconX + (iconSize - dotSize) * 0.5f;
                float dotY = pillY + pillH - dotSize - 3.2f * dpiScale;
                SolidBrush dotBrush(isDark ? Color(205, 245, 248, 255) : Color(175, 20, 28, 42));
                g.FillEllipse(&dotBrush, dotX, dotY, dotSize, dotSize);
            }
            cursorX += iconSize;
        }

        if (hoveredIndex >= 0 && hoveredIndex < static_cast<int>(slots.size()) && tooltipAlpha > 0.02f)
        {
            const auto& h = slots[hoveredIndex];
            DrawTooltipBubble(g, h.label, h.hitRect.X + h.hitRect.Width * 0.5f, h.hitRect.Y - 6.0f * dpiScale, canvasW, isDark, tooltipAlpha, dpiScale);
        }
    }

    void MacDockRenderer::DrawLiquidGlassPill(Graphics& g, const RectF& rect, float radius,
        bool isDark, bool hasHardwareBlur, float hoverSpotX, float hoverAlpha, float dpiScale)
    {
        GraphicsPath pillPath;
        BuildRoundedRectPath(pillPath, rect, radius);

        // 1. Soft floating ambient drop shadow strictly OUTSIDE the pill
        auto saved = g.Save();
        g.SetClip(&pillPath, CombineModeExclude);
        for (int layer = 4; layer >= 1; --layer)
        {
            float expand = layer * 2.0f * dpiScale;
            float offsetY = layer * 2.2f * dpiScale;
            RectF shadowRect(rect.X - expand * 0.3f, rect.Y + offsetY, rect.Width + expand * 0.6f, rect.Height);
            GraphicsPath shadowPath;
            BuildRoundedRectPath(shadowPath, shadowRect, radius + expand * 0.25f);
            BYTE a = static_cast<BYTE>((isDark ? 32 : 20) / layer);
            SolidBrush sb(Color(a, 0, 0, 0));
            g.FillPath(&sb, &shadowPath);
        }
        g.Restore(saved);

        // 2. Crystal Liquid Glass body wash + feathered optical refraction bezel
        auto bodyState = g.Save();
        g.SetClip(&pillPath);

        Color topG, midG, botG;
        if (hasHardwareBlur)
        {
            topG = isDark ? Color(30, 255, 255, 255) : Color(72, 255, 255, 255);
            midG = isDark ? Color(14, 225, 238, 255) : Color(32, 245, 248, 255);
            botG = isDark ? Color(34, 10, 14, 24) : Color(38, 210, 222, 242);
        }
        else
        {
            topG = isDark ? Color(150, 48, 54, 68) : Color(190, 250, 252, 255);
            midG = isDark ? Color(136, 26, 30, 42) : Color(172, 238, 244, 252);
            botG = isDark ? Color(168, 16, 20, 30) : Color(196, 220, 230, 246);
        }

        LinearGradientBrush bodyBrush(rect, topG, botG, LinearGradientModeVertical);
        Color bodyCols[3] = { topG, midG, botG };
        REAL bodyPos[3] = { 0.0f, 0.48f, 1.0f };
        bodyBrush.SetInterpolationColors(bodyCols, bodyPos, 3);
        g.FillPath(&bodyBrush, &pillPath);

        for (int i = 1; i <= 3; ++i)
        {
            float inset = i * 1.4f * dpiScale;
            RectF bevelRect = InflateRectF(rect, -inset, -inset);
            GraphicsPath bevelPath;
            BuildRoundedRectPath(bevelPath, bevelRect, std::max(4.0f, radius - inset));
            BYTE a = static_cast<BYTE>((isDark ? 24 : 52) / i);
            Pen bevelPen(Color(a, 255, 255, 255), 1.6f * dpiScale);
            g.DrawPath(&bevelPen, &bevelPath);
        }

        if (hoverSpotX >= rect.X && hoverSpotX <= rect.GetRight() && hoverAlpha > 0.02f)
        {
            float spotW = rect.Height * 1.8f;
            RectF spotRect(hoverSpotX - spotW * 0.5f, rect.Y - rect.Height * 0.1f, spotW, rect.Height * 1.2f);
            GraphicsPath spotPath;
            spotPath.AddEllipse(spotRect);
            PathGradientBrush pgb(&spotPath);
            pgb.SetCenterColor(Color(static_cast<BYTE>(hoverAlpha * (isDark ? 36 : 64)), 235, 245, 255));
            Color surr[1] = { Color(0, 235, 245, 255) };
            int count = 1;
            pgb.SetSurroundColors(surr, &count);
            g.FillPath(&pgb, &spotPath);
        }
        g.Restore(bodyState);

        // 3. Delicate macOS 26 specular Fresnel rim + outer contrast hairline
        RectF rimRect = InflateRectF(rect, -0.6f * dpiScale, -0.6f * dpiScale);
        GraphicsPath rimPath;
        BuildRoundedRectPath(rimPath, rimRect, std::max(4.0f, radius - 0.6f * dpiScale));
        LinearGradientBrush rimBrush(rimRect, Color::White, Color::White, LinearGradientModeVertical);
        Color rimCols[3] = {
            isDark ? Color(108, 255, 255, 255) : Color(200, 255, 255, 255),
            isDark ? Color(26, 220, 236, 255) : Color(75, 230, 240, 255),
            isDark ? Color(62, 235, 245, 255) : Color(145, 255, 255, 255)
        };
        REAL rimPos[3] = { 0.0f, 0.52f, 1.0f };
        rimBrush.SetInterpolationColors(rimCols, rimPos, 3);
        Pen rimPen(&rimBrush, std::max(0.9f, 1.0f * dpiScale));
        g.DrawPath(&rimPen, &rimPath);

        Pen outerPen(Color(static_cast<BYTE>(isDark ? 56 : 32), 0, 0, 0), std::max(0.75f, 0.8f * dpiScale));
        g.DrawPath(&outerPen, &pillPath);
    }

    void MacDockRenderer::DrawDivider(Graphics& g, float x, float y, float height, bool isDark, float dpiScale)
    {
        if (height <= 4.0f) return;
        Pen pen(isDark ? Color(62, 255, 255, 255) : Color(52, 15, 23, 42), std::max(1.0f, 1.1f * dpiScale));
        g.DrawLine(&pen, x, y, x, y + height);
    }

    void MacDockRenderer::DrawSlotIcon(Graphics& g, const DockSlot& slot, const RectF& rect, bool isDark, float dpiScale)
    {
        if (slot.kind == DockSlotKind::Home) { DrawHomeIcon(g, rect); return; }
        if (slot.kind == DockSlotKind::Manage) { DrawManageIcon(g, rect, isDark, dpiScale); return; }
        if (slot.iconBitmap) { g.DrawImage(slot.iconBitmap, rect); return; }
        DrawFallbackAppIcon(g, rect, slot.label, slot.categoryColorHex);
    }

    void MacDockRenderer::DrawHomeIcon(Graphics& g, const RectF& rect)
    {
        GraphicsPath path;
        BuildRoundedRectPath(path, rect, rect.Width * 0.24f);
        LinearGradientBrush grad(rect, Color(255, 66, 148, 255), Color(255, 29, 78, 216), LinearGradientModeForwardDiagonal);
        g.FillPath(&grad, &path);
        Pen rim(Color(95, 255, 255, 255), 1.1f);
        g.DrawPath(&rim, &path);

        float w = rect.Width, h = rect.Height;
        PointF pts[6] = {
            { rect.X + w * 0.56f, rect.Y + h * 0.18f },
            { rect.X + w * 0.28f, rect.Y + h * 0.55f },
            { rect.X + w * 0.49f, rect.Y + h * 0.55f },
            { rect.X + w * 0.43f, rect.Y + h * 0.83f },
            { rect.X + w * 0.72f, rect.Y + h * 0.45f },
            { rect.X + w * 0.51f, rect.Y + h * 0.45f }
        };
        SolidBrush white(Color(255, 255, 255, 255));
        g.FillPolygon(&white, pts, 6);
    }

    void MacDockRenderer::DrawManageIcon(Graphics& g, const RectF& rect, bool isDark, float dpiScale)
    {
        GraphicsPath path;
        BuildRoundedRectPath(path, rect, rect.Width * 0.23f);
        Color c1 = isDark ? Color(52, 255, 255, 255) : Color(145, 255, 255, 255);
        Color c2 = isDark ? Color(24, 255, 255, 255) : Color(95, 232, 240, 252);
        LinearGradientBrush grad(rect, c1, c2, LinearGradientModeVertical);
        g.FillPath(&grad, &path);
        Pen rim(Color(static_cast<BYTE>(isDark ? 72 : 165), 255, 255, 255), 1.0f);
        g.DrawPath(&rim, &path);

        float cx = rect.X + rect.Width * 0.5f;
        float cy = rect.Y + rect.Height * 0.5f;
        float arm = rect.Width * 0.20f;
        Pen plusPen(isDark ? Color(230, 255, 255, 255) : Color(210, 30, 41, 59), std::max(1.8f, 2.0f * dpiScale));
        plusPen.SetStartCap(LineCapRound);
        plusPen.SetEndCap(LineCapRound);
        g.DrawLine(&plusPen, cx - arm, cy, cx + arm, cy);
        g.DrawLine(&plusPen, cx, cy - arm, cx, cy + arm);
    }

    void MacDockRenderer::DrawFallbackAppIcon(Graphics& g, const RectF& rect, const std::wstring& label, const std::wstring& colorHex)
    {
        Color baseC = Helpers::ParseGdiplusColor(colorHex, Color(255, 59, 130, 246));
        Color lightC(255, static_cast<BYTE>(std::min(255, baseC.GetR() + 36)),
            static_cast<BYTE>(std::min(255, baseC.GetG() + 36)),
            static_cast<BYTE>(std::min(255, baseC.GetB() + 36)));
        GraphicsPath path;
        BuildRoundedRectPath(path, rect, rect.Width * 0.24f);
        LinearGradientBrush grad(rect, lightC, baseC, LinearGradientModeForwardDiagonal);
        g.FillPath(&grad, &path);

        std::wstring initial = L"?";
        auto trimmed = Helpers::Trim(label);
        if (!trimmed.empty()) initial = std::wstring(1, towupper(trimmed[0]));

        FontFamily fam(L"Microsoft YaHei UI");
        Font font(&fam, std::max(10.0f, rect.Height * 0.42f), FontStyleBold, UnitPixel);
        StringFormat sf;
        sf.SetAlignment(StringAlignmentCenter);
        sf.SetLineAlignment(StringAlignmentCenter);
        SolidBrush white(Color(255, 255, 255, 255));
        g.DrawString(initial.c_str(), -1, &font, rect, &sf, &white);
    }

    void MacDockRenderer::DrawTooltipBubble(Graphics& g, const std::wstring& text, float anchorCenterX, float anchorBottomY,
        int canvasW, bool isDark, float opacity, float dpiScale)
    {
        if (text.empty()) return;

        FontFamily fam(L"Microsoft YaHei UI");
        Font font(&fam, 12.5f * dpiScale, FontStyleRegular, UnitPixel);
        RectF measured;
        g.MeasureString(text.c_str(), -1, &font, PointF(0, 0), &measured);

        float padX = 11.0f * dpiScale;
        float padY = 5.0f * dpiScale;
        float bubbleW = measured.Width + padX * 2.0f;
        float bubbleH = measured.Height + padY * 2.0f;
        float arrowH = 6.0f * dpiScale;
        float bubbleY = std::max(3.0f * dpiScale, anchorBottomY - bubbleH - arrowH);
        float bubbleX = std::clamp(anchorCenterX - bubbleW * 0.5f, 6.0f * dpiScale, std::max(6.0f * dpiScale, canvasW - bubbleW - 6.0f * dpiScale));
        RectF bubbleRect(bubbleX, bubbleY, bubbleW, bubbleH);

        BYTE aBg = static_cast<BYTE>(std::clamp(opacity * (isDark ? 236.0f : 244.0f), 0.0f, 255.0f));
        BYTE aBorder = static_cast<BYTE>(std::clamp(opacity * (isDark ? 82.0f : 60.0f), 0.0f, 255.0f));
        BYTE aText = static_cast<BYTE>(std::clamp(opacity * 255.0f, 0.0f, 255.0f));

        SolidBrush bgBrush(isDark ? Color(aBg, 30, 32, 40) : Color(aBg, 250, 251, 255));
        Pen borderPen(isDark ? Color(aBorder, 255, 255, 255) : Color(aBorder, 15, 23, 42), std::max(0.9f, 0.9f * dpiScale));

        GraphicsPath path;
        BuildRoundedRectPath(path, bubbleRect, bubbleH * 0.5f);
        g.FillPath(&bgBrush, &path);
        g.DrawPath(&borderPen, &path);

        float tipX = std::clamp(anchorCenterX, bubbleX + 10.0f * dpiScale, bubbleRect.GetRight() - 10.0f * dpiScale);
        PointF tri[3] = {
            { tipX - 5.5f * dpiScale, bubbleRect.GetBottom() - 0.5f },
            { tipX + 5.5f * dpiScale, bubbleRect.GetBottom() - 0.5f },
            { tipX, bubbleRect.GetBottom() + arrowH }
        };
        g.FillPolygon(&bgBrush, tri, 3);

        SolidBrush txtBrush(isDark ? Color(aText, 248, 250, 252) : Color(aText, 15, 23, 42));
        StringFormat sf;
        sf.SetAlignment(StringAlignmentCenter);
        sf.SetLineAlignment(StringAlignmentCenter);
        g.DrawString(text.c_str(), -1, &font, bubbleRect, &sf, &txtBrush);
    }
}
