@echo off
rem Builds Feditor (Release) into build\Release.
rem Needs: Visual Studio 2022 C++ tools, CMake 3.24+, vcpkg (VCPKG_ROOT) with glfw3 and
rem imgui[glfw-binding,dx12-binding,win32-binding], Rust (cargo).
setlocal
if "%VCPKG_ROOT%"=="" (
    echo Set VCPKG_ROOT to your vcpkg folder first, e.g.  set VCPKG_ROOT=C:\vcpkg
    exit /b 1
)
rem The code includes <imgui_impl_dx12.h> and <imgui_impl_glfw.h>, which vcpkg only
rem installs with imgui's binding features; plain imgui is not enough.
if not exist "%VCPKG_ROOT%\installed\x64-windows\include\imgui_impl_dx12.h" (
    echo Installing imgui with glfw/dx12/win32 bindings via vcpkg...
    "%VCPKG_ROOT%\vcpkg.exe" install "imgui[glfw-binding,dx12-binding,win32-binding]:x64-windows" || exit /b 1
)
if not exist third_party\openOMSI\Cargo.toml (
    echo Fetching the openOMSI submodule...
    git submodule update --init --recursive || exit /b 1
)
rem Feditor's changes on top of the pinned openOMSI commit (patches\README.md); skipped when already applied
git -C third_party\openOMSI apply --check "%~dp0patches\openOMSI-feditor.patch" 2>nul && git -C third_party\openOMSI apply "%~dp0patches\openOMSI-feditor.patch"
cmake -S . -B build -A x64 ^
    -DCMAKE_TOOLCHAIN_FILE="%VCPKG_ROOT%\scripts\buildsystems\vcpkg.cmake" -DVCPKG_TARGET_TRIPLET=x64-windows || exit /b 1
cmake --build build --config Release --target omsi_f4_viewer -- /m > build.log 2>&1
set BUILD_RC=%ERRORLEVEL%
type build.log
if not "%BUILD_RC%"=="0" (
    rem Surface the first error lines as annotations, visible without opening the log
    powershell -NoProfile -Command "Get-Content build.log | Select-String -Pattern 'error' | Select-Object -First 8 | ForEach-Object { Write-Output ('::error::' + $_.Line.Trim()) }"
    exit /b %BUILD_RC%
)
echo.
echo Done: build\Release\omsi_f4_viewer.exe
