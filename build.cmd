@echo off
rem build.cmd: builds voxup.exe with clang (LLVM, MinGW target).
rem clang must be on the PATH, or set LLVM_ENV to a .cmd that puts it there (and sets CLANG_FLAGS if needed).
rem
rem   build.cmd       voxup with ComfyUI only
rem   build.cmd sd    voxup with the built-in engine too (stable-diffusion.cpp, Vulkan). Set SDCPP to its source folder
rem                   and SDCPP_BUILD to its CMake build folder (built with -DSD_VULKAN=ON -DGGML_OPENMP=OFF), and
rem                   VULKAN_SDK to the Vulkan SDK. See README.md, "The built-in engine".
rem
rem   OUTEXE  where the exe goes (default: voxup.exe beside this file); e.g. set OUTEXE=work\voxup-test.exe for a test
rem           build while voxup.exe is open.
rem   OBJDIR  the object files' folder (default: obj beside this file); a test build should use its own.
rem A voxup.exe that is running (open) is never overwritten: the build stops and says so.
setlocal
if defined LLVM_ENV call "%LLVM_ENV%"
if not defined OUTEXE set "OUTEXE=%~dp0voxup.exe"
if not defined OBJDIR set "OBJDIR=%~dp0obj"
for %%F in ("%OUTEXE%") do set "OUTEXE=%%~fF"
for %%F in ("%OBJDIR%") do set "OBJDIR=%%~fF"
if exist "%OUTEXE%" (
  2>nul (call ) >> "%OUTEXE%" || (echo %OUTEXE% is open or locked: close it, or set OUTEXE to another file & exit /b 1)
)
cd /d "%~dp0src"
if not exist "%OBJDIR%" mkdir "%OBJDIR%"
set W=-O2 -Wall -Wextra -Wno-missing-field-initializers -Wno-unused-function -Wno-c23-extensions
rem the third-party code, without our warnings: every build (nuklear_gdi.h carries voxup's marked patches)
clang %CLANG_FLAGS% -O2 -w -c -o "%OBJDIR%\nk_impl.o" nk_impl.c || exit /b 1
rem GUICy (third_party\guicy.h), the same way: the window's other face (voxup --face guicy), CPU drawing only
clang %CLANG_FLAGS% -O2 -w -c -o "%OBJDIR%\gy_impl.o" gy_impl.c || exit /b 1
if /i not "%1"=="sd" (
  clang %CLANG_FLAGS% %W% -mwindows -static -o "%OUTEXE%" pick.c shrink.c upright.c vlog.c embed.c nk_ext.c "%OBJDIR%\nk_impl.o" "%OBJDIR%\gy_impl.o" -lwinhttp -lbcrypt -lgdi32 -luser32 -lmsimg32 -lshell32 -lole32 -lcomdlg32 -lkernel32 -lm || exit /b 1
  echo built %OUTEXE%
  exit /b 0
)
if not defined SDCPP (echo set SDCPP to the stable-diffusion.cpp source folder & exit /b 1)
if not defined SDCPP_BUILD (echo set SDCPP_BUILD to its build folder & exit /b 1)
if not defined VULKAN_SDK (echo set VULKAN_SDK to the Vulkan SDK folder & exit /b 1)
set B=%SDCPP_BUILD%
clang %CLANG_FLAGS% %W% -DVOXUP_SD "-I%SDCPP%\include" -c -o "%OBJDIR%\pick-sd.o" pick.c || exit /b 1
clang %CLANG_FLAGS% %W% -c -o "%OBJDIR%\shrink.o" shrink.c || exit /b 1
clang %CLANG_FLAGS% %W% -c -o "%OBJDIR%\vlog.o" vlog.c || exit /b 1
clang %CLANG_FLAGS% %W% -c -o "%OBJDIR%\upright.o" upright.c || exit /b 1
clang %CLANG_FLAGS% %W% -c -o "%OBJDIR%\embed.o" embed.c || exit /b 1
clang %CLANG_FLAGS% %W% -c -o "%OBJDIR%\nk_ext.o" nk_ext.c || exit /b 1
clang++ %CLANG_FLAGS% -O2 -mwindows -static -o "%OUTEXE%" "%OBJDIR%\pick-sd.o" "%OBJDIR%\shrink.o" "%OBJDIR%\vlog.o" "%OBJDIR%\upright.o" "%OBJDIR%\embed.o" "%OBJDIR%\nk_ext.o" "%OBJDIR%\nk_impl.o" "%OBJDIR%\gy_impl.o" ^
  "%B%\libstable-diffusion.a" "%B%\ggml\src\ggml.a" "%B%\ggml\src\ggml-cpu.a" "%B%\ggml\src\ggml-vulkan\ggml-vulkan.a" "%B%\ggml\src\ggml-base.a" ^
  "%VULKAN_SDK%\Lib\vulkan-1.lib" -Wl,--delayload=vulkan-1.dll -ldelayimp -lpthread -lwinspool -lshell32 -lole32 -loleaut32 -luuid -lcomdlg32 -ladvapi32 ^
  -lwinhttp -lbcrypt -lgdi32 -luser32 -lmsimg32 -lshell32 -lole32 -lcomdlg32 -lkernel32 -lm || exit /b 1
echo built %OUTEXE% with the built-in engine
