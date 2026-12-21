@echo off
setlocal EnableExtensions
cd /d "%~dp0"
echo ============================================================
echo BOWTZ TLSR8359 - InkTag App V2 partial port build
 echo Target: TLSR8359F512ET32 / BOWTZ 4.2 inch BWR
 echo ============================================================

powershell.exe -NoLogo -NoProfile -ExecutionPolicy Bypass -File "%~dp0tools\bootstrap_tc32.ps1"
if errorlevel 1 (
  echo.
  echo [ERROR] TC32 build tools bootstrap failed. See messages above.
  exit /b 1
)

set "TC32_INCLUDE=%~dp0tlsr8359\firmware\tc32_windows\tc32-elf\include"
rem GCC on this old TC32 distribution can ignore a relative -I sysroot while
rem resolving nested Newlib headers. Export the absolute sysroot through GCC's
rem documented C include path as a second, independent search mechanism.
set "TC32_INCLUDE_GCC=%TC32_INCLUDE:\=/%"
if not exist "%TC32_INCLUDE%\sys\config.h" (
  echo [ERROR] Missing TC32 sysroot header: "%TC32_INCLUDE%\sys\config.h"
  echo [ERROR] Bootstrap did not install the required sys/config.h file.
  exit /b 2
)
if not exist "%TC32_INCLUDE%\machine\_default_types.h" (
  echo [ERROR] Missing TC32 sysroot header: "%TC32_INCLUDE%\machine\_default_types.h"
  exit /b 2
)

rem Apply to the preflight AND every compiler process spawned by makeit.exe.
set "C_INCLUDE_PATH=%TC32_INCLUDE%;%C_INCLUDE_PATH%"
set "CPATH=%TC32_INCLUDE%;%CPATH%"

echo [TC32] Newlib sysroot (absolute): %TC32_INCLUDE%
echo [TC32] GCC include environment C_INCLUDE_PATH is configured.

pushd "%~dp0tlsr8359\firmware"
if not exist makeit.exe (
  echo [ERROR] makeit.exe missing after bootstrap.
  popd
  exit /b 1
)
rem Preflight the exact compiler with an absolute forward-slash path. -v prints
rem GCC's real include search list; -H shows the actual headers opened. The
rem generated .i file is checked for both nested Newlib headers, not just the
rem existence of source files on disk.
set "TC32_PROBE=%TEMP%\bowtz_tc32_header_probe_%RANDOM%.c"
set "TC32_PROBE_OUT=%TEMP%\bowtz_tc32_header_probe_%RANDOM%.i"
> "%TC32_PROBE%" echo #include ^<stdint.h^>
>> "%TC32_PROBE%" echo #include ^<sys/config.h^>
>> "%TC32_PROBE%" echo #include ^<machine/_default_types.h^>
tc32_windows\bin\tc32-elf-gcc.exe -v -H -E -I"%TC32_INCLUDE_GCC%" -isystem "%TC32_INCLUDE_GCC%" "%TC32_PROBE%" -o "%TC32_PROBE_OUT%"
if errorlevel 1 (
  echo [ERROR] TC32 GCC cannot preprocess Newlib headers even with absolute -I and C_INCLUDE_PATH.
  echo [ERROR] See the GCC include search list above. Expected: "%TC32_INCLUDE%"
  del "%TC32_PROBE%" 2>nul
  del "%TC32_PROBE_OUT%" 2>nul
  popd
  exit /b 3
)
findstr /I /C:"sys/config.h" /C:"sys\config.h" "%TC32_PROBE_OUT%" >nul
if errorlevel 1 (
  echo [ERROR] Preprocessor completed but did not include sys/config.h from the Newlib sysroot.
  del "%TC32_PROBE%" 2>nul
  del "%TC32_PROBE_OUT%" 2>nul
  popd
  exit /b 4
)
findstr /I /C:"machine/_default_types.h" /C:"machine\_default_types.h" "%TC32_PROBE_OUT%" >nul
if errorlevel 1 (
  echo [ERROR] Preprocessor completed but did not include machine/_default_types.h.
  del "%TC32_PROBE%" 2>nul
  del "%TC32_PROBE_OUT%" 2>nul
  popd
  exit /b 4
)
del "%TC32_PROBE%" 2>nul
del "%TC32_PROBE_OUT%" 2>nul
echo [TC32] Newlib stdint/sys/config/machine header preflight: PASS

call makeit.exe
set BUILD_RC=%ERRORLEVEL%
popd
if not "%BUILD_RC%"=="0" (
  echo [ERROR] TC32 build failed with exit code %BUILD_RC%.
  exit /b %BUILD_RC%
)

if not exist "%~dp0tlsr8359\firmware\BOWTZ_ESL.bin" (
  echo [ERROR] Compiler returned success but BOWTZ_ESL.bin was not found.
  exit /b 2
)

python "%~dp0tools\check_telink_ota_bin.py" "%~dp0tlsr8359\firmware\BOWTZ_ESL.bin"
if errorlevel 1 (
  echo [ERROR] OTA image validation failed. Do NOT flash this BIN.
  exit /b 3
)

echo.
echo [OK] OTA-ready image: tlsr8359\firmware\BOWTZ_ESL.bin
echo [IMPORTANT] OTA transport is implemented; target hardware behavior still needs validation.
echo If the running tag already has this compatible Telink Legacy OTA service, upload this BIN over BLE.
echo Only tags without the compatible OTA service need a one-time wired SWire migration.
exit /b 0
