#Requires -Version 7.0
<#
.SYNOPSIS
在隔离的 Windows x64 目录构建对照包和工作台，验收 Materials 正常换版与故障恢复。
.DESCRIPTION
在干净检出上运行。按工作流固定的提交准备 loom、contracts 和 release 目录。
release 仅接收同一次正式构建的插件包和发行清单。所有测试目录均使用新路径。
.OUTPUTS
在 build/evidence 写入构建信息、角色锁和验收记录。不会发布插件或导出测试档案。
#>
[CmdletBinding()]
param()
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
if (!$IsWindows) { throw 'Windows is required.' }
$root = (Resolve-Path "$PSScriptRoot/../..").Path
$loom = Join-Path $root 'loom'
$evidence = (New-Item -ItemType Directory -Path "$root/build/evidence").FullName
$test = (New-Item -ItemType Directory -Path (Join-Path ([IO.Path]::GetTempPath()) ("mat-" + [guid]::NewGuid().ToString('N').Substring(0, 8)))).FullName
$samples = (New-Item -ItemType Directory -Path "$test/samples").FullName
$runtime = "$test/runtime"
$packages = "$test/roles"
$record = "$evidence/results.txt"
$manifest = Get-Content "$root/release/plugin-release.json" -Raw | ConvertFrom-Json
$archive = "$root/release/loom_ai_tool_materials.pluginpkg"
$digest = (Get-FileHash $archive).Hash
if ($manifest.moduleId -cne 'org.loom.ai.tool.materials' -or $manifest.version -cne '0.6.1' -or
    $manifest.asset.name -cne 'loom_ai_tool_materials.pluginpkg' -or $manifest.workbenchContract -cne '9' -or
    $manifest.asset.sha256 -ine $digest -or @(Get-ChildItem "$root/release").Count -ne 2) {
    throw 'Candidate release mismatch'
}
Copy-Item $archive "$samples/next.pluginpkg"
Copy-Item "$root/release/plugin-release.json" $evidence
$roleSdk = & "$loom/tools/install-extension-sdk.ps1" -Directory $test
$sdk = $roleSdk.Path
$vs = "$test/vs"
$qt = "$test/qt/5.15.2/msvc2019_64"
python -m pip install --disable-pip-version-check aqtinstall==3.3.0
python -m aqt install-qt windows desktop 5.15.2 win64_msvc2019_64 --outputdir "$test/qt"
& "$sdk/share/PluginRuntime/workbench/tools/install-release-msvc.ps1" -Destination $vs
$toolset = (Get-Content "$sdk/sdk-build.json" -Raw | ConvertFrom-Json).vcToolsVersion
Import-Module "$vs/Common7/Tools/Microsoft.VisualStudio.DevShell.dll"
Enter-VsDevShell -VsInstallPath $vs -Arch amd64 -HostArch amd64 -SkipAutomaticLocation -DevCmdArguments "-vcvars_ver=$toolset"
if ($env:VCToolsVersion -ne $toolset) { throw 'MSVC version mismatch' }
$env:PLUGIN_RUNTIME_WORKBENCH_SDK = $sdk
$env:PLUGIN_RUNTIME_QT5152_ROOT = $qt
$env:LOOM_AI_CONTRACTS = "$test/ai"
$compilerPath = $env:Path
$env:Path = "$qt/bin;$sdk/bin;$compilerPath"
@{
    candidateSha256 = $digest
    materials = (git -C $root rev-parse HEAD)
    loom = (git -C $loom rev-parse HEAD)
    contracts = (git -C "$root/contracts" rev-parse HEAD)
    sdk = $roleSdk.Version
    sdkSha256 = $roleSdk.Sha256
    msvc = $env:VCToolsVersion
    qt = (& "$qt/bin/qmake.exe" -query QT_VERSION)
} | ConvertTo-Json | Set-Content "$evidence/build.json" -Encoding utf8

