# Vexa Launcher

基于 **C++20 / C++/WinRT + WinUI 3 (Windows App SDK 1.7)** 打造的纯原生 Windows 软件启动器。  
零 .NET 依赖、单进程低开销，集成分类启动面板、macOS 26 液态玻璃风格底部 Dock 与屏幕贴边隐藏小窗。

---

## 核心功能

- **软件分类与常用看板**：内置 8 大常用分类并支持自定义分类（图标、主题色、排序）；支持固定常用、按使用频率排行、最近启动，以及大图标网格 / 紧凑瓷贴 / 详细列表三种视图。
- **高效检索与一键扫描**：`Ctrl+F` 即时搜索名称/分类/标签；智能扫描开始菜单与桌面快捷方式（自动去重、过滤卸载项、智能归类、支持筛选与全选）；支持直接拖拽 `.exe` / `.lnk` / 文件夹加入，自动提取高分辨率原生图标缓存。
- **macOS 26 液态玻璃底部 Dock**：原生硬件 GPU 亚克力实时模糊 + GDI+ 液态玻璃折射描边，60–240 FPS 悬停波浪放大与弹跳动效，支持底部居中区域自动隐藏、拖拽添加与右键管理。
- **屏幕贴边快捷小窗**：独立吸附屏幕左/右侧边缘的无边框深色毛玻璃浮窗，支持自动隐藏与钉住固定，维护独立快捷软件列表。
- **系统托盘、全局快捷键与开机自启**：支持自定义单键或组合键全局呼出、托盘常驻、最小化/关闭到托盘策略、当前用户开机自动启动（静默启动参数 `--autostart`）以及单实例防重复启动（重复打开自动唤醒已有主窗口）。
- **配置备份与绿色便携**：配置与图标缓存独立存储在 `%LocalAppData%\VexaLauncher\`，支持一键导出/导入 JSON 备份。

---

## 支持的系统与运行环境

| 项目 | 要求 / 说明 |
| --- | --- |
| **操作系统** | **Windows 10 版本 2004 (Build 19041) 及以上**，推荐使用 **Windows 11 (22H2 及以上)** |
| **CPU 架构** | **64 位 (`x64`)**（暂未提供 x86 / ARM64 构建） |
| **Windows App SDK / .NET** | **无需额外安装**：Releases 压缩包已内置精简版 Windows App Runtime 1.7（位于独立 `runtime\` 目录），且无 .NET 依赖 |
| **Visual C++ 运行库** | 大多数 Windows 10/11 系统已自带；若精简版系统提示缺少 `VCRUNTIME140.dll` 或 `MSVCP140.dll`，请安装 [Microsoft Visual C++ 2015–2022 Redistributable (x64)](https://aka.ms/vs/17/release/vc_redist.x64.exe) |
| **视觉材质兼容** | **Windows 11 22H2+**：完整支持 Mica / Mica Alt 窗口材质与硬件亚克力液态玻璃效果；<br>**Windows 10 (19041+)**：核心功能全部可用，Mica 等 Windows 11 专属背景材质将自动优雅降级 |

---

## 快速开始（预编译发布版）

1. 前往本仓库 [Releases](https://github.com/sujiuy/VexaLauncher/releases) 页面，下载最新的 `VexaLauncher-v2.0.0-win-x64.zip`（已内置全部运行库）。
2. 将压缩包**完整解压**到任意本地目录（**请保持目录内文件相对位置不变**）：
   ```text
   VexaLauncher/
   ├── VexaLauncher.exe      # 主程序（内嵌图标、版本信息与 SxS 私有程序集清单）
   ├── VexaLauncher.pri      # WinUI 3 编译资源与主题包（需与主程序同级）
   └── runtime/              # 独立 Windows App Runtime 1.7 精简运行库（约 42 MB）
   ```
3. 双击 `VexaLauncher.exe` 即可使用。

### 使用提示与数据路径

- **快捷键**：主窗口内按 `Ctrl+F` 聚焦搜索框；在「设置」中可录制自定义全局呼出快捷键（支持单键或任意组合键）。
- **静默后台启动**：支持命令行参数 `VexaLauncher.exe --autostart`（开启「开机自启」时会自动配置该参数，启动后静默驻留托盘/Dock 而不主动弹出主窗口）。
- **数据与缓存目录**：`%LocalAppData%\VexaLauncher\`（包含 `launcher-data.json` 与提取的图标缓存）。
- **完全卸载**：先在应用「设置」中关闭「开机启动」，退出程序后直接删除解压目录与 `%LocalAppData%\VexaLauncher\` 即可，无其他注册表或系统文件残留。

---

## 从源码编译

### 开发环境要求

- **操作系统**：Windows 10 / Windows 11 (x64)
- **IDE**：**Visual Studio 2022 (`v143`)** 或 **Visual Studio 2026 (`v145`)**（项目自动适配对应工具集）
- **必需工作负载 / 组件**：
  - 使用 C++ 的桌面开发（MSVC x64 生成工具）
  - Windows 10 / Windows 11 SDK（`10.0.19041.0` 及以上，项目自动匹配本机最新 SDK）
- **依赖还原**：源码已自带 `NuGet.config`，不依赖本机路径，首次编译会自动还原 `Microsoft.WindowsAppSDK`、`Microsoft.Windows.CppWinRT`、`Microsoft.Windows.SDK.BuildTools`。

### 编译方式

1. **在 Visual Studio 中直接编译运行**：
   - 打开 `VexaLauncher.sln`，选择 `Release | x64`（或 `Debug | x64`），直接生成并运行即可。
2. **一键发布精简 Release 版（推荐）**：
   - 在项目根目录运行 PowerShell 发布脚本：
     ```powershell
     powershell -ExecutionPolicy Bypass -File .\Publish-Release.ps1
     ```
   - 脚本会自动调用本机 Visual Studio `MSBuild.exe` 编译 `Release | x64`，通过 Windows SxS 私有程序集将全部运行库归拢至独立 `bin\runtime\` 并裁剪无关模块与非中英文语言包，同时清理临时中间目录。
   - 最终产物输出至 `bin\`（包含 `VexaLauncher.exe`、`VexaLauncher.pri`、`runtime\`）。

---

## 项目结构

```text
.
├── VexaLauncher.sln          # 纯 C++ Visual Studio 解决方案
├── NuGet.config              # 可移植 NuGet 源配置（无本机路径）
├── Publish-Release.ps1       # 一键 Release 编译与 runtime 独立打包脚本
├── LICENSE                   # MIT 开源协议
└── VexaLauncher/
    ├── App.xaml(.h/.cpp)             # 应用入口、单实例保护与 runtime 目录解析
    ├── MainWindow.xaml(.h/.cpp)      # 主窗口、分类看板、扫描/拖拽与视图管理
    ├── EdgeDrawerWindow.xaml(.h/.cpp)# 屏幕贴边隐藏毛玻璃小窗
    ├── Dock/                         # macOS 26 液态玻璃 Dock 渲染与交互控制器
    ├── Services/                     # 数据存储、图标提取、扫描、托盘、快捷键与自启
    ├── UI/                           # 设置面板与弹窗构建辅助
    ├── Models/ & Helpers/            # 数据模型与 Win32 底层封装
    └── Assets/app.ico                # 应用图标源码（编译时内嵌至 EXE 资源 #1）
```

---

## 开源协议

本项目基于 [MIT License](LICENSE) 开源，你可以自由使用、修改与分发。
