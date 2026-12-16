#pragma once
#include "App.xaml.g.h"

namespace winrt::VexaLauncher::implementation
{
    struct App : AppT<App>
    {
        App();
        ~App();

        void OnLaunched(Microsoft::UI::Xaml::LaunchActivatedEventArgs const& args);

    private:
        HANDLE m_singleInstanceMutex{ nullptr };
        ULONG_PTR m_gdiplusToken{ 0 };
        winrt::Microsoft::UI::Xaml::Window m_window{ nullptr };
    };
}
