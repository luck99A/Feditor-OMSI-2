# Builds a separate patched copy; does not modify OMSI or official Feditor.
param([string]$WorkDir = (Join-Path $PSScriptRoot 'build-storico'))
$ErrorActionPreference = 'Stop'
function Invoke-Checked {
    param([string]$Program, [string[]]$Arguments)
    & $Program @Arguments
    if ($LASTEXITCODE -ne 0) { throw "Errore ($LASTEXITCODE): $Program" }
}
foreach ($cmd in @('git','cmake','cargo','python')) {
    if (!(Get-Command $cmd -ErrorAction SilentlyContinue)) { throw "Manca $cmd nel PATH. Seguire LEGGIMI.txt." }
}
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
if (!(Test-Path $vswhere)) { throw 'Installare Visual Studio 2022 Build Tools (Desktop development with C++).' }
$vs = & $vswhere -latest -products '*' -version '[17.0,18.0)' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (!$vs) { throw 'Manca Visual Studio 2022 con gli strumenti C++ x64.' }
New-Item -ItemType Directory -Force -Path $WorkDir | Out-Null
$WorkDir = (Resolve-Path $WorkDir).Path
$src = Join-Path $WorkDir 'Feditor-OMSI-2-v1.44'
$patch = Join-Path $PSScriptRoot 'historical-v1.44-R10.patch'
if (!(Test-Path $src)) {
    Invoke-Checked git @('clone','--branch','v1.44','--recurse-submodules','https://github.com/FelixAyram/Feditor-OMSI-2.git',$src)
}
Invoke-Checked git @('-C',$src,'submodule','update','--init','--recursive')
& git -C $src apply --reverse --check $patch 2>$null
if ($LASTEXITCODE -ne 0) {
    Invoke-Checked git @('-C',$src,'apply','--check',$patch)
    Invoke-Checked git @('-C',$src,'apply',$patch)
}
if (!$env:VCPKG_ROOT -and $env:VCPKG_INSTALLATION_ROOT) { $env:VCPKG_ROOT = $env:VCPKG_INSTALLATION_ROOT }
if (!$env:VCPKG_ROOT) {
    $env:VCPKG_ROOT = Join-Path $WorkDir 'vcpkg'
    if (!(Test-Path $env:VCPKG_ROOT)) {
        Invoke-Checked git @('clone','https://github.com/microsoft/vcpkg.git',$env:VCPKG_ROOT)
    }
}
$vcpkg = Join-Path $env:VCPKG_ROOT 'vcpkg.exe'
if (!(Test-Path $vcpkg)) {
    Invoke-Checked (Join-Path $env:VCPKG_ROOT 'bootstrap-vcpkg.bat') @('-disableMetrics')
}
Invoke-Checked $vcpkg @('install','glfw3:x64-windows','imgui[glfw-binding,dx12-binding,win32-binding]:x64-windows','--disable-metrics','--recurse')
# Dear ImGui >=1.90.9 renamed tab colors; recent builds removed obsolete aliases.
# Use the installed header to keep compatibility with older dependency versions.
$imguiHeader = Join-Path $env:VCPKG_ROOT 'installed\x64-windows\include\imgui.h'
$imguiSource = Join-Path $src 'src\ui\imgui_overlay.cpp'
if ((Test-Path $imguiHeader) -and (Test-Path $imguiSource)) {
    $header = [System.IO.File]::ReadAllText($imguiHeader)
    if ($header -match '\bImGuiCol_TabSelected\b' -and $header -match '\bImGuiCol_TabDimmedSelected\b' -and $header -match '\bImGuiCol_TabDimmed\b') {
        $old = [System.IO.File]::ReadAllText($imguiSource)
        $new = $old.Replace('ImGuiCol_TabUnfocusedActive','ImGuiCol_TabDimmedSelected').Replace('ImGuiCol_TabUnfocused','ImGuiCol_TabDimmed').Replace('ImGuiCol_TabActive','ImGuiCol_TabSelected')
        if ($new -ne $old) {
            [System.IO.File]::WriteAllText($imguiSource,$new,[System.Text.UTF8Encoding]::new($false))
            Write-Host 'Compatibility: migrated renamed ImGui tab colors.'
        }
    }
}
# Isolated Python environment for build tooling, never needed in the final package.
$venv = Join-Path $WorkDir 'venv'
if (!(Test-Path (Join-Path $venv 'Scripts\python.exe'))) {
    Invoke-Checked python @('-m','venv',$venv)
}
$env:PATH = (Join-Path $venv 'Scripts') + ';' + $env:PATH
Push-Location $src
try {
    Invoke-Checked python @('-m','pip','install','-r','tools\historical\requirements.txt','pyinstaller','pygame','moderngl','Pillow')
    Invoke-Checked python @('-m','unittest','discover','-s','tools/historical','-p','test_*.py','-v')
    # Original upstream Windows build script, including openOMSI.
    Invoke-Checked (Join-Path $src 'build.bat') @()
    Invoke-Checked powershell.exe @('-NoProfile','-File',(Join-Path $src 'build_tools.ps1'))
    # Bundle the historical adapter and pyarrow with their own Python runtime.
    Invoke-Checked python @('-m','PyInstaller','--noconfirm','--clean','--onedir','--console','--name','history_fetch','--collect-all','pyarrow','--collect-submodules','google.transit','--collect-all','tzdata','--distpath','build\history-dist','--workpath','build\history-work','--specpath','build','tools\historical\history_fetch.py')
    $helper = Join-Path $src 'build\history-dist\history_fetch\history_fetch.exe'
    Invoke-Checked $helper @('--help')
    $target = Join-Path $src 'build\Release\tools\historical\history_fetch'
    New-Item -ItemType Directory -Path $target -Force | Out-Null
    Copy-Item (Join-Path (Split-Path $helper) '*') $target -Recurse -Force
    # Packaging must include original Python tools, DLLs and assets.
    Invoke-Checked powershell.exe @('-NoProfile','-File',(Join-Path $src 'package_release.ps1'))
    $release = Get-ChildItem 'dist' -Filter 'Feditor-*.zip' | Sort-Object LastWriteTime -Descending | Select-Object -First 1
    if (!$release) { throw 'Pacchetto originale non creato.' }
    $stage = Join-Path $WorkDir ('release-stage-' + [Guid]::NewGuid().ToString('N'))
    Expand-Archive -LiteralPath $release.FullName -DestinationPath $stage
    foreach ($f in @('AVVIA_FEDITOR_STORICO.bat','AVVIA_FEDITOR_STORICO.ps1','LEGGIMI.txt','historical-v1.44-R10.patch')) {
        Copy-Item (Join-Path $PSScriptRoot $f) $stage
    }
    foreach ($f in @('omsi_f4_viewer.exe','omsi_vehicle_ffi.dll','tools\historical\history_fetch\history_fetch.exe')) {
        if (!(Test-Path (Join-Path $stage $f))) { throw "Manca nel pacchetto: $f" }
    }
    $out = Join-Path $PSScriptRoot 'dist-storico'
    New-Item -ItemType Directory -Path $out -Force | Out-Null
    $zip = Join-Path $out 'Feditor-Historical-1.44-R10-Windows-x64.zip'
    Compress-Archive -Path (Join-Path $stage '*') -DestinationPath $zip -Force
    Write-Host "COMPILAZIONE COMPLETATA: $zip"
} finally { Pop-Location }
