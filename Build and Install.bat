@echo off
REM ============================================================================
REM  Build and Install Unreal Autotune VST3 for FL Studio
REM  Right-click -> Run as administrator
REM ============================================================================

cd /d "%~dp0"

echo.
echo ========================================
echo  Unreal Autotune - Build and Install
echo ========================================
echo.

REM --- Step 1: Pull latest changes from git ---
echo [1/4] Pulling latest code from git...
git pull origin main
if errorlevel 1 (
    echo WARNING: git pull failed. Continuing with local code...
)
echo.

REM --- Step 2: Find MSBuild ---
echo [2/4] Locating MSBuild...

set "MSBUILD="

REM Try VS 2026 first
for /f "usebackq tokens=*" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -requires Microsoft.Component.MSBuild -find MSBuild\**\Bin\MSBuild.exe 2^>nul`) do (
    set "MSBUILD=%%i"
)

if not defined MSBUILD (
    REM Fallback: try common paths
    if exist "C:\Program Files\Microsoft Visual Studio\2026\Community\MSBuild\Current\Bin\MSBuild.exe" (
        set "MSBUILD=C:\Program Files\Microsoft Visual Studio\2026\Community\MSBuild\Current\Bin\MSBuild.exe"
    ) else if exist "C:\Program Files\Microsoft Visual Studio\2022\Community\MSBuild\Current\Bin\MSBuild.exe" (
        set "MSBUILD=C:\Program Files\Microsoft Visual Studio\2022\Community\MSBuild\Current\Bin\MSBuild.exe"
    )
)

if not defined MSBUILD (
    echo ERROR: MSBuild not found. Install Visual Studio with C++ workload.
    goto :finish
)

echo Found: %MSBUILD%
echo.

REM --- Step 3: Build the VST3 plugin ---
echo [3/4] Building Unreal Autotune (Release x64)...

set "SOLUTION=%~dp0Builds\VisualStudio2026\Unreal Autotune.sln"

if not exist "%SOLUTION%" (
    echo ERROR: Solution file not found at:
    echo   %SOLUTION%
    echo.
    echo Open "Unreal Autotune.jucer" in Projucer and save it to generate
    echo the Visual Studio project, then run this script again.
    goto :finish
)

"%MSBUILD%" "%SOLUTION%" /t:Build /p:Configuration=Debug /p:Platform=x64 /m /verbosity:minimal
if errorlevel 1 (
    echo.
    echo ERROR: Build failed! Check the errors above.
    goto :finish
)
echo.
echo Build succeeded!
echo.

REM --- Step 4: Install VST3 to FL Studio ---
echo [4/4] Installing VST3 to FL Studio plugin folder...

set "SOURCE=%~dp0Builds\VisualStudio2026\x64\Debug\VST3\Unreal Autotune.vst3"
set "DEST=%ProgramFiles%\Common Files\VST3"

if not exist "%SOURCE%" (
    echo ERROR: Built VST3 not found at:
    echo   %SOURCE%
    echo Something went wrong with the build.
    goto :finish
)

if exist "%DEST%\Unreal Autotune.vst3" (
    echo Removing existing plugin...
    rmdir "%DEST%\Unreal Autotune.vst3" 2>nul
    if exist "%DEST%\Unreal Autotune.vst3" rmdir /s /q "%DEST%\Unreal Autotune.vst3"
)

mklink /J "%DEST%\Unreal Autotune.vst3" "%SOURCE%"
if errorlevel 1 (
    echo.
    echo LINK FAILED. Make sure you right-click this .bat and "Run as administrator"
    goto :finish
)

echo.
echo ========================================
echo  SUCCESS! Plugin built and installed.
echo ========================================
echo.
echo In FL Studio:
echo   1. Go to: Channels ^> Add one ^> More plugins...
echo   2. Click "Manage plugins" (bottom-left)
echo   3. Click "Start scan" or find "Unreal Autotune" 
echo   4. If it was previously errored, right-click it ^> "Rescan"
echo   5. Add it to a mixer insert as an effect
echo.

:finish
echo.
pause