Push-Location $root
try {
    cmake -S contracts -B build/contract-build -G Ninja -DCMAKE_BUILD_TYPE=Release "-DCMAKE_PREFIX_PATH=$sdk;$qt"
    cmake --install build/contract-build --prefix "$env:LOOM_AI_CONTRACTS"
    cmake --preset msvc-release
    cmake --build --preset msvc-release --parallel 3 --target materials_failed_package
    Copy-Item 'build/msvc-release/tests/hot_update/materials_failed.pluginpkg' "$samples/failed.pluginpkg"
} finally { Pop-Location }

foreach ($item in @(
    @('old', 'Loom-AI-Tool-Materials', '0.5.0', 'loom_ai_tool_materials', '13f9a18e25ed8c942e59760a4085c2ad6d370a9ed509643d79187d8f1e09f875'),
    @('first', 'Loom-AI-Tool-Materials', '0.6.0', 'loom_ai_tool_materials', 'b41b9ac03fadd9cb77ff1de7a1c1e4c53d54641358144a738ce4093d4ac65053'),
    @('harness', 'Loom-AI-Harness', '0.18.0', 'loom_ai_harness', '670ca73e439e73945c7b806f17957efca3278520b4f1369b1b8292cf542e2210')
)) {
    $url = "https://github.com/03PIE-Eve/$($item[1])/releases/download/v$($item[2])/$($item[3]).pluginpkg"
    $file = "$samples/$($item[0]).pluginpkg"
    Invoke-WebRequest -Uri $url -OutFile $file -MaximumRetryCount 2 -TimeoutSec 90
    if ((Get-FileHash $file).Hash -ine $item[4]) { throw "Digest mismatch for $url" }
}

if ((Get-FileHash "$samples/next.pluginpkg").Hash -cne $digest) { throw 'Candidate bytes changed' }
Get-ChildItem "$samples/*.pluginpkg" | Sort-Object Name | ForEach-Object {
    (Get-FileHash -LiteralPath $_.FullName).Hash.ToLowerInvariant() + '  ' + $_.Name
} | Set-Content "$evidence/SHA256SUMS" -Encoding utf8
$versions = "$loom/tests/platform_update/default-versions.json"
$lock = & "$loom/tools/prepare-default-plugins.ps1" -Versions $versions -OutputDirectory $packages -WorkbenchContract 9
Copy-Item $lock "$evidence/roles.json"
$env:Path = "$qt/bin;$compilerPath"
Push-Location $loom
try {
    $include = "$PSScriptRoot/workbench.cmake".Replace('\', '/')
    cmake --preset ela-msvc-release -DBUILD_TESTING=ON -DPLUGIN_RUNTIME_INSTALL_RUNTIME=ON -DPLUGIN_RUNTIME_BUILD_EXAMPLES=OFF "-DCMAKE_PROJECT_PluginRuntime_INCLUDE=$include"
    cmake --build --preset ela-msvc-release --target materials_probe plugin_runtime_workbench plugin_runtime_inspect
    cmake --install build/ela-msvc-release --component PluginRuntimeRuntime --prefix $runtime
    cmake "-DBUNDLE_INPUT=$packages" "-DBUNDLE_DESTINATION=$runtime" "-DBUNDLE_LOCK=$lock" '-DBUNDLE_WORKBENCH_CONTRACT=9' -P cmake/StageDefaultPlugins.cmake
    $probe = "$runtime/materials_probe.exe"
    Copy-Item build/ela-msvc-release/bin/materials_probe.exe $probe
} finally { Pop-Location }

$env:Path = "$runtime;$qt/bin;$compilerPath"
foreach ($round in 1..3) {
    $outputLog = if ($round -eq 1) { $record } else { "$evidence/repeat-$round.txt" }
    foreach ($mode in 'direct','harness') {
        $profileName = 'Materials-' + [guid]::NewGuid().ToString('N')
        foreach ($step in 'migrate','live','reopen') {
            Write-Host "MAT round=$round starting $mode $step"
            & $probe $samples $profileName $step $mode | Tee-Object -FilePath $outputLog -Append
            if ($LASTEXITCODE -ne 0) { throw "Failure at $mode $step" }
        }
    }
}
