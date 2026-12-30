@echo off
rem Builds Feditor (Release) into build\Release.
rem Needs: Visual Studio 2022 C++ tools, CMake 3.24+, vcpkg (VCPKG_ROOT) with glfw3 and imgui, Rust (cargo).
setlocal
if "%VCPKG_ROOT%"=="" (
    echo Set VCPKG_ROOT to your vcpkg folder first, e.g.  set VCPKG_ROOT=C:\vcpkg
    exit /b 1
)
if not exist third_party\openOMSI\Cargo.toml (
    echo Fetching the openOMSI submodule...
    git submodule update --init --recursive || exit /b 1
)
rem Feditor's changes on top of the pinned openOMSI commit (patches\README.md); skipped when already applied
git -C third_party\openOMSI apply --check "%~dp0patches\openOMSI-feditor.patch" 2>nul && git -C third_party\openOMSI apply "%~dp0patches\openOMSI-feditor.patch"
rem No -G generator: CMake picks the newest Visual Studio installed. Pinning
rem "Visual Studio 17 2022" fails on GitHub's windows-latest runner, which
rem now ships Visual Studio 2026 and no longer has VS 2022.
cmake -S . -B build -A x64 ^
    -DCMAKE_TOOLCHAIN_FILE="%VCPKG_ROOT%\scripts\buildsystems\vcpkg.cmake" -DVCPKG_TARGET_TRIPLET=x64-windows || exit /b 1
cmake --build build --config Release --target omsi_f4_viewer -- /m || exit /b 1
echo.
echo Done: build\Release\omsi_f4_viewer.exe
