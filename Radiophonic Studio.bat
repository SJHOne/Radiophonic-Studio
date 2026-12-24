@echo off
rem Starts the tape bench app. Works from any folder, or through a shortcut.
set "APP=%~dp0build\full\RadiophonicStudioApp_artefacts\Release\Radiophonic Studio.exe"
if not exist "%APP%" (
    echo The app has not been built yet. See "Build and test" in README.md.
    echo Expected it at: %APP%
    pause
    exit /b 1
)
start "" "%APP%"
