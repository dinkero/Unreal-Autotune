@echo off
REM ============================================================================
REM  Build and Install Unreal Autotune VST3 for FL Studio
REM  Right-click -> Run as administrator (only first time for mklink)
REM  
REM  After first install: just rebuild in VS and remove+re-add plugin in mixer.
REM ============================================================================

cd /d "%~dp0"

set "LOGFILE=%~dp0error-logs.txt"

echo ======================================== > "%LOGFILE%"
echo  Build Log - %date% %time% >> "%LOGFILE%"
echo ======================================== >> "%LOGFILE%"
echo. >> "%LOGFILE%"

REM ===== STEP 1: Pull =====
echo [1/3] Pulling latest code...
echo [1/3] Pulling... >> "%LOGFILE%"
git pull origin main >> "%LOGFILE%" 2>&1
echo. >> "%LOGFILE%"

REM ===== STEP 2: Find MSBuild and Build =====
echo [2/3] Building...
echo [2/3] Building... >> "%LOGFILE%"

set "MSBUILD="
for /f "usebackq tokens=*" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -requires Microsoft.Component.MSBuild -find MSBuild\**\Bin\amd64\MSBuild.exe 2^>nul`) do set "MSBUILD=%%i"
if not defined MSBUILD for /f "usebackq tokens=*" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -requires Microsoft.Component.MSBuild -find MSBuild\**\Bin\MSBuild.exe 2^>nul`) do set "MSBUILD=%%i"

if not defined MSBUILD (
    echo ERROR: MSBuild not found >> "%LOGFILE%"
    goto :done
)

set "SOLUTION=%~dp0Builds\VisualStudio2026\Unreal Autotune.sln"
if not exist "%SOLUTION%" (
    echo ERROR: Solution not found. Open .jucer in Projucer first. >> "%LOGFILE%"
    goto :done
)

"%MSBUILD%" "%SOLUTION%" /t:Build /p:Configuration=Debug /p:Platform=x64 /m /verbosity:minimal >> "%LOGFILE%" 2>&1
if errorlevel 1 (
    echo BUILD FAILED >> "%LOGFILE%"
    echo BUILD FAILED
    goto :done
)
echo Build OK >> "%LOGFILE%"
echo Build OK!

REM ===== Copy ALL vcpkg DLLs to VST3 bundle (so FL Studio finds them) =====
echo Copying vcpkg DLLs to VST3 bundle... >> "%LOGFILE%"
set "VST3BIN=%~dp0Builds\VisualStudio2026\x64\Debug\VST3\Unreal Autotune.vst3\Contents\x86_64-win"

if exist "%VST3BIN%" (
    REM Copy from vcpkg debug bin (for Debug builds)
    if exist "C:\vcpkg\installed\x64-windows\debug\bin" (
        for %%f in ("C:\vcpkg\installed\x64-windows\debug\bin\*.dll") do (
            copy /Y "%%f" "%VST3BIN%\" >> "%LOGFILE%" 2>&1
        )
        echo Copied vcpkg debug DLLs >> "%LOGFILE%"
    )
    REM Also try release bin as fallback
    if exist "C:\vcpkg\installed\x64-windows\bin" (
        for %%f in ("C:\vcpkg\installed\x64-windows\bin\*.dll") do (
            copy /Y "%%f" "%VST3BIN%\" >> "%LOGFILE%" 2>&1
        )
        echo Copied vcpkg release DLLs >> "%LOGFILE%"
    )

    echo Files in VST3 bundle: >> "%LOGFILE%"
    dir "%VST3BIN%" /b >> "%LOGFILE%" 2>&1
) else (
    echo WARNING: VST3 bundle dir not found >> "%LOGFILE%"
)
echo. >> "%LOGFILE%"

REM ===== STEP 3: Remove old link, pause for FL rescan, create new link =====
echo [3/3] Installing VST3 link...

set "SOURCE=%~dp0Builds\VisualStudio2026\x64\Debug\VST3\Unreal Autotune.vst3"
set "DEST=%ProgramFiles%\Common Files\VST3\Unreal Autotune.vst3"

REM Remove existing link/folder
if exist "%DEST%" (
    echo Removing old VST3 link... >> "%LOGFILE%"
    rmdir "%DEST%" 2>nul
    if exist "%DEST%" rmdir /s /q "%DEST%" 2>nul
    echo Old link removed. >> "%LOGFILE%"

    echo.
    echo ========================================
    echo  Old plugin REMOVED from VST3 folder.
    echo  Go to FL Studio and RESCAN PLUGINS now
    echo  so Unreal Autotune disappears from the list.
    echo ========================================
    echo.
    echo Press any key AFTER rescanning in FL Studio...
    pause
)

REM Create new junction link
mklink /J "%DEST%" "%SOURCE%" >> "%LOGFILE%" 2>&1
if errorlevel 1 (
    echo LINK FAILED - run as admin >> "%LOGFILE%"
    goto :done
)
echo New link created. >> "%LOGFILE%"

echo. >> "%LOGFILE%"
echo SUCCESS >> "%LOGFILE%"
echo.
echo ========================================
echo  New plugin INSTALLED!
echo  Go to FL Studio and RESCAN PLUGINS
echo  to load the fresh version.
echo ========================================

:done
echo --- End --- >> "%LOGFILE%"

REM Push log to 'logs' branch
git stash --include-untracked >nul 2>&1
git checkout logs >nul 2>&1 || git checkout -b logs >nul 2>&1
git add "%LOGFILE%" >nul 2>&1
git commit -m "log %date% %time%" >nul 2>&1
git push origin logs >nul 2>&1
git checkout main >nul 2>&1
git stash pop >nul 2>&1

pause
