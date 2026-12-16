#include "pch.h"
#include "Services/AppScannerService.h"
#include "Helpers/Win32Utils.h"

namespace fs = std::filesystem;
using namespace VexaLauncher::Models;
using namespace VexaLauncher::Helpers;

namespace VexaLauncher::Services
{
    namespace
    {
        bool ContainsAny(const std::wstring& lowerHaystack, std::initializer_list<const wchar_t*> words)
        {
            for (const wchar_t* w : words)
                if (lowerHaystack.find(w) != std::wstring::npos) return true;
            return false;
        }

        bool ShouldIgnoreName(const std::wstring& name)
        {
            auto low = ToLower(name);
            return ContainsAny(low, {
                L"uninstall", L"uninst", L"卸载", L"删除", L"remove", L"repair", L"修复",
                L"readme", L"read me", L"license", L"licence", L"changelog", L"release notes",
                L"help", L"帮助", L"manual", L"手册", L"documentation", L"docs", L"文档",
                L"website", L"homepage", L"官网", L"主页", L"visit ", L"about ", L"check for updates",
                L"update", L"updater", L"升级", L"更新程序", L"feedback", L"反馈", L"report bug"
            });
        }

        bool ShouldIgnoreTarget(const std::wstring& fileName)
        {
            auto low = ToLower(fileName);
            return ContainsAny(low, {
                L"unins", L"uninstall", L"msiexec.exe", L"setup.exe",
                L"updater.exe", L"update.exe", L"crashreporter.exe", L"maintenancetool.exe"
            });
        }

        bool IsSupportedExt(const std::wstring& ext)
        {
            auto low = ToLower(ext);
            return low == L".exe" || low == L".lnk" || low == L".bat" || low == L".cmd"
                || low == L".msc" || low == L".com" || low == L".appref-ms";
        }

        std::wstring ResolveCategoryOrDefault(const std::wstring& preferred, const std::wstring& fallback, const std::unordered_map<std::wstring, std::wstring>& valid)
        {
            if (!preferred.empty() && valid.contains(ToLower(preferred))) return preferred;
            if (valid.contains(ToLower(fallback))) return fallback;
            return UncategorizedCategoryId;
        }
    }

    std::wstring AppScannerService::NormalizeTargetKey(const std::wstring& targetPath, const std::wstring& arguments)
    {
        return ToLower(ExpandEnvVars(TrimQuotes(targetPath))) + L"|" + ToLower(Trim(arguments));
    }

