@echo off
REM Link the build folder to FL Studio's VST3 folder so FL loads the plugin
REM directly from the build - no copying. Rebuild in VS and FL uses the new build.
REM Right-click this file -> Run as administrator.

cd /d "%~dp0"

set "SOURCE=%~dp0Builds\VisualStudio2026\x64\Debug\VST3\Unreal Autotune.vst3"
set "DEST=%ProgramFiles%\Common Files\VST3"

echo.
echo Build folder: %SOURCE%
echo FL Studio sees: %DEST%\Unreal Autotune.vst3 ^(link to build^)
echo.

if not exist "%SOURCE%" (
    echo ERROR: Plugin folder not found.
    echo Build the project in Visual Studio first ^(Debug, x64^).
    echo If you use VS 2022, edit this .bat and change VisualStudio2026 to VisualStudio2022.
    goto :finish
)

if exist "%DEST%\Unreal Autotune.vst3" (
    echo Removing existing folder or link...
    rmdir "%DEST%\Unreal Autotune.vst3" 2>nul
    if exist "%DEST%\Unreal Autotune.vst3" rmdir /s /q "%DEST%\Unreal Autotune.vst3"
)

echo Creating link so FL Studio loads from build folder...
mklink /J "%DEST%\Unreal Autotune.vst3" "%SOURCE%"
if errorlevel 1 (
    echo.
    echo LINK FAILED. Right-click this .bat -^> "Run as administrator"
    goto :finish
)

echo.
echo Done. FL Studio will load the plugin from the build folder.
echo After each rebuild, FL uses the new build automatically. Rescan plugins once.

:finish
echo.
pause
