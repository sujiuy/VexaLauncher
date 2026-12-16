#include "pch.h"
#include "Services/StartupService.h"
#include "Helpers/Win32Utils.h"

namespace fs = std::filesystem;

namespace VexaLauncher::Services
{
    namespace
    {
        constexpr const wchar_t* RunKeyPath = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
        constexpr const wchar_t* ApprovedKeyPath = L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\StartupApproved\\Run";
        constexpr const wchar_t* ValueName = L"VexaLauncher";
    }

    std::wstring StartupService::ResolveStartupExecutablePath()
    {
        std::wstring buf(32768, L'\0');
        DWORD len = GetModuleFileNameW(nullptr, buf.data(), static_cast<DWORD>(buf.size()));
        buf.resize(len);
        return buf;
    }

    bool StartupService::IsEnabled()
    {
        HKEY key = nullptr;
        if (RegOpenKeyExW(HKEY_CURRENT_USER, RunKeyPath, 0, KEY_READ, &key) != ERROR_SUCCESS) return false;
        DWORD type = 0, size = 0;
        bool exists = (RegQueryValueExW(key, ValueName, nullptr, &type, nullptr, &size) == ERROR_SUCCESS && size > sizeof(wchar_t));
        RegCloseKey(key);
        if (!exists) return false;

        HKEY approved = nullptr;
        if (RegOpenKeyExW(HKEY_CURRENT_USER, ApprovedKeyPath, 0, KEY_READ, &approved) == ERROR_SUCCESS)
        {
            BYTE data[32]{};
            DWORD cb = sizeof(data), at = 0;
            if (RegQueryValueExW(approved, ValueName, nullptr, &at, data, &cb) == ERROR_SUCCESS && cb > 0 && (data[0] & 1) == 1)
            {
                RegCloseKey(approved);
                return false;
            }
            RegCloseKey(approved);
        }
        return true;
    }

    bool StartupService::SetEnabled(bool enable, std::wstring& errorOut)
    {
        errorOut.clear();
        HKEY key = nullptr;
        LONG rc = RegCreateKeyExW(HKEY_CURRENT_USER, RunKeyPath, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &key, nullptr);
        if (rc != ERROR_SUCCESS || !key)
        {
            errorOut = L"无法打开当前用户注册表启动项。";
            return false;
        }

        if (enable)
        {
            std::wstring cmd = L"\"" + ResolveStartupExecutablePath() + L"\" " + AutoStartArg;
            rc = RegSetValueExW(key, ValueName, 0, REG_SZ,
                reinterpret_cast<const BYTE*>(cmd.c_str()),
                static_cast<DWORD>((cmd.size() + 1) * sizeof(wchar_t)));
            RegCloseKey(key);
            if (rc != ERROR_SUCCESS)
            {
                errorOut = L"写入开机启动项失败（错误码：" + std::to_wstring(rc) + L"）。";
                return false;
            }
            ClearStartupApprovedOverride();
            return true;
        }

        RegDeleteValueW(key, ValueName);
        RegCloseKey(key);
        ClearStartupApprovedOverride();
        return true;
    }

    void StartupService::RefreshPathIfEnabled()
    {
        if (!IsEnabled()) return;
        std::wstring ignored;
        SetEnabled(true, ignored);
    }

    void StartupService::ClearStartupApprovedOverride()
    {
        HKEY approved = nullptr;
        if (RegOpenKeyExW(HKEY_CURRENT_USER, ApprovedKeyPath, 0, KEY_SET_VALUE, &approved) == ERROR_SUCCESS && approved)
        {
            RegDeleteValueW(approved, ValueName);
            RegCloseKey(approved);
        }
    }
}
