param(
    [string]$OutDir = (Join-Path $PSScriptRoot 'bin'),
    [switch]$KeepBuildCache
)

$ErrorActionPreference = 'Stop'

$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vsPath = if (Test-Path $vswhere) {
    & $vswhere -latest -products * -requires Microsoft.Component.MSBuild -property installationPath
} else { $null }

if ([string]::IsNullOrWhiteSpace($vsPath)) {
    throw "未找到 Visual Studio MSBuild。"
}

$msbuild = Join-Path $vsPath 'MSBuild\Current\Bin\MSBuild.exe'
$mtExe = Get-ChildItem "${env:ProgramFiles(x86)}\Windows Kits\10\bin\*\x64\mt.exe" -ErrorAction SilentlyContinue |
    Sort-Object FullName -Descending | Select-Object -First 1 -ExpandProperty FullName
if ([string]::IsNullOrWhiteSpace($mtExe)) {
    throw "未找到 Windows SDK Manifest Tool (mt.exe)。"
}

$slnFile = Join-Path $PSScriptRoot 'VexaLauncher.sln'
$appProj = Join-Path $PSScriptRoot 'VexaLauncher\VexaLauncher.vcxproj'
$buildRoot = Join-Path $PSScriptRoot 'build'
$runtimeDir = Join-Path $OutDir 'runtime'

$running = Get-Process -Name VexaLauncher -ErrorAction SilentlyContinue
if ($running) {
    throw "检测到 VexaLauncher.exe 正在运行（PID: $(($running | Select-Object -ExpandProperty Id) -join ', ')），请先退出程序后再执行发布。"
}

Write-Host "==> [1/4] 清理发布目录: $OutDir" -ForegroundColor Cyan
if (Test-Path $OutDir) { Remove-Item -Path $OutDir -Recurse -Force }
New-Item -ItemType Directory -Force -Path $runtimeDir | Out-Null

Write-Host "==> [2/4] 还原 NuGet 原生 C++/WinRT 与 Windows App SDK 依赖" -ForegroundColor Cyan
& $msbuild $appProj /t:Restore /p:Configuration=Release /p:Platform=x64 /v:minimal
if ($LASTEXITCODE -ne 0) { throw "MSBuild Restore 失败，退出码：$LASTEXITCODE" }

Write-Host "==> [3/4] 编译 Visual Studio 纯 C++ WinUI 3 程序 (Release|x64)" -ForegroundColor Cyan
& $msbuild $slnFile /t:Build /p:Configuration=Release /p:Platform=x64 /v:minimal
if ($LASTEXITCODE -ne 0) { throw "编译 VexaLauncher.sln 失败，退出码：$LASTEXITCODE" }

Write-Host "==> [4/4] 打包主程序与独立 runtime\ 运行库（Windows SxS 私有程序集）" -ForegroundColor Cyan
$appOut = Join-Path $buildRoot 'x64\Release\VexaLauncher'
$rootExe = Join-Path $OutDir 'VexaLauncher.exe'
$rootPri = Join-Path $OutDir 'VexaLauncher.pri'

# 顶层仅放置主程序 VexaLauncher.exe（内嵌图标资源）与 WinUI 3 编译索引 VexaLauncher.pri（已内嵌所有 .xbf，无外置 Assets / .xbf）
Copy-Item -Path (Join-Path $appOut 'VexaLauncher.exe') -Destination $rootExe -Force
Copy-Item -Path (Join-Path $appOut 'VexaLauncher.pri') -Destination $rootPri -Force

# 将纯 Windows App SDK 运行库拷贝到独立 runtime\ 子目录
$unusedFiles = @(
    'VexaLauncher.exe', 'VexaLauncher.pri', 'App.xbf', 'MainWindow.xbf', 'EdgeDrawerWindow.xbf',
    'Microsoft.UI.pri', 'Microsoft.UI.Xaml.Controls.pri',
    'DWriteCore.dll', 'Microsoft.Web.WebView2.Core.dll',
    'Microsoft.Windows.AI.ContentSafety.dll', 'Microsoft.Windows.AI.Imaging.dll', 'Microsoft.Windows.AI.Text.dll',
    'Microsoft.Windows.Widgets.dll', 'Microsoft.Windows.Workloads.dll',
    'Microsoft.Windows.Workloads.Resources.dll', 'Microsoft.Windows.Workloads.Resources_ec.dll',
    'workloads.json', 'workloads.365.json', 'workloads.lnl.json', 'workloads.qnn.json', 'workloads.stx.json',
    'PushNotificationsLongRunningTask.ProxyStub.dll', 'SessionHandleIPCProxyStub.dll',
    'RestartAgent.exe', 'WindowsAppRuntime.png', 'Microsoft.WindowsAppRuntime.Insights.Resource.dll',
    'WindowsAppRuntime.DeploymentExtensions.OneCore.dll',
    'WindowsAppSdk.AppxDeploymentExtensions.Desktop.dll',
    'WindowsAppSdk.AppxDeploymentExtensions.Desktop-EventLog-Instrumentation.dll',
    'Microsoft.WindowsAppRuntime.Bootstrap.dll',
    'Microsoft.Graphics.Display.dll', 'Microsoft.Graphics.Imaging.dll'
)
$unusedSet = New-Object 'System.Collections.Generic.HashSet[string]' ([StringComparer]::OrdinalIgnoreCase)
foreach ($u in $unusedFiles) { [void]$unusedSet.Add($u) }

