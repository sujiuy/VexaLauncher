#pragma once
#include <string>

namespace VexaLauncher::Services
{
    class StartupService
    {
    public:
        static inline constexpr const wchar_t* AutoStartArg = L"--autostart";

        static std::wstring ResolveStartupExecutablePath();
        static bool IsEnabled();
        static bool SetEnabled(bool enable, std::wstring& errorOut);
        static void RefreshPathIfEnabled();

    private:
        static void ClearStartupApprovedOverride();
    };
}
