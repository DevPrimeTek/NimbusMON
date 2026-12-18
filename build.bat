@echo off
rem Compileaza NimbusMON cu MSVC (Visual Studio 2022 sau Build Tools, componenta "Desktop development with C++").
rem   build.bat          -> build\NimbusMON.exe
rem   build.bat setup    -> build\NimbusMON.exe + build\NimbusMON-Setup.exe (instalatorul contine aplicatia)
setlocal
cd /d "%~dp0"
where cl >nul 2>nul
if not errorlevel 1 goto :have_cl
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
for /f "usebackq tokens=*" %%i in (`call "%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VS=%%i"
if not defined VS echo Nu am gasit Visual Studio / Build Tools cu C++.& exit /b 1
call "%VS%\VC\Auxiliary\Build\vcvars64.bat" >nul 2>nul || exit /b 1
:have_cl
if not exist build\obj\app mkdir build\obj\app
if not exist build\obj\setup mkdir build\obj\setup
set CFLAGS=/nologo /std:c++17 /utf-8 /O1 /Os /GL /Gy /GS /EHsc /MT /W3 /DNDEBUG

rc /nologo /fo build\obj\app\app.res src\app.rc || exit /b 1
cl %CFLAGS% /Fo:build\obj\app\ src\*.cpp build\obj\app\app.res ^
   /link /LTCG /OPT:REF /OPT:ICF /SUBSYSTEM:WINDOWS /MANIFEST:EMBED /OUT:build\NimbusMON.exe ^
   /DELAYLOAD:d2d1.dll /DELAYLOAD:dwrite.dll /DELAYLOAD:winhttp.dll /DELAYLOAD:pdh.dll /DELAYLOAD:iphlpapi.dll /DELAYLOAD:dwmapi.dll /DELAYLOAD:shell32.dll /DELAYLOAD:ole32.dll /DELAYLOAD:wevtapi.dll /DELAYLOAD:comdlg32.dll /DELAYLOAD:wlanapi.dll delayimp.lib ^
   d2d1.lib dwrite.lib pdh.lib iphlpapi.lib winhttp.lib psapi.lib wbemuuid.lib oleaut32.lib setupapi.lib wevtapi.lib comdlg32.lib wlanapi.lib ^
   user32.lib gdi32.lib shell32.lib advapi32.lib ole32.lib dwmapi.lib
if errorlevel 1 exit /b 1
echo OK: build\NimbusMON.exe
if /i not "%1"=="setup" exit /b 0

rc /nologo /fo build\obj\setup\setup.res installer\setup.rc || exit /b 1
cl %CFLAGS% /Fo:build\obj\setup\ installer\setup.cpp build\obj\setup\setup.res ^
   /link /LTCG /OPT:REF /OPT:ICF /SUBSYSTEM:WINDOWS /MANIFEST:EMBED /MANIFESTUAC:"level='asInvoker' uiAccess='false'" /OUT:build\NimbusMON-Setup.exe ^
   user32.lib shell32.lib advapi32.lib ole32.lib comctl32.lib
if errorlevel 1 exit /b 1
echo OK: build\NimbusMON-Setup.exe
