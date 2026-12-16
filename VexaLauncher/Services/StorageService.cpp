#include "pch.h"
#include "Services/StorageService.h"
#include "Helpers/Win32Utils.h"

namespace fs = std::filesystem;
using namespace winrt::Windows::Data::Json;
using namespace VexaLauncher::Models;
using namespace VexaLauncher::Helpers;

namespace VexaLauncher::Services
{
    namespace
    {
        std::wstring GetStr(const JsonObject& obj, const wchar_t* key, const std::wstring& def = {})
        {
            if (obj.HasKey(key))
            {
                auto val = obj.GetNamedValue(key);
                if (val.ValueType() == JsonValueType::String) return std::wstring(val.GetString());
            }
            return def;
        }

        bool GetBool(const JsonObject& obj, const wchar_t* key, bool def = false)
        {
            if (obj.HasKey(key))
            {
                auto val = obj.GetNamedValue(key);
                if (val.ValueType() == JsonValueType::Boolean) return val.GetBoolean();
            }
            return def;
        }

        int GetInt(const JsonObject& obj, const wchar_t* key, int def = 0)
        {
            if (obj.HasKey(key))
            {
                auto val = obj.GetNamedValue(key);
                if (val.ValueType() == JsonValueType::Number) return static_cast<int>(val.GetNumber());
            }
            return def;
        }

