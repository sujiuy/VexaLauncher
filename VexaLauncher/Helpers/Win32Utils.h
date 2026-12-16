#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>
#include <windows.h>
#include <gdiplus.h>
#include <winrt/Windows.UI.h>

namespace VexaLauncher::Helpers
{
    struct ShortcutInfo
    {
        std::wstring targetPath;
        std::wstring arguments;
        std::wstring workingDirectory;
        std::wstring description;
        std::wstring iconLocation;
        int iconIndex = 0;
    };

    struct LaunchResult
    {
        bool success = false;
        std::wstring message;
    };

    std::wstring Utf8ToWide(const std::string& utf8);
    std::string WideToUtf8(const std::wstring& wide);
    std::wstring ToLower(std::wstring s);
    std::wstring Trim(std::wstring s);
    std::wstring TrimQuotes(std::wstring s);
    bool EqualsIgnoreCase(const std::wstring& a, const std::wstring& b);
    bool ContainsIgnoreCase(const std::wstring& haystack, const std::wstring& needle);
    std::wstring ExpandEnvVars(const std::wstring& input);
    std::wstring NewGuidHex();
    int64_t NowUnixSeconds();
    std::wstring FormatUnixIso(int64_t unixSec);
    int64_t ParseIsoToUnix(const std::wstring& iso);
    std::wstring FormatRelativeTime(int64_t unixSec);

    winrt::Windows::UI::Color ParseHexColor(const std::wstring& hex, winrt::Windows::UI::Color fallback);
    Gdiplus::Color ParseGdiplusColor(const std::wstring& hex, Gdiplus::Color fallback);

    std::wstring GetAppBaseDirectory();
    std::wstring GetLocalAppDataDirectory();
    std::wstring GetKnownFolderPath(REFKNOWNFOLDERID folderId);

    bool IsShellOrWebUri(const std::wstring& target);
    std::wstring ResolveExecutablePath(const std::wstring& commandOrPath);
    std::optional<ShortcutInfo> ResolveShortcut(const std::wstring& lnkPath);

    LaunchResult LaunchApp(const std::wstring& targetPath, const std::wstring& args, const std::wstring& workDir, bool runAsAdmin);
    LaunchResult OpenFileLocation(const std::wstring& targetPath);
    void OpenFolderInExplorer(const std::wstring& folderPath);
    void CopyTextToClipboard(const std::wstring& text);

    std::optional<std::wstring> ShowOpenFileDialog(HWND owner, const std::wstring& title, const std::vector<std::pair<std::wstring, std::wstring>>& filters);
    std::optional<std::wstring> ShowSaveFileDialog(HWND owner, const std::wstring& title, const std::wstring& defaultName, const std::wstring& defaultExt, const std::vector<std::pair<std::wstring, std::wstring>>& filters);
    std::vector<std::wstring> ExtractDroppedFiles(HDROP hDrop);

    RECT GetPrimaryWorkArea();
    float GetWindowDpiScale(HWND hwnd);
    uint64_t Fnv1a64(const std::wstring& s);
}