    std::wstring AppScannerService::PredictCategoryId(
        const std::wstring& name, const std::wstring& targetPath, const std::wstring& folderHint,
        const std::unordered_map<std::wstring, std::wstring>& validCategories)
    {
        auto h = ToLower(name + L" " + targetPath + L" " + folderHint);
        auto pick = [&](const wchar_t* id) -> std::wstring {
            return validCategories.contains(id) ? std::wstring(id) : std::wstring(UncategorizedCategoryId);
        };

        if (ContainsAny(h, { L"visual studio", L"vscode", L"code.exe", L"rider", L"intellij", L"pycharm", L"webstorm",
            L"clion", L"goland", L"android studio", L"git", L"github", L"docker", L"postman", L"apifox", L"dbeaver",
            L"navicat", L"cursor", L"windsurf", L"terminal", L"powershell", L"wsl", L"python", L"node", L"cmake",
            L"fiddler", L"wireshark", L"sublime", L"notepad++", L"xshell", L"finalshell", L"mobaxterm", L"putty",
            L"winscp", L"unity", L"unreal", L"godot" })) return pick(L"dev");

        if (ContainsAny(h, { L"wechat", L"weixin", L"微信", L"qq", L"tim", L"telegram", L"discord", L"slack",
            L"teams", L"dingtalk", L"钉钉", L"feishu", L"飞书", L"lark", L"zoom", L"腾讯会议", L"wemeet",
            L"whatsapp", L"mail", L"outlook", L"thunderbird", L"foxmail" })) return pick(L"social");

        if (ContainsAny(h, { L"steam", L"epic games", L"battle.net", L"wegame", L"ubisoft", L"ea app", L"origin",
            L"gog", L"xbox", L"minecraft", L"genshin", L"原神", L"league of legends", L"valorant", L"riot",
            L"playnite", L"geforce", L"game" })) return pick(L"games");

        if (ContainsAny(h, { L"photoshop", L"illustrator", L"premiere", L"after effects", L"lightroom", L"adobe",
            L"figma", L"blender", L"cinema 4d", L"maya", L"autocad", L"cad", L"davinci", L"剪映", L"jianying",
            L"capcut", L"krita", L"gimp", L"inkscape", L"paint", L"canva", L"mastergo", L"pixso", L"aseprite" })) return pick(L"design");

        if (ContainsAny(h, { L"potplayer", L"vlc", L"mpv", L"spotify", L"music", L"网易云", L"cloudmusic", L"qq音乐",
            L"qqmusic", L"酷狗", L"kugou", L"bilibili", L"哔哩哔哩", L"爱奇艺", L"优酷", L"腾讯视频", L"obs",
            L"audacity", L"foobar", L"aimp", L"douyin", L"抖音" })) return pick(L"media");

        if (ContainsAny(h, { L"word", L"excel", L"powerpoint", L"onenote", L"wps", L"office", L"notion", L"obsidian",
            L"typora", L"logseq", L"xmind", L"evernote", L"印象笔记", L"有道", L"acrobat", L"pdf", L"foxit",
            L"sumatra", L"chrome", L"edge", L"firefox", L"brave", L"arc", L"opera", L"vivaldi", L"browser", L"浏览器",
            L"calc", L"notepad", L"记事本", L"计算器", L"todo", L"ticktick" })) return pick(L"office");

        if (ContainsAny(h, { L"7-zip", L"7z", L"winrar", L"bandizip", L"everything", L"powertoys", L"listary",
            L"utools", L"snipaste", L"pixpin", L"sharex", L"geek", L"cpu-z", L"gpu-z", L"hwinfo", L"aida64",
            L"wiztree", L"rufus", L"vmware", L"virtualbox", L"clash", L"v2ray", L"wireguard", L"tailscale",
            L"todesk", L"sunlogin", L"向日葵", L"anydesk", L"teamviewer", L"rustdesk", L"idm", L"motrix",
            L"qbittorrent", L"迅雷", L"thunder", L"百度网盘", L"阿里云盘", L"onedrive", L"dropbox" })) return pick(L"system");

        return UncategorizedCategoryId;
    }

    std::vector<ScannedAppCandidate> AppScannerService::ScanInstalledApps(
        const std::vector<LauncherAppItem>& existingApps, const std::vector<AppCategory>& categories)
    {
        std::unordered_map<std::wstring, std::wstring> catMap;
        for (const auto& c : categories) catMap[ToLower(c.id)] = c.name;

        std::unordered_set<std::wstring> existingKeys, existingNames;
        for (const auto& a : existingApps)
        {
            existingKeys.insert(NormalizeTargetKey(a.targetPath, a.arguments));
            existingNames.insert(ToLower(Trim(a.name)));
        }

        struct ScanRoot { std::wstring path; std::wstring label; bool recursive; };
        std::vector<ScanRoot> roots = {
            { GetKnownFolderPath(FOLDERID_CommonPrograms), L"开始菜单", true },
            { GetKnownFolderPath(FOLDERID_Programs), L"用户开始菜单", true },
            { GetKnownFolderPath(FOLDERID_Desktop), L"桌面快捷方式", false }
        };

        std::vector<ScannedAppCandidate> results;
        std::unordered_set<std::wstring> seenKeys, seenNames;
        std::error_code ec;

        auto processLnk = [&](const fs::path& lnk, const std::wstring& label)
        {
            if (!EqualsIgnoreCase(lnk.extension().wstring(), L".lnk")) return;
            auto displayName = Trim(lnk.stem().wstring());
            if (displayName.empty() || ShouldIgnoreName(displayName)) return;

            auto info = ResolveShortcut(lnk.wstring());
            if (!info || info->targetPath.empty()) return;

            fs::path tp(info->targetPath);
            if (!IsSupportedExt(tp.extension().wstring())) return;
            if (ShouldIgnoreTarget(tp.filename().wstring())) return;
            if (!fs::is_regular_file(tp, ec)) return;

            auto key = NormalizeTargetKey(info->targetPath, info->arguments);
            auto lowName = ToLower(displayName);
            if (!seenKeys.insert(key).second || !seenNames.insert(lowName).second) return;

            auto catId = PredictCategoryId(displayName, info->targetPath, lnk.parent_path().wstring(), catMap);
            auto catName = catMap.contains(ToLower(catId)) ? catMap[ToLower(catId)] : std::wstring(L"未分类");
            bool exists = existingKeys.contains(key) || existingNames.contains(lowName);
            std::wstring iconSrc = (!info->iconLocation.empty() && fs::exists(info->iconLocation, ec))
                ? info->iconLocation : info->targetPath;

            results.push_back({
                displayName, info->targetPath, info->arguments, info->workingDirectory,
                iconSrc, label, catId, catName, exists, false
            });
        };

        for (const auto& r : roots)
        {
            if (r.path.empty() || !fs::exists(r.path, ec)) continue;
            if (r.recursive)
            {
                for (auto it = fs::recursive_directory_iterator(r.path, fs::directory_options::skip_permission_denied, ec);
                     !ec && it != fs::recursive_directory_iterator(); it.increment(ec))
                {
                    if (it->is_regular_file(ec)) processLnk(it->path(), r.label);
                }
            }
            else
            {
                for (auto it = fs::directory_iterator(r.path, fs::directory_options::skip_permission_denied, ec);
                     !ec && it != fs::directory_iterator(); it.increment(ec))
                {
                    if (it->is_regular_file(ec)) processLnk(it->path(), r.label);
                }
            }
        }

        std::sort(results.begin(), results.end(), [](const ScannedAppCandidate& a, const ScannedAppCandidate& b)
        {
            if (a.alreadyExists != b.alreadyExists) return !a.alreadyExists;
            int c = _wcsicmp(a.suggestedCategoryName.c_str(), b.suggestedCategoryName.c_str());
            if (c != 0) return c < 0;
            return _wcsicmp(a.name.c_str(), b.name.c_str()) < 0;
        });
        return results;
    }