        bool ReadAllUtf8(const std::wstring& path, std::wstring& out)
        {
            std::ifstream f(fs::path(path), std::ios::binary);
            if (!f.is_open()) return false;
            std::string raw((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
            if (raw.size() >= 3 && static_cast<uint8_t>(raw[0]) == 0xEF && static_cast<uint8_t>(raw[1]) == 0xBB && static_cast<uint8_t>(raw[2]) == 0xBF)
                raw.erase(0, 3);
            out = Utf8ToWide(raw);
            return true;
        }

        bool WriteAllUtf8(const std::wstring& path, const std::wstring& content)
        {
            auto utf8 = WideToUtf8(content);
            std::ofstream f(fs::path(path), std::ios::binary | std::ios::trunc);
            if (!f.is_open()) return false;
            f.write(utf8.data(), static_cast<std::streamsize>(utf8.size()));
            return f.good();
        }
    }

    StorageService::StorageService()
    {
        auto local = GetLocalAppDataDirectory();
        m_dataDir = (fs::path(local) / L"VexaLauncher").wstring();
        std::error_code ec;
        fs::create_directories(m_dataDir, ec);
        m_dataFilePath = (fs::path(m_dataDir) / L"launcher-data.json").wstring();
    }

    LauncherDataStore StorageService::Load()
    {
        std::wstring text;
        if (ReadAllUtf8(m_dataFilePath, text))
        {
            if (auto store = DeserializeStore(text))
            {
                EnsureIntegrity(*store);
                return *store;
            }
        }
        auto fresh = CreateInitialDataStore();
        Save(fresh);
        return fresh;
    }

    bool StorageService::Save(const LauncherDataStore& store)
    {
        std::error_code ec;
        fs::create_directories(m_dataDir, ec);
        auto json = SerializeStore(store);
        auto tmp = m_dataFilePath + L"." + NewGuidHex() + L".tmp";
        if (!WriteAllUtf8(tmp, json)) return false;
        return MoveFileExW(tmp.c_str(), m_dataFilePath.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
    }

    bool StorageService::Export(const std::wstring& destinationPath, const LauncherDataStore& store)
    {
        return WriteAllUtf8(destinationPath, SerializeStore(store));
    }

    std::optional<LauncherDataStore> StorageService::Import(const std::wstring& sourcePath)
    {
        std::wstring text;
        if (!ReadAllUtf8(sourcePath, text)) return std::nullopt;
        auto store = DeserializeStore(text);
        if (store) EnsureIntegrity(*store);
        return store;
    }

    std::vector<AppCategory> StorageService::CreateDefaultCategories()
    {
        return {
            { L"office", L"办公效率", L"\uE8A5", L"#2563EB", 0, false },
            { L"dev", L"开发工具", L"\uE943", L"#7C3AED", 1, false },
            { L"system", L"系统工具", L"\uE90F", L"#059669", 2, false },
            { L"media", L"影音娱乐", L"\uE768", L"#E11D48", 3, false },
            { L"social", L"通讯社交", L"\uE8BD", L"#0284C7", 4, false },
            { L"design", L"设计创意", L"\uE790", L"#D97706", 5, false },
            { L"games", L"游戏娱乐", L"\uE7FC", L"#9333EA", 6, false },
            { UncategorizedCategoryId, L"未分类", L"\uE8B7", L"#64748B", 99, true }
        };
    }

    std::vector<LauncherAppItem> StorageService::CreateSeedApps()
    {
        std::vector<LauncherAppItem> apps;
        auto tryAdd = [&](const wchar_t* name, const wchar_t* cmd, const wchar_t* cat, const wchar_t* desc, const wchar_t* tags, const wchar_t* glyph, bool pinned)
        {
            bool isUri = IsShellOrWebUri(cmd);
            auto resolved = isUri ? std::wstring(cmd) : ResolveExecutablePath(cmd);
            if (!isUri && resolved.empty()) return;
            LauncherAppItem item{};
            item.id = NewGuidHex();
            item.name = name;
            item.targetPath = resolved.empty() ? std::wstring(cmd) : resolved;
            item.categoryId = cat;
            item.description = desc;
            item.tags = tags;
            item.fallbackGlyph = glyph;
            item.isPinned = pinned;
            item.addedAtUnix = NowUnixSeconds();
            apps.push_back(std::move(item));
        };

        tryAdd(L"文件资源管理器", L"explorer.exe", L"system", L"浏览与管理本机磁盘和文件夹", L"explorer files 文件夹 资源管理器", L"\uE8B7", true);
        tryAdd(L"Windows 终端", L"wt.exe", L"dev", L"现代多标签命令行终端", L"terminal wt shell 终端", L"\uE756", true);
        tryAdd(L"PowerShell", L"powershell.exe", L"dev", L"Windows PowerShell 命令行工具", L"ps powershell 脚本 命令行", L"\uE756", false);
        tryAdd(L"记事本", L"notepad.exe", L"office", L"轻量文本与代码快速编辑", L"notepad text 文本 笔记", L"\uE70B", true);
        tryAdd(L"计算器", L"calc.exe", L"office", L"标准、科学和程序员计算器", L"calc calculator 算术", L"\uE8EF", true);
        tryAdd(L"画图", L"mspaint.exe", L"design", L"快速图片裁剪与涂鸦工具", L"paint image 绘图 图像", L"\uE790", false);
        tryAdd(L"任务管理器", L"taskmgr.exe", L"system", L"查看系统进程、性能与启动项", L"taskmgr cpu 内存 进程", L"\uE9D9", false);
        tryAdd(L"控制面板", L"control.exe", L"system", L"传统 Windows 系统控制面板", L"control panel 系统 设置", L"\uE713", false);
        tryAdd(L"Windows 设置", L"ms-settings:", L"system", L"打开 Windows 11 系统设置中心", L"settings 系统设置 配置", L"\uE713", false);
        tryAdd(L"命令提示符", L"cmd.exe", L"dev", L"经典 Windows CMD 命令行", L"cmd dos 命令行", L"\uE756", false);
        tryAdd(L"远程桌面连接", L"mstsc.exe", L"system", L"远程连接其他 Windows 电脑", L"rdp mstsc 远程 桌面", L"\uE7F4", false);
        return apps;
    }

    LauncherDataStore StorageService::CreateInitialDataStore()
    {
        LauncherDataStore store{};
        store.categories = CreateDefaultCategories();
        store.apps = CreateSeedApps();
        EnsureIntegrity(store);
        return store;
    }

    void StorageService::EnsureIntegrity(LauncherDataStore& store)
    {
        if (store.categories.empty()) store.categories = CreateDefaultCategories();
        bool hasUncat = false;
        for (const auto& c : store.categories)
            if (EqualsIgnoreCase(c.id, UncategorizedCategoryId)) { hasUncat = true; break; }
        if (!hasUncat) store.categories.push_back({ UncategorizedCategoryId, L"未分类", L"\uE8B7", L"#64748B", 99, true });

        std::unordered_set<std::wstring> validCats;
        for (const auto& c : store.categories) validCats.insert(ToLower(c.id));

        std::unordered_set<std::wstring> validApps;
        for (auto& a : store.apps)
        {
            if (a.id.empty()) a.id = NewGuidHex();
            if (a.categoryId.empty() || !validCats.contains(ToLower(a.categoryId))) a.categoryId = UncategorizedCategoryId;
            if (a.addedAtUnix <= 0) a.addedAtUnix = NowUnixSeconds();
            validApps.insert(ToLower(a.id));
        }

        auto filterIds = [&](std::vector<std::wstring>& ids)
        {
            std::vector<std::wstring> clean;
            std::unordered_set<std::wstring> seen;
            for (const auto& id : ids)
            {
                auto low = ToLower(id);
                if (!low.empty() && validApps.contains(low) && seen.insert(low).second)
                    clean.push_back(id);
            }
            ids = std::move(clean);
        };
        filterIds(store.dockAppIds);
        filterIds(store.edgeDrawerAppIds);

        if (!store.config.hasInitializedDock && store.dockAppIds.empty() && !store.apps.empty())
        {
            for (const auto& a : store.apps)
                if (a.isPinned && store.dockAppIds.size() < 5) store.dockAppIds.push_back(a.id);
            for (const auto& a : store.apps)
                if (!a.isPinned && store.dockAppIds.size() < 5) store.dockAppIds.push_back(a.id);
            store.config.hasInitializedDock = true;
        }
    }

    std::wstring StorageService::SerializeStore(const LauncherDataStore& store)
    {
        JsonObject root;
        root.Insert(L"SchemaVersion", JsonValue::CreateNumberValue(store.schemaVersion));

        JsonObject cfg;
        cfg.Insert(L"ThemeMode", JsonValue::CreateStringValue(store.config.themeMode));
        cfg.Insert(L"BackdropMode", JsonValue::CreateStringValue(store.config.backdropMode));
        cfg.Insert(L"SingleClickLaunch", JsonValue::CreateBooleanValue(store.config.singleClickLaunch));
        cfg.Insert(L"MinimizeOnLaunch", JsonValue::CreateBooleanValue(store.config.minimizeOnLaunch));
        cfg.Insert(L"LaunchAtStartup", JsonValue::CreateBooleanValue(store.config.launchAtStartup));
        cfg.Insert(L"StartMinimizedOnBoot", JsonValue::CreateBooleanValue(store.config.startMinimizedOnBoot));
        cfg.Insert(L"ViewMode", JsonValue::CreateStringValue(store.config.viewMode));
        cfg.Insert(L"SortBy", JsonValue::CreateStringValue(store.config.sortBy));
        cfg.Insert(L"GlobalHotkey", JsonValue::CreateStringValue(store.config.globalHotkey));
        cfg.Insert(L"HasCompletedFirstRun", JsonValue::CreateBooleanValue(store.config.hasCompletedFirstRun));
        cfg.Insert(L"ShowTrayIcon", JsonValue::CreateBooleanValue(store.config.showTrayIcon));
        cfg.Insert(L"MinimizeToTray", JsonValue::CreateBooleanValue(store.config.minimizeToTray));
        cfg.Insert(L"CloseToTray", JsonValue::CreateBooleanValue(store.config.closeToTray));
        cfg.Insert(L"ShowDock", JsonValue::CreateBooleanValue(store.config.showDock));
        cfg.Insert(L"DockAlwaysOnTop", JsonValue::CreateBooleanValue(store.config.dockAlwaysOnTop));
        cfg.Insert(L"DockSize", JsonValue::CreateStringValue(store.config.dockSize));
        cfg.Insert(L"DockBottomMargin", JsonValue::CreateNumberValue(store.config.dockBottomMargin));
        cfg.Insert(L"DockAutoHide", JsonValue::CreateBooleanValue(store.config.dockAutoHide));
        cfg.Insert(L"HasInitializedDock", JsonValue::CreateBooleanValue(store.config.hasInitializedDock));
        cfg.Insert(L"ShowEdgeDrawer", JsonValue::CreateBooleanValue(store.config.showEdgeDrawer));
        cfg.Insert(L"EdgeDrawerSide", JsonValue::CreateStringValue(store.config.edgeDrawerSide));
        cfg.Insert(L"EdgeDrawerAutoHide", JsonValue::CreateBooleanValue(store.config.edgeDrawerAutoHide));
        cfg.Insert(L"EdgeDrawerVerticalPercent", JsonValue::CreateNumberValue(store.config.edgeDrawerVerticalPercent));
        root.Insert(L"Config", cfg);

        JsonArray cats;
        for (const auto& c : store.categories)
        {
            JsonObject o;
            o.Insert(L"Id", JsonValue::CreateStringValue(c.id));
            o.Insert(L"Name", JsonValue::CreateStringValue(c.name));
            o.Insert(L"Glyph", JsonValue::CreateStringValue(c.glyph));
            o.Insert(L"ColorHex", JsonValue::CreateStringValue(c.colorHex));
            o.Insert(L"SortOrder", JsonValue::CreateNumberValue(c.sortOrder));
            o.Insert(L"IsSystemDefault", JsonValue::CreateBooleanValue(c.isSystemDefault));
            cats.Append(o);
        }
        root.Insert(L"Categories", cats);

        JsonArray apps;
        for (const auto& a : store.apps)
        {
            JsonObject o;
            o.Insert(L"Id", JsonValue::CreateStringValue(a.id));
            o.Insert(L"Name", JsonValue::CreateStringValue(a.name));
            o.Insert(L"TargetPath", JsonValue::CreateStringValue(a.targetPath));
            o.Insert(L"Arguments", JsonValue::CreateStringValue(a.arguments));
            o.Insert(L"WorkingDirectory", JsonValue::CreateStringValue(a.workingDirectory));
            o.Insert(L"CategoryId", JsonValue::CreateStringValue(a.categoryId));
            o.Insert(L"Description", JsonValue::CreateStringValue(a.description));
            o.Insert(L"Tags", JsonValue::CreateStringValue(a.tags));
            o.Insert(L"CustomIconPath", JsonValue::CreateStringValue(a.customIconPath));
            o.Insert(L"FallbackGlyph", JsonValue::CreateStringValue(a.fallbackGlyph));
            o.Insert(L"IsPinned", JsonValue::CreateBooleanValue(a.isPinned));
            o.Insert(L"RunAsAdmin", JsonValue::CreateBooleanValue(a.runAsAdmin));
            o.Insert(L"LaunchCount", JsonValue::CreateNumberValue(a.launchCount));
            o.Insert(L"AddedAt", JsonValue::CreateStringValue(FormatUnixIso(a.addedAtUnix)));
            if (a.lastLaunchedUnix > 0) o.Insert(L"LastLaunchedAt", JsonValue::CreateStringValue(FormatUnixIso(a.lastLaunchedUnix)));
            apps.Append(o);
        }
        root.Insert(L"Apps", apps);

        JsonArray dockIds, edgeIds;
        for (const auto& id : store.dockAppIds) dockIds.Append(JsonValue::CreateStringValue(id));
        for (const auto& id : store.edgeDrawerAppIds) edgeIds.Append(JsonValue::CreateStringValue(id));
        root.Insert(L"DockAppIds", dockIds);
        root.Insert(L"EdgeDrawerAppIds", edgeIds);
        return std::wstring(root.Stringify());
    }

    std::optional<LauncherDataStore> StorageService::DeserializeStore(const std::wstring& jsonText)
    {
        JsonObject root{ nullptr };
        if (!JsonObject::TryParse(jsonText, root) || !root) return std::nullopt;

        LauncherDataStore store{};
        store.schemaVersion = GetInt(root, L"SchemaVersion", 3);
        if (root.HasKey(L"Config") && root.GetNamedValue(L"Config").ValueType() == JsonValueType::Object)
        {
            auto cfg = root.GetNamedObject(L"Config");
            store.config.themeMode = GetStr(cfg, L"ThemeMode", L"System");
            store.config.backdropMode = GetStr(cfg, L"BackdropMode", L"MicaAlt");
            store.config.singleClickLaunch = GetBool(cfg, L"SingleClickLaunch", true);
            store.config.minimizeOnLaunch = GetBool(cfg, L"MinimizeOnLaunch", false);
            store.config.launchAtStartup = GetBool(cfg, L"LaunchAtStartup", false);
            store.config.startMinimizedOnBoot = GetBool(cfg, L"StartMinimizedOnBoot", true);
            store.config.viewMode = GetStr(cfg, L"ViewMode", L"Grid");
            store.config.sortBy = GetStr(cfg, L"SortBy", L"Name");
            store.config.globalHotkey = GetStr(cfg, L"GlobalHotkey", L"Ctrl+Alt+Space");
            store.config.hasCompletedFirstRun = GetBool(cfg, L"HasCompletedFirstRun", false);
            store.config.showTrayIcon = GetBool(cfg, L"ShowTrayIcon", true);
            store.config.minimizeToTray = GetBool(cfg, L"MinimizeToTray", false);
            store.config.closeToTray = GetBool(cfg, L"CloseToTray", true);
            store.config.showDock = GetBool(cfg, L"ShowDock", true);
            store.config.dockAlwaysOnTop = GetBool(cfg, L"DockAlwaysOnTop", true);
            store.config.dockSize = GetStr(cfg, L"DockSize", L"Medium");
            store.config.dockBottomMargin = GetInt(cfg, L"DockBottomMargin", 10);
            store.config.dockAutoHide = GetBool(cfg, L"DockAutoHide", false);
            store.config.hasInitializedDock = GetBool(cfg, L"HasInitializedDock", false);
            store.config.showEdgeDrawer = GetBool(cfg, L"ShowEdgeDrawer", false);
            store.config.edgeDrawerSide = GetStr(cfg, L"EdgeDrawerSide", L"Right");
            store.config.edgeDrawerAutoHide = GetBool(cfg, L"EdgeDrawerAutoHide", true);
            store.config.edgeDrawerVerticalPercent = GetInt(cfg, L"EdgeDrawerVerticalPercent", 40);
        }

        if (root.HasKey(L"Categories") && root.GetNamedValue(L"Categories").ValueType() == JsonValueType::Array)
        {
            for (const auto& item : root.GetNamedArray(L"Categories"))
            {
                if (item.ValueType() != JsonValueType::Object) continue;
                auto o = item.GetObject();
                store.categories.push_back({
                    GetStr(o, L"Id"), GetStr(o, L"Name"), GetStr(o, L"Glyph", L"\uE8B7"),
                    GetStr(o, L"ColorHex", L"#2563EB"), GetInt(o, L"SortOrder", 0), GetBool(o, L"IsSystemDefault", false)
                });
            }
        }

        if (root.HasKey(L"Apps") && root.GetNamedValue(L"Apps").ValueType() == JsonValueType::Array)
        {
            for (const auto& item : root.GetNamedArray(L"Apps"))
            {
                if (item.ValueType() != JsonValueType::Object) continue;
                auto o = item.GetObject();
                LauncherAppItem a{};
                a.id = GetStr(o, L"Id");
                a.name = GetStr(o, L"Name");
                a.targetPath = GetStr(o, L"TargetPath");
                a.arguments = GetStr(o, L"Arguments");
                a.workingDirectory = GetStr(o, L"WorkingDirectory");
                a.categoryId = GetStr(o, L"CategoryId", UncategorizedCategoryId);
                a.description = GetStr(o, L"Description");
                a.tags = GetStr(o, L"Tags");
                a.customIconPath = GetStr(o, L"CustomIconPath");
                a.fallbackGlyph = GetStr(o, L"FallbackGlyph", L"\uE737");
                a.isPinned = GetBool(o, L"IsPinned", false);
                a.runAsAdmin = GetBool(o, L"RunAsAdmin", false);
                a.launchCount = GetInt(o, L"LaunchCount", 0);
                a.addedAtUnix = ParseIsoToUnix(GetStr(o, L"AddedAt"));
                a.lastLaunchedUnix = ParseIsoToUnix(GetStr(o, L"LastLaunchedAt"));
                store.apps.push_back(std::move(a));
            }
        }

        auto readIdArray = [&](const wchar_t* key, std::vector<std::wstring>& dst)
        {
            if (root.HasKey(key) && root.GetNamedValue(key).ValueType() == JsonValueType::Array)
                for (const auto& v : root.GetNamedArray(key))
                    if (v.ValueType() == JsonValueType::String) dst.push_back(std::wstring(v.GetString()));
        };
        readIdArray(L"DockAppIds", store.dockAppIds);
        readIdArray(L"EdgeDrawerAppIds", store.edgeDrawerAppIds);
        return store;
    }
}
