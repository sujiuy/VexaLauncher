#include "pch.h"
#include "App.xaml.h"
#include "MainWindow.xaml.h"
#include "Helpers/Win32Utils.h"
#include "Services/StartupService.h"

using namespace winrt;
using namespace Microsoft::UI::Xaml;

namespace winrt::VexaLauncher::implementation
{
    namespace
    {
        constexpr const wchar_t* kSingleInstanceMutexName = L"Local\\VexaLauncher_SingleInstance_Mutex_v1";
        constexpr const wchar_t* kActivateInstanceMsgName = L"VexaLauncher_ActivateExistingInstance";

        void NotifyExistingInstance()
        {
            UINT activateMsg = RegisterWindowMessageW(kActivateInstanceMsgName);
            if (activateMsg == 0) return;

            HWND existing = FindWindowW(L"WinUIDesktopWin32WindowClass", L"Vexa Launcher");
            if (existing)
            {
                DWORD pid = 0;
                GetWindowThreadProcessId(existing, &pid);
                if (pid != 0) AllowSetForegroundWindow(pid);
                PostMessageW(existing, activateMsg, 0, 0);
            }
            else
            {
                AllowSetForegroundWindow(ASFW_ANY);
                PostMessageW(HWND_BROADCAST, activateMsg, 0, 0);
            }
        }
    }

    App::App()
    {
        // If deployed with a separate runtime\ subfolder, register it for any late dynamic LoadLibrary calls.
        auto rtDir = std::filesystem::path(::VexaLauncher::Helpers::GetAppBaseDirectory()) / L"runtime";
        std::error_code ec;
        if (std::filesystem::is_directory(rtDir, ec))
        {
            SetDllDirectoryW(rtDir.c_str());
        }

        Gdiplus::GdiplusStartupInput input;
        Gdiplus::GdiplusStartup(&m_gdiplusToken, &input, nullptr);
    }

    App::~App()
    {
        if (m_gdiplusToken != 0)
        {
            Gdiplus::GdiplusShutdown(m_gdiplusToken);
            m_gdiplusToken = 0;
        }
        if (m_singleInstanceMutex != nullptr)
        {
            ReleaseMutex(m_singleInstanceMutex);
            CloseHandle(m_singleInstanceMutex);
            m_singleInstanceMutex = nullptr;
        }
    }

    void App::OnLaunched(LaunchActivatedEventArgs const&)
    {
        bool launchedFromBoot = false;
        int argc = 0;
        if (LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc))
        {
            for (int i = 1; i < argc; ++i)
            {
                if (_wcsicmp(argv[i], ::VexaLauncher::Services::StartupService::AutoStartArg) == 0)
                {
                    launchedFromBoot = true;
                    break;
                }
            }
            LocalFree(argv);
        }

        m_singleInstanceMutex = CreateMutexW(nullptr, TRUE, kSingleInstanceMutexName);
        if (m_singleInstanceMutex != nullptr && GetLastError() == ERROR_ALREADY_EXISTS)
        {
            CloseHandle(m_singleInstanceMutex);
            m_singleInstanceMutex = nullptr;
            if (!launchedFromBoot) NotifyExistingInstance();
            ExitProcess(0);
        }

        auto win = make<MainWindow>(launchedFromBoot);
        m_window = win;
        if (!launchedFromBoot)
        {
            m_window.Activate();
        }
    }
}
