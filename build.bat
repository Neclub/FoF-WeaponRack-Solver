@echo off
setlocal EnableExtensions
cd /d "%~dp0"

if not exist build mkdir build

set OUT=build\FoF_WeaponRack_Solver.exe
set TEST_OUT=build\test_solver.exe
set TEST_LM=build\test_logmon.exe
set TEST_IMG=build\test_imgenc.exe
set TEST_UPD=build\test_update.exe

where cl >nul 2>&1
if %ERRORLEVEL%==0 goto :compile

set "VCVARS="
if exist "%ProgramFiles%\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat" (
  set "VCVARS=%ProgramFiles%\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat"
)
if exist "%ProgramFiles%\Microsoft Visual Studio\2022\Professional\VC\Auxiliary\Build\vcvars64.bat" (
  set "VCVARS=%ProgramFiles%\Microsoft Visual Studio\2022\Professional\VC\Auxiliary\Build\vcvars64.bat"
)
if exist "%ProgramFiles%\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" (
  set "VCVARS=%ProgramFiles%\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
)

if not defined VCVARS (
  echo.
  echo No Visual Studio C++ compiler found.
  echo Install the Desktop development with C++ workload.
  echo.
  exit /b 1
)

echo Loading Visual Studio build tools...
call "%VCVARS%" >nul

:compile
echo Building icon...
powershell -NoProfile -ExecutionPolicy Bypass -File src\make_icon.ps1 -Source "Icon\Medieval Weapon Rack Trio.png" -Dest "build\FoF_WeaponRack_Solver.ico"
if errorlevel 1 goto :fail

echo Building weapon icons...
powershell -NoProfile -ExecutionPolicy Bypass -File src\make_weapons.ps1 -NoPreview
if errorlevel 1 goto :fail

echo Building with cl...
rc /nologo /fo build\FoF_WeaponRack_Solver.res src\wrc.rc
if errorlevel 1 goto :fail
cl /nologo /O2 /W4 /std:c17 /D_CRT_SECURE_NO_WARNINGS /c /Fo:build\solver.obj src\solver.c
if errorlevel 1 goto :fail
cl /nologo /O2 /W4 /std:c17 /D_CRT_SECURE_NO_WARNINGS /c /Fo:build\logmon.obj src\logmon.c
if errorlevel 1 goto :fail
cl /nologo /O2 /W4 /std:c17 /D_CRT_SECURE_NO_WARNINGS /c /Fo:build\imgenc.obj src\imgenc.c
if errorlevel 1 goto :fail
cl /nologo /O2 /W4 /std:c17 /D_CRT_SECURE_NO_WARNINGS /c /Fo:build\discord.obj src\discord.c
if errorlevel 1 goto :fail
cl /nologo /O2 /W4 /std:c17 /D_CRT_SECURE_NO_WARNINGS /c /Fo:build\update.obj src\update.c
if errorlevel 1 goto :fail
cl /nologo /O2 /W4 /std:c17 /D_CRT_SECURE_NO_WARNINGS /c /Fo:build\app.obj src\app.c
if errorlevel 1 goto :fail
cl /nologo /Fe:%OUT% build\app.obj build\solver.obj build\logmon.obj build\imgenc.obj build\discord.obj build\update.obj build\FoF_WeaponRack_Solver.res /link /SUBSYSTEM:WINDOWS user32.lib gdi32.lib comdlg32.lib comctl32.lib dwmapi.lib uxtheme.lib ole32.lib windowscodecs.lib winhttp.lib shell32.lib
if errorlevel 1 goto :fail

cl /nologo /O2 /W4 /std:c17 /D_CRT_SECURE_NO_WARNINGS /Fe:%TEST_OUT% src\test_solver.c src\solver.c
if errorlevel 1 goto :fail
cl /nologo /O2 /W4 /std:c17 /D_CRT_SECURE_NO_WARNINGS /Fe:%TEST_LM% src\test_logmon.c src\logmon.c
if errorlevel 1 goto :fail
cl /nologo /O2 /W4 /std:c17 /D_CRT_SECURE_NO_WARNINGS /Fe:%TEST_IMG% src\test_imgenc.c src\imgenc.c /link ole32.lib windowscodecs.lib
if errorlevel 1 goto :fail
cl /nologo /O2 /W4 /std:c17 /D_CRT_SECURE_NO_WARNINGS /Fe:%TEST_UPD% src\test_update.c src\update.c src\discord.c /link winhttp.lib
if errorlevel 1 goto :fail
del /q *.obj 2>nul
if exist src\*.obj del /q src\*.obj 2>nul
if exist build\*.obj del /q build\*.obj 2>nul

echo Running solver tests...
%TEST_OUT%
if errorlevel 1 goto :fail
echo Running logmon tests...
%TEST_LM%
if errorlevel 1 goto :fail
echo Running imgenc tests...
%TEST_IMG%
if errorlevel 1 goto :fail
if exist build\test_anim.gif del /q build\test_anim.gif 2>nul
if exist build\test_frame.png del /q build\test_frame.png 2>nul
echo Running update/discord tests...
%TEST_UPD%
if errorlevel 1 goto :fail
echo.
echo Build OK: %OUT%
exit /b 0

:fail
echo Build failed.
exit /b 1
