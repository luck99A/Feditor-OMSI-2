@echo off
rem Builds Feditor (Release) into build\Release.
rem Needs: Visual Studio 2022 C++ tools, CMake 3.24+, vcpkg (VCPKG_ROOT) with glfw3 and
rem imgui[glfw-binding,dx12-binding,win32-binding], Rust (cargo).
rem Every stage's output is captured; on failure the first error lines are echoed
rem as ::error:: annotations so the cause is visible on the Actions run page
rem even without opening the detailed log.
setlocal
if "%VCPKG_ROOT%"=="" (
    echo ::error::Set VCPKG_ROOT to your vcpkg folder first, e.g. set VCPKG_ROOT=C:\vcpkg
    exit /b 1
)
rem The code includes <imgui_impl_dx12.h> and <imgui_impl_glfw.h>, which vcpkg only
rem installs with imgui's binding features; plain imgui is not enough.
if exist "%VCPKG_ROOT%\installed\x64-windows\include\imgui_impl_dx12.h" goto have_bindings
echo Installing imgui with glfw/dx12/win32 bindings via vcpkg...
"%VCPKG_ROOT%\vcpkg.exe" install "imgui[glfw-binding,dx12-binding,win32-binding]:x64-windows" --recurse > vcpkg-bindings.log 2>&1
set STAGE_RC=%ERRORLEVEL%
type vcpkg-bindings.log
if "%STAGE_RC%"=="0" goto have_bindings
call :annotate vcpkg-bindings.log
exit /b %STAGE_RC%
:have_bindings
if not exist third_party\openOMSI\Cargo.toml (
    echo Fetching the openOMSI submodule...
    git submodule update --init --recursive || exit /b 1
)
rem Feditor's changes on top of the pinned openOMSI commit (patches\README.md); skipped when already applied
git -C third_party\openOMSI apply --check "%~dp0patches\openOMSI-feditor.patch" 2>nul && git -C third_party\openOMSI apply "%~dp0patches\openOMSI-feditor.patch"
echo Configuring with CMake...
cmake -S . -B build -A x64 -DCMAKE_TOOLCHAIN_FILE="%VCPKG_ROOT%\scripts\buildsystems\vcpkg.cmake" -DVCPKG_TARGET_TRIPLET=x64-windows > cmake-configure.log 2>&1
set STAGE_RC=%ERRORLEVEL%
type cmake-configure.log
if "%STAGE_RC%"=="0" goto configured
call :annotate cmake-configure.log
exit /b %STAGE_RC%
:configured
echo Building Release...
cmake --build build --config Release --target omsi_f4_viewer -- /m > build.log 2>&1
set STAGE_RC=%ERRORLEVEL%
type build.log
if "%STAGE_RC%"=="0" goto built
call :annotate build.log
exit /b %STAGE_RC%
:built
echo.
echo Done: build\Release\omsi_f4_viewer.exe
exit /b 0

rem Echo the first error-looking lines of %1 as ::error:: annotations;
rem if none match, echo its last lines instead.
:annotate
powershell -NoProfile -Command "$all = Get-Content '%~1'; $sel = @($all | Select-String -Pattern 'error|failed|fatal' | Select-Object -First 8); if ($sel.Count -eq 0) { $sel = @($all | Select-Object -Last 8) }; $sel | ForEach-Object { Write-Output ('::error::' + $_.ToString().Trim()) }"
goto :eof