    std::optional<LauncherAppItem> AppScannerService::CreateAppFromPath(
        const std::wstring& droppedPath, const std::vector<AppCategory>& categories, const std::wstring& preferredCategoryId)
    {
        auto trimmed = ExpandEnvVars(TrimQuotes(droppedPath));
        std::error_code ec;
        if (trimmed.empty() || !fs::exists(trimmed, ec)) return std::nullopt;

        std::unordered_map<std::wstring, std::wstring> catMap;
        for (const auto& c : categories) catMap[ToLower(c.id)] = c.name;

        fs::path p(trimmed);
        if (fs::is_directory(p, ec))
        {
            LauncherAppItem item{};
            item.id = NewGuidHex();
            item.name = p.filename().wstring().empty() ? trimmed : p.filename().wstring();
            item.targetPath = trimmed;
            item.categoryId = ResolveCategoryOrDefault(preferredCategoryId, L"system", catMap);
            item.description = L"本地文件夹快捷入口";
            item.fallbackGlyph = L"\uE8B7";
            item.addedAtUnix = NowUnixSeconds();
            return item;
        }

        if (EqualsIgnoreCase(p.extension().wstring(), L".lnk"))
        {
            auto name = Trim(p.stem().wstring());
            auto info = ResolveShortcut(trimmed);
            std::wstring target = (info && !info->targetPath.empty() && fs::exists(info->targetPath, ec))
                ? info->targetPath : trimmed;
            auto predicted = PredictCategoryId(name, target, trimmed, catMap);
            LauncherAppItem item{};
            item.id = NewGuidHex();
            item.name = name.empty() ? fs::path(target).stem().wstring() : name;
            item.targetPath = target;
            item.arguments = info ? info->arguments : std::wstring{};
            item.workingDirectory = info ? info->workingDirectory : std::wstring{};
            item.description = info ? info->description : std::wstring{};
            item.categoryId = ResolveCategoryOrDefault(preferredCategoryId, predicted, catMap);
            item.addedAtUnix = NowUnixSeconds();
            return item;
        }

        auto appName = Trim(p.stem().wstring());
        auto autoCat = PredictCategoryId(appName, trimmed, L"", catMap);
        LauncherAppItem item{};
        item.id = NewGuidHex();
        item.name = appName.empty() ? p.filename().wstring() : appName;
        item.targetPath = trimmed;
        item.workingDirectory = p.parent_path().wstring();
        item.categoryId = ResolveCategoryOrDefault(preferredCategoryId, autoCat, catMap);
        item.addedAtUnix = NowUnixSeconds();
        return item;
    }
}
