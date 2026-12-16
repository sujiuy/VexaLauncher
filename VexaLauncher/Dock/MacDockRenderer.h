#pragma once
#include <memory>
#include <string>
#include <vector>
#include <gdiplus.h>

namespace VexaLauncher::Dock
{
    enum class DockSlotKind
    {
        Home,
        App,
        Manage
    };

    struct DockSlot
    {
        DockSlotKind kind{ DockSlotKind::App };
        std::wstring appId;
        std::wstring label;
        std::wstring categoryColorHex;
        bool hasLaunchCount{ false };
        Gdiplus::Bitmap* iconBitmap{ nullptr }; // non-owning cached bitmap
        float scale{ 1.0f };
        float bounceProgress{ -1.0f };
        bool isPressed{ false };
        Gdiplus::RectF hitRect{};
        float baseCenterX{ 0.0f };

        float GetBounceOffset(float baseSize) const;
    };

    struct DockCanvasMetrics
    {
        float baseSize{ 46.0f };
        int canvasW{ 360 };
        int canvasH{ 160 };
    };

    class MacDockRenderer
    {
    public:
        static constexpr float MaxMagnification = 1.52f;

        static DockCanvasMetrics CalculateCanvasDimensions(
            const std::vector<DockSlot>& slots,
            const std::wstring& sizePreset,
            float dpiScale,
            int maxWorkWidthPx);

        static void RenderFrameInto(
            Gdiplus::Bitmap& targetBitmap,
            std::vector<DockSlot>& slots,
            int canvasW,
            int canvasH,
            float baseSize,
            float dpiScale,
            bool isDark,
            bool hasHardwareBlur,
            int hoveredIndex,
            float hoverSpotX,
            float tooltipAlpha,
            float slideDownPx,
            Gdiplus::RectF& outShelfRect,
            float& outCornerRadius);

    private:
        static bool ShouldInsertDividerBefore(const std::vector<DockSlot>& slots, size_t index, bool hasApps);
        static void BuildRoundedRectPath(Gdiplus::GraphicsPath& path, const Gdiplus::RectF& r, float radius);
        static void DrawLiquidGlassPill(Gdiplus::Graphics& g, const Gdiplus::RectF& rect, float radius,
            bool isDark, bool hasHardwareBlur, float hoverSpotX, float hoverAlpha, float dpiScale);
        static void DrawDivider(Gdiplus::Graphics& g, float x, float y, float height, bool isDark, float dpiScale);
        static void DrawSlotIcon(Gdiplus::Graphics& g, const DockSlot& slot, const Gdiplus::RectF& rect, bool isDark, float dpiScale);
        static void DrawHomeIcon(Gdiplus::Graphics& g, const Gdiplus::RectF& rect);
        static void DrawManageIcon(Gdiplus::Graphics& g, const Gdiplus::RectF& rect, bool isDark, float dpiScale);
        static void DrawFallbackAppIcon(Gdiplus::Graphics& g, const Gdiplus::RectF& rect, const std::wstring& label, const std::wstring& colorHex);
        static void DrawTooltipBubble(Gdiplus::Graphics& g, const std::wstring& text, float anchorCenterX, float anchorBottomY,
            int canvasW, bool isDark, float opacity, float dpiScale);
    };
}
