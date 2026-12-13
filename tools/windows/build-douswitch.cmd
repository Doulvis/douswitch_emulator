@echo off
rem Compile Douswitch avec clang-cl + Ninja (Visual Studio 2026 Build Tools)
call "C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars64.bat" || exit /b 1
set "PATH=C:\Program Files\CMake\bin;%LOCALAPPDATA%\Microsoft\WinGet\Links;%PATH%"
if not defined VULKAN_SDK for /d %%D in ("C:\VulkanSDK\*") do set "VULKAN_SDK=%%D"
set "PATH=%VULKAN_SDK%\Bin;%PATH%"
cd /d "%~dp0..\.." || exit /b 1
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER=clang-cl -DCMAKE_CXX_COMPILER=clang-cl -DYUZU_TESTS=OFF || exit /b 1
cmake --build build || exit /b 1
echo BUILD OK
