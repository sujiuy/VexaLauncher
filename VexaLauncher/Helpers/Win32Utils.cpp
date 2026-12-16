#include "pch.h"
#include "Helpers/Win32Utils.h"
#include <shlwapi.h>

namespace fs = std::filesystem;

namespace VexaLauncher::Helpers
{
    std::wstring Utf8ToWide(const std::string& utf8)
    {
        if (utf8.empty()) return {};
        int len = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
        if (len <= 0) return {};
        std::wstring out(len, L'\0');
        MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), out.data(), len);
        return out;
    }

    std::string WideToUtf8(const std::wstring& wide)
    {
        if (wide.empty()) return {};
        int len = WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()), nullptr, 0, nullptr, nullptr);
        if (len <= 0) return {};
        std::string out(len, '\0');
        WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()), out.data(), len, nullptr, nullptr);
        return out;
    }

    std::wstring ToLower(std::wstring s)
    {
        if (!s.empty()) CharLowerBuffW(s.data(), static_cast<DWORD>(s.size()));
        return s;
    }

    std::wstring Trim(std::wstring s)
    {
        auto isSpace = [](wchar_t ch) { return ch == L' ' || ch == L'\t' || ch == L'\r' || ch == L'\n'; };
        while (!s.empty() && isSpace(s.front())) s.erase(s.begin());
        while (!s.empty() && isSpace(s.back())) s.pop_back();
        return s;
    }

    std::wstring TrimQuotes(std::wstring s)
    {
        s = Trim(std::move(s));
        while (s.size() >= 2 && s.front() == L'"' && s.back() == L'"')
        {
            s = s.substr(1, s.size() - 2);
            s = Trim(std::move(s));
        }
        return s;
    }

    bool EqualsIgnoreCase(const std::wstring& a, const std::wstring& b)
    {
        return a.size() == b.size() && _wcsicmp(a.c_str(), b.c_str()) == 0;
    }

    bool ContainsIgnoreCase(const std::wstring& haystack, const std::wstring& needle)
    {
        if (needle.empty()) return true;
        return ToLower(haystack).find(ToLower(needle)) != std::wstring::npos;
    }

    std::wstring ExpandEnvVars(const std::wstring& input)
    {
        if (input.find(L'%') == std::wstring::npos) return input;
        DWORD needed = ExpandEnvironmentStringsW(input.c_str(), nullptr, 0);
        if (needed == 0) return input;
        std::wstring out(needed, L'\0');
        DWORD written = ExpandEnvironmentStringsW(input.c_str(), out.data(), needed);
        if (written > 0 && written <= needed) out.resize(written - 1);
        return out;
    }

    std::wstring NewGuidHex()
    {
        GUID g{};
        CoCreateGuid(&g);
        wchar_t buf[40]{};
        swprintf_s(buf, L"%08x%04x%04x%02x%02x%02x%02x%02x%02x%02x%02x",
            g.Data1, g.Data2, g.Data3,
            g.Data4[0], g.Data4[1], g.Data4[2], g.Data4[3],
            g.Data4[4], g.Data4[5], g.Data4[6], g.Data4[7]);
        return buf;
    }

    int64_t NowUnixSeconds()
    {
        using namespace std::chrono;
        return duration_cast<seconds>(system_clock::now().time_since_epoch()).count();
    }

    std::wstring FormatUnixIso(int64_t unixSec)
    {
        if (unixSec <= 0) return {};
        std::time_t tt = static_cast<std::time_t>(unixSec);
        std::tm utc{};
        gmtime_s(&utc, &tt);
        wchar_t buf[40]{};
        swprintf_s(buf, L"%04d-%02d-%02dT%02d:%02d:%02dZ",
            utc.tm_year + 1900, utc.tm_mon + 1, utc.tm_mday,
            utc.tm_hour, utc.tm_min, utc.tm_sec);
        return buf;
    }

    int64_t ParseIsoToUnix(const std::wstring& iso)
    {
        if (iso.size() < 19) return 0;
        int y = 0, mo = 0, d = 0, h = 0, mi = 0, s = 0;
        if (swscanf_s(iso.c_str(), L"%d-%d-%dT%d:%d:%d", &y, &mo, &d, &h, &mi, &s) != 6) return 0;
        std::tm tmVal{};
        tmVal.tm_year = y - 1900;
        tmVal.tm_mon = mo - 1;
        tmVal.tm_mday = d;
        tmVal.tm_hour = h;
        tmVal.tm_min = mi;
        tmVal.tm_sec = s;
        return static_cast<int64_t>(_mkgmtime(&tmVal));
    }

    std::wstring FormatRelativeTime(int64_t unixSec)
    {
        if (unixSec <= 0) return L"从未启动";
        auto diff = NowUnixSeconds() - unixSec;
        if (diff < 60) return L"刚刚";
        if (diff < 3600) return std::to_wstring(diff / 60) + L" 分钟前";
        if (diff < 86400) return std::to_wstring(diff / 3600) + L" 小时前";
        if (diff < 86400 * 30) return std::to_wstring(diff / 86400) + L" 天前";
        std::time_t tt = static_cast<std::time_t>(unixSec);
        std::tm loc{};
        localtime_s(&loc, &tt);
        wchar_t buf[32]{};
        swprintf_s(buf, L"%04d/%02d/%02d", loc.tm_year + 1900, loc.tm_mon + 1, loc.tm_mday);
        return buf;
    }

    winrt::Windows::UI::Color ParseHexColor(const std::wstring& hex, winrt::Windows::UI::Color fallback)
    {
        std::wstring s = Trim(hex);
        if (!s.empty() && s[0] == L'#') s.erase(0, 1);
        if (s.size() != 6 && s.size() != 8) return fallback;
        try
        {
            uint32_t v = std::stoul(s, nullptr, 16);
            if (s.size() == 6)
                return { 255, static_cast<uint8_t>((v >> 16) & 0xFF), static_cast<uint8_t>((v >> 8) & 0xFF), static_cast<uint8_t>(v & 0xFF) };
            return { static_cast<uint8_t>((v >> 24) & 0xFF), static_cast<uint8_t>((v >> 16) & 0xFF), static_cast<uint8_t>((v >> 8) & 0xFF), static_cast<uint8_t>(v & 0xFF) };
        }
        catch (...) { return fallback; }
    }

    Gdiplus::Color ParseGdiplusColor(const std::wstring& hex, Gdiplus::Color fallback)
    {
        auto c = ParseHexColor(hex, { fallback.GetA(), fallback.GetR(), fallback.GetG(), fallback.GetB() });
        return Gdiplus::Color(c.A, c.R, c.G, c.B);
    }

    std::wstring GetAppBaseDirectory()
    {
        std::wstring buf(32768, L'\0');
        DWORD len = GetModuleFileNameW(nullptr, buf.data(), static_cast<DWORD>(buf.size()));
        buf.resize(len);
        auto pos = buf.find_last_of(L"\\/");
        return pos == std::wstring::npos ? L"." : buf.substr(0, pos);
    }

    std::wstring GetKnownFolderPath(REFKNOWNFOLDERID folderId)
    {
        PWSTR p = nullptr;
        std::wstring out;
        if (SUCCEEDED(SHGetKnownFolderPath(folderId, 0, nullptr, &p)) && p)
        {
            out = p;
            CoTaskMemFree(p);
        }
        return out;
    }

    std::wstring GetLocalAppDataDirectory()
    {
        return GetKnownFolderPath(FOLDERID_LocalAppData);
    }

    bool IsShellOrWebUri(const std::wstring& target)
    {
        auto t = ToLower(Trim(target));
        return t.starts_with(L"http://") || t.starts_with(L"https://")
            || t.starts_with(L"ms-settings:") || t.starts_with(L"shell:")
            || t.starts_with(L"mailto:") || t.starts_with(L"microsoft-edge:");
    }

    std::wstring ResolveExecutablePath(const std::wstring& commandOrPath)
    {
        auto raw = ExpandEnvVars(TrimQuotes(commandOrPath));
        if (raw.empty()) return {};
        if (IsShellOrWebUri(raw)) return raw;

        std::error_code ec;
        if (fs::exists(raw, ec)) return raw;

        wchar_t found[MAX_PATH]{};
        if (SearchPathW(nullptr, raw.c_str(), L".exe", MAX_PATH, found, nullptr) > 0)
            return found;

        // Check WindowsApps folder for wt.exe etc.
        auto localApp = GetLocalAppDataDirectory();
        if (!localApp.empty())
        {
            auto winApps = fs::path(localApp) / L"Microsoft" / L"WindowsApps" / raw;
            if (fs::exists(winApps, ec)) return winApps.wstring();
        }
        return {};
    }

    std::optional<ShortcutInfo> ResolveShortcut(const std::wstring& lnkPath)
    {
        std::error_code ec;
        if (!fs::exists(lnkPath, ec)) return std::nullopt;

        bool comInit = SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED));
        IShellLinkW* link = nullptr;
        IPersistFile* pf = nullptr;
        std::optional<ShortcutInfo> result;

        if (SUCCEEDED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_IShellLinkW, reinterpret_cast<void**>(&link))) && link)
        {
            if (SUCCEEDED(link->QueryInterface(IID_IPersistFile, reinterpret_cast<void**>(&pf))) && pf)
            {
                if (SUCCEEDED(pf->Load(lnkPath.c_str(), STGM_READ)))
                {
                    ShortcutInfo info{};
                    wchar_t target[1024]{}, args[1024]{}, workDir[1024]{}, desc[1024]{}, iconLoc[1024]{};
                    link->GetPath(target, 1024, nullptr, 0);
                    link->GetArguments(args, 1024);
                    link->GetWorkingDirectory(workDir, 1024);
                    link->GetDescription(desc, 1024);
                    link->GetIconLocation(iconLoc, 1024, &info.iconIndex);
                    info.targetPath = ExpandEnvVars(Trim(target));
                    info.arguments = Trim(args);
                    info.workingDirectory = ExpandEnvVars(Trim(workDir));
                    info.description = Trim(desc);
                    info.iconLocation = ExpandEnvVars(Trim(iconLoc));
                    result = std::move(info);
                }
                pf->Release();
            }
            link->Release();
        }
        if (comInit) CoUninitialize();
        return result;
    }

    LaunchResult LaunchApp(const std::wstring& targetPath, const std::wstring& args, const std::wstring& workDir, bool runAsAdmin)
    {
        auto target = ExpandEnvVars(TrimQuotes(targetPath));
        if (target.empty()) return { false, L"启动路径为空。" };

        SHELLEXECUTEINFOW sei{};
        sei.cbSize = sizeof(sei);
        sei.fMask = SEE_MASK_NOASYNC;
        sei.lpVerb = (runAsAdmin && !IsShellOrWebUri(target)) ? L"runas" : L"open";
        sei.lpFile = target.c_str();
        std::wstring argCopy = Trim(args);
        if (!argCopy.empty()) sei.lpParameters = argCopy.c_str();

        std::wstring wd = ExpandEnvVars(TrimQuotes(workDir));
        std::error_code ec;
        if (wd.empty() && !IsShellOrWebUri(target) && fs::is_regular_file(target, ec))
        {
            wd = fs::path(target).parent_path().wstring();
        }
        if (!wd.empty() && fs::is_directory(wd, ec)) sei.lpDirectory = wd.c_str();
        sei.nShow = SW_SHOWNORMAL;

        if (!ShellExecuteExW(&sei))
        {
            DWORD err = GetLastError();
            if (err == ERROR_CANCELLED) return { false, L"已取消管理员授权启动。" };
            return { false, L"启动失败（错误码：" + std::to_wstring(err) + L"）" };
        }
        return { true, {} };
    }

    LaunchResult OpenFileLocation(const std::wstring& targetPath)
    {
        auto target = ExpandEnvVars(TrimQuotes(targetPath));
        std::error_code ec;
        if (target.empty() || IsShellOrWebUri(target) || !fs::exists(target, ec))
            return { false, L"目标文件或文件夹不存在。" };

        std::wstring param = fs::is_directory(target, ec)
            ? (L"\"" + target + L"\"")
            : (L"/select,\"" + target + L"\"");
        ShellExecuteW(nullptr, L"open", L"explorer.exe", param.c_str(), nullptr, SW_SHOWNORMAL);
        return { true, {} };
    }

    void OpenFolderInExplorer(const std::wstring& folderPath)
    {
        ShellExecuteW(nullptr, L"open", L"explorer.exe", (L"\"" + folderPath + L"\"").c_str(), nullptr, SW_SHOWNORMAL);
    }

    void CopyTextToClipboard(const std::wstring& text)
    {
        if (!OpenClipboard(nullptr)) return;
        EmptyClipboard();
        size_t bytes = (text.size() + 1) * sizeof(wchar_t);
        HGLOBAL hMem = GlobalAlloc(GMEM_MOVEABLE, bytes);
        if (hMem)
        {
            if (void* p = GlobalLock(hMem))
            {
                memcpy(p, text.c_str(), bytes);
                GlobalUnlock(hMem);
                SetClipboardData(CF_UNICODETEXT, hMem);
            }
        }
        CloseClipboard();
    }

    std::optional<std::wstring> ShowOpenFileDialog(HWND owner, const std::wstring& title, const std::vector<std::pair<std::wstring, std::wstring>>& filters)
    {
        IFileOpenDialog* dlg = nullptr;
        if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_IFileOpenDialog, reinterpret_cast<void**>(&dlg))) || !dlg)
            return std::nullopt;

        dlg->SetTitle(title.c_str());
        std::vector<COMDLG_FILTERSPEC> specs;
        for (const auto& [name, pat] : filters) specs.push_back({ name.c_str(), pat.c_str() });
        if (!specs.empty()) dlg->SetFileTypes(static_cast<UINT>(specs.size()), specs.data());

        std::optional<std::wstring> out;
        if (SUCCEEDED(dlg->Show(owner)))
        {
            IShellItem* item = nullptr;
            if (SUCCEEDED(dlg->GetResult(&item)) && item)
            {
                PWSTR path = nullptr;
                if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path)) && path)
                {
                    out = path;
                    CoTaskMemFree(path);
                }
                item->Release();
            }
        }
        dlg->Release();
        return out;
    }

    std::optional<std::wstring> ShowSaveFileDialog(HWND owner, const std::wstring& title, const std::wstring& defaultName, const std::wstring& defaultExt, const std::vector<std::pair<std::wstring, std::wstring>>& filters)
    {
        IFileSaveDialog* dlg = nullptr;
        if (FAILED(CoCreateInstance(CLSID_FileSaveDialog, nullptr, CLSCTX_INPROC_SERVER, IID_IFileSaveDialog, reinterpret_cast<void**>(&dlg))) || !dlg)
            return std::nullopt;

        dlg->SetTitle(title.c_str());
        dlg->SetFileName(defaultName.c_str());
        dlg->SetDefaultExtension(defaultExt.c_str());
        std::vector<COMDLG_FILTERSPEC> specs;
        for (const auto& [name, pat] : filters) specs.push_back({ name.c_str(), pat.c_str() });
        if (!specs.empty()) dlg->SetFileTypes(static_cast<UINT>(specs.size()), specs.data());

        std::optional<std::wstring> out;
        if (SUCCEEDED(dlg->Show(owner)))
        {
            IShellItem* item = nullptr;
            if (SUCCEEDED(dlg->GetResult(&item)) && item)
            {
                PWSTR path = nullptr;
                if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path)) && path)
                {
                    out = path;
                    CoTaskMemFree(path);
                }
                item->Release();
            }
        }
        dlg->Release();
        return out;
    }

    std::vector<std::wstring> ExtractDroppedFiles(HDROP hDrop)
    {
        std::vector<std::wstring> files;
        UINT count = DragQueryFileW(hDrop, 0xFFFFFFFF, nullptr, 0);
        for (UINT i = 0; i < count; ++i)
        {
            UINT len = DragQueryFileW(hDrop, i, nullptr, 0);
            if (len == 0) continue;
            std::wstring path(len + 1, L'\0');
            UINT got = DragQueryFileW(hDrop, i, path.data(), len + 1);
            path.resize(got);
            if (!path.empty()) files.push_back(std::move(path));
        }
        DragFinish(hDrop);
        return files;
    }

    RECT GetPrimaryWorkArea()
    {
        HMONITOR mon = MonitorFromPoint({ 0, 0 }, MONITOR_DEFAULTTOPRIMARY);
        MONITORINFO mi{};
        mi.cbSize = sizeof(mi);
        if (GetMonitorInfoW(mon, &mi)) return mi.rcWork;
        RECT r{};
        SystemParametersInfoW(SPI_GETWORKAREA, 0, &r, 0);
        return r;
    }

    float GetWindowDpiScale(HWND hwnd)
    {
        UINT dpi = hwnd ? GetDpiForWindow(hwnd) : 96;
        return dpi > 0 ? static_cast<float>(dpi) / 96.0f : 1.0f;
    }

    uint64_t Fnv1a64(const std::wstring& s)
    {
        uint64_t h = 14695981039346656037ULL;
        for (wchar_t ch : s)
        {
            h ^= static_cast<uint64_t>(ch);
            h *= 1099511628211ULL;
        }
        return h;
    }
}
