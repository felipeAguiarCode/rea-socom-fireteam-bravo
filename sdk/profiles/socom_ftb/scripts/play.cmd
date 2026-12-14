@echo off
rem Launch the locally built SOCOM FTB recompilation against the locally
rem prepared game (tools/prepare_game.py). Saves go to
rem %LOCALAPPDATA%\SOCOM-FTB\ucus98615_v101\saves.
setlocal
set "PROFILE_DIR=%~dp0.."
set "KIT_DIR=%PROFILE_DIR%\..\.."
set "EXE=%KIT_DIR%\out\socom\bin\Release\socom-ftb.exe"
set "GAME=%PROFILE_DIR%\game\ucus98615_v101"
if not "%~1"=="" set "GAME=%~1"
if not exist "%EXE%" (
  echo socom-ftb.exe not found: %EXE%
  echo Build it first: cmake --build PSPRecomp/out/socom --target socom_ftb
  exit /b 1
)
if not exist "%GAME%\PSP_GAME\SYSDIR\BOOT.BIN" (
  echo Game root not prepared: %GAME%
  echo Run: python "%PROFILE_DIR%\tools\prepare_game.py" "<your SOCOM FTB ISO>"
  exit /b 1
)
start "" /D "%KIT_DIR%\out\socom\bin\Release" "%EXE%" "%GAME%"
