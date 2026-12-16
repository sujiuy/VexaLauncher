#pragma once
#include <functional>
#include <windows.h>
#include "Services/WindowMessageHook.h"

namespace VexaLauncher::Services
{
    class TrayIconService
    {
    public:
        explicit TrayIconService(WindowMessageHook& hook);
        ~TrayIconService();

        std::function<bool()> IsMainWindowVisibleProvider;
        std::function<bool()> IsDockVisibleProvider;
        std::function<bool()> IsEdgeDrawerVisibleProvider;

        std::function<void()> OnToggleMainWindow;
        std::function<void()> OnShowMainWindow;
        std::function<void()> OnToggleDock;
        std::function<void()> OnManageDock;
        std::function<void()> OnToggleEdgeDrawer;
        std::function<void()> OnOpenSettings;
        std::function<void()> OnExit;

        void SetVisible(bool visible);
        bool IsVisible() const { return m_isVisible; }

    private:
        void Show();
        void Hide();
        NOTIFYICONDATAW BuildNotifyData() const;
        static HICON LoadTrayIconHandle();
        bool HandleMessage(UINT msg, WPARAM wParam, LPARAM lParam);
        void ShowContextMenu();

        WindowMessageHook& m_hook;
        int m_hookToken{ 0 };
        UINT m_taskbarCreatedMsg{ 0 };
        HICON m_hIcon{ nullptr };
        bool m_isVisible{ false };
    };
}
