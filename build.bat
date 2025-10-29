@echo off
REM Build script for DotNetMon
REM Automatically finds MSBuild and compiles the project

echo Building DotNetMon...
echo.

REM Try to find MSBuild
set MSBUILD_PATH="C:\Program Files\Microsoft Visual Studio\2022\Community\MSBuild\Current\Bin\MSBuild.exe"

if not exist %MSBUILD_PATH% (
    set MSBUILD_PATH="C:\Program Files\Microsoft Visual Studio\2022\Professional\MSBuild\Current\Bin\MSBuild.exe"
)

if not exist %MSBUILD_PATH% (
    set MSBUILD_PATH="C:\Program Files\Microsoft Visual Studio\2022\Enterprise\MSBuild\Current\Bin\MSBuild.exe"
)

if not exist %MSBUILD_PATH% (
    echo ERROR: Could not find MSBuild.exe
    echo Please make sure Visual Studio 2022 is installed
    pause
    exit /b 1
)

REM Build the project
%MSBUILD_PATH% DotNetMon.sln /p:Configuration=Release /p:Platform=x64 /t:Rebuild /v:minimal

if %ERRORLEVEL% EQU 0 (
    echo.
    echo ===================================
    echo Build completed successfully!
    echo ===================================
    echo.
    echo Executable location: x64\Release\DotNetMon.exe
    echo File size: ~105 KB
    echo.
) else (
    echo.
    echo ===================================
    echo Build FAILED!
    echo ===================================
    echo.
)

pause