foreach ($f in (Get-ChildItem -Path $appOut -File)) {
    if ($f.Extension -in '.pdb','.lib','.exp','.ilk','.winmd','.xbf') { continue }
    if ($unusedSet.Contains($f.Name)) { continue }
    Copy-Item -Path $f.FullName -Destination (Join-Path $runtimeDir $f.Name) -Force
}
foreach ($d in (Get-ChildItem -Path $appOut -Directory)) {
    if ($d.Name -in @('zh-CN','en-US','en-us')) {
        Copy-Item -Path $d.FullName -Destination (Join-Path $runtimeDir $d.Name) -Recurse -Force
    }
}

# 生成 Windows SxS 私有程序集 runtime\runtime.manifest，让单个 VexaLauncher.exe 原生直连 runtime\ 无需转发壳
$rawMan = Join-Path $OutDir '_orig.manifest'
& $mtExe -nologo -inputresource:"$rootExe;#1" -out:"$rawMan"
if ($LASTEXITCODE -ne 0) { throw "提取内嵌 Manifest 失败" }

$rawXml = [xml](Get-Content $rawMan -Raw -Encoding UTF8)
$nsMgr = New-Object System.Xml.XmlNamespaceManager($rawXml.NameTable)
$nsMgr.AddNamespace('asmv3', 'urn:schemas-microsoft-com:asm.v3')

$listedDlls = New-Object 'System.Collections.Generic.HashSet[string]' ([StringComparer]::OrdinalIgnoreCase)
$sb = New-Object System.Text.StringBuilder
foreach ($node in $rawXml.SelectNodes('//asmv3:file', $nsMgr)) {
    $fn = $node.GetAttribute('name')
    if (Test-Path (Join-Path $runtimeDir $fn)) {
        [void]$listedDlls.Add($fn)
        [void]$sb.AppendLine('  ' + $node.OuterXml)
    }
}
foreach ($dll in (Get-ChildItem -Path $runtimeDir -File -Filter '*.dll')) {
    if (-not $listedDlls.Contains($dll.Name)) {
        [void]$sb.AppendLine("  <asmv3:file name=`"$($dll.Name)`" />")
    }
}

$rtManifest = @"
<?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<assembly manifestVersion="1.0" xmlns="urn:schemas-microsoft-com:asm.v1" xmlns:asmv3="urn:schemas-microsoft-com:asm.v3" xmlns:winrtv1="urn:schemas-microsoft-com:winrt.v1">
  <assemblyIdentity type="win32" name="runtime" version="1.0.0.0" processorArchitecture="amd64" />
$($sb.ToString())</assembly>
"@
Set-Content -Path (Join-Path $runtimeDir 'runtime.manifest') -Value $rtManifest -Encoding UTF8

$exeManifest = @'
<?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<assembly manifestVersion="1.0" xmlns="urn:schemas-microsoft-com:asm.v1" xmlns:asmv3="urn:schemas-microsoft-com:asm.v3">
  <assemblyIdentity type="win32" name="VexaLauncher.app" version="1.0.0.0" processorArchitecture="amd64" />
  <dependency>
    <dependentAssembly>
      <assemblyIdentity type="win32" name="runtime" version="1.0.0.0" processorArchitecture="amd64" />
    </dependentAssembly>
  </dependency>
  <asmv3:application>
    <asmv3:windowsSettings>
      <dpiAwareness xmlns="http://schemas.microsoft.com/SMI/2016/WindowsSettings">PerMonitorV2</dpiAwareness>
    </asmv3:windowsSettings>
  </asmv3:application>
  <compatibility xmlns="urn:schemas-microsoft-com:compatibility.v1">
    <application>
      <supportedOS Id="{8e0f7a12-bfb3-4fe8-b9a5-48fd50a15a9a}" />
    </application>
  </compatibility>
</assembly>
'@
$exeManPath = Join-Path $OutDir '_exe.manifest'
Set-Content -Path $exeManPath -Value $exeManifest -Encoding UTF8
& $mtExe -nologo -manifest "$exeManPath" -outputresource:"$rootExe;#1"
if ($LASTEXITCODE -ne 0) { throw "写入 SxS Manifest 失败" }
Remove-Item -Path $rawMan, $exeManPath -Force -ErrorAction SilentlyContinue

if (-not $KeepBuildCache) {
    foreach ($tmp in @(
        $buildRoot,
        (Join-Path $PSScriptRoot 'VexaLauncher\Generated Files'),
        (Join-Path $PSScriptRoot 'VexaLauncher\obj')
    )) {
        if (Test-Path $tmp) { Remove-Item -Path $tmp -Recurse -Force -ErrorAction SilentlyContinue }
    }
}

$rtMB = [math]::Round(((Get-ChildItem $runtimeDir -Recurse -File | Measure-Object Length -Sum).Sum / 1MB), 1)
$exeKB = [math]::Round(((Get-Item $rootExe).Length / 1KB), 1)
Write-Host ""
Write-Host "纯 C++ WinUI 3 Release 发布完成！" -ForegroundColor Green
Write-Host "  主程序: $rootExe ($exeKB KB，内嵌图标，无 NativeHost)"
Write-Host "  运行库: $runtimeDir ($rtMB MB，Windows SxS 独立目录)"
