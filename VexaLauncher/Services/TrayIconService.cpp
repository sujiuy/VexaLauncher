#include "pch.h"
#include "Services/TrayIconService.h"
#include "Helpers/Win32Utils.h"

namespace fs = std::filesystem;

namespace VexaLauncher::Services
{
    namespace
    {
        constexpr UINT TrayIconId = 1001;
        constexpr UINT WmTrayCallback = WM_APP + 101;
        constexpr UINT CmdShowHideMain = 1;
        constexpr UINT CmdToggleDock = 2;
        constexpr UINT CmdManageDock = 3;
        constexpr UINT CmdOpenSettings = 4;
        constexpr UINT CmdToggleEdgeDrawer = 5;
        constexpr UINT CmdExit = 99;
    }

    TrayIconService::TrayIconService(WindowMessageHook& hook) : m_hook(hook)
    {
        m_taskbarCreatedMsg = RegisterWindowMessageW(L"TaskbarCreated");
        m_hIcon = LoadTrayIconHandle();
        m_hookToken = m_hook.AddHandler([this](UINT m, WPARAM w, LPARAM l) { return HandleMessage(m, w, l); });
    }

    TrayIconService::~TrayIconService()
    {
        m_hook.RemoveHandler(m_hookToken);
        Hide();
        if (m_hIcon) { DestroyIcon(m_hIcon); m_hIcon = nullptr; }
    }

    void TrayIconService::SetVisible(bool visible)
    {
        if (visible) Show();
        else Hide();
    }

    void TrayIconService::Show()
    {
        if (m_isVisible || !m_hook.Hwnd()) return;
        auto data = BuildNotifyData();
        m_isVisible = Shell_NotifyIconW(NIM_ADD, &data) != FALSE;
    }

    void TrayIconService::Hide()
    {
        if (!m_isVisible || !m_hook.Hwnd()) return;
        auto data = BuildNotifyData();
        Shell_NotifyIconW(NIM_DELETE, &data);
        m_isVisible = false;
    }

    NOTIFYICONDATAW TrayIconService::BuildNotifyData() const
    {
        NOTIFYICONDATAW d{};
        d.cbSize = sizeof(d);
        d.hWnd = m_hook.Hwnd();
        d.uID = TrayIconId;
        d.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
        d.uCallbackMessage = WmTrayCallback;
        d.hIcon = m_hIcon;
        wcsncpy_s(d.szTip, L"Vexa Launcher · Windows 软件启动器", _TRUNCATE);
        return d;
    }

    HICON TrayIconService::LoadTrayIconHandle()
    {
        int cx = std::max(16, GetSystemMetrics(SM_CXSMICON));
        int cy = std::max(16, GetSystemMetrics(SM_CYSMICON));
        return static_cast<HICON>(LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(1), IMAGE_ICON, cx, cy, 0));
    }

    bool TrayIconService::HandleMessage(UINT msg, WPARAM, LPARAM lParam)
    {
        if (m_taskbarCreatedMsg != 0 && msg == m_taskbarCreatedMsg && m_isVisible)
        {
            m_isVisible = false;
            Show();
            return false;
        }
        if (msg == WmTrayCallback)
        {
            UINT ev = static_cast<UINT>(LOWORD(lParam));
            if (ev == WM_LBUTTONUP || ev == WM_LBUTTONDBLCLK)
            {
                if (OnToggleMainWindow) OnToggleMainWindow();
                return true;
            }
            if (ev == WM_RBUTTONUP)
            {
                ShowContextMenu();
                return true;
            }
        }
        return false;
    }

    void TrayIconService::ShowContextMenu()
    {
        HMENU menu = CreatePopupMenu();
        if (!menu) return;

        bool mainVis = IsMainWindowVisibleProvider ? IsMainWindowVisibleProvider() : true;
        bool dockVis = IsDockVisibleProvider ? IsDockVisibleProvider() : false;
        bool edgeVis = IsEdgeDrawerVisibleProvider ? IsEdgeDrawerVisibleProvider() : false;

        AppendMenuW(menu, MF_STRING, CmdShowHideMain, mainVis ? L"隐藏主窗口" : L"显示主窗口");
        SetMenuDefaultItem(menu, CmdShowHideMain, FALSE);
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(menu, MF_STRING | (dockVis ? MF_CHECKED : 0), CmdToggleDock, L"显示底部 Dock");
        AppendMenuW(menu, MF_STRING | (edgeVis ? MF_CHECKED : 0), CmdToggleEdgeDrawer, L"显示贴边快捷小窗");
        AppendMenuW(menu, MF_STRING, CmdManageDock, L"自定义 Dock 程序...");
        AppendMenuW(menu, MF_STRING, CmdOpenSettings, L"打开设置");
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(menu, MF_STRING, CmdExit, L"退出 Vexa Launcher");

        POINT pt{};
        GetCursorPos(&pt);
        SetForegroundWindow(m_hook.Hwnd());
        UINT cmd = TrackPopupMenuEx(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_BOTTOMALIGN, pt.x, pt.y, m_hook.Hwnd(), nullptr);
        PostMessageW(m_hook.Hwnd(), WM_NULL, 0, 0);
        DestroyMenu(menu);

        switch (cmd)
        {
        case CmdShowHideMain: if (OnToggleMainWindow) OnToggleMainWindow(); break;
        case CmdToggleDock: if (OnToggleDock) OnToggleDock(); break;
        case CmdToggleEdgeDrawer: if (OnToggleEdgeDrawer) OnToggleEdgeDrawer(); break;
        case CmdManageDock:
            if (OnShowMainWindow) OnShowMainWindow();
            if (OnManageDock) OnManageDock();
            break;
        case CmdOpenSettings:
            if (OnShowMainWindow) OnShowMainWindow();
            if (OnOpenSettings) OnOpenSettings();
            break;
        case CmdExit: if (OnExit) OnExit(); break;
        default: break;
        }
    }
}
