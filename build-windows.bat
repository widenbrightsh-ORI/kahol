@echo off
rem KAHOL: builds the VST3 plug-in and the standalone app on 64-bit Windows.
rem Needs Visual Studio, or the free "Build Tools for Visual Studio", with "Desktop development with C++".
rem Nothing is installed system-wide. Downloads go into this folder. Safe to run again at any time.

setlocal EnableExtensions
cd /d "%~dp0"
set "ROOT=%CD%"
set "LOG=%ROOT%\build-windows.log"
set "WHY=Unknown error."

set "JUCE_TAG=9.0.5"
set "CMAKE_VER=4.4.5"
set "CMAKE_SHA=326c826486d46a23cf9d5a1c9ee3a567d427bdd02c4a34071937a2a675cff004"

echo KAHOL build for Windows
echo Folder: %ROOT%
if not exist "%ROOT%\CMakeLists.txt" goto notextracted
echo KAHOL build started %DATE% %TIME% > "%LOG%"

rem Windows limits paths to 260 characters and the build uses long ones, so the folder has to sit near the drive root.
set "PROBE=%ROOT%"
set /a LEN=0
:lenloop
if not defined PROBE goto lendone
set "PROBE=%PROBE:~1%"
set /a LEN+=1
goto lenloop
:lendone
if %LEN% GTR 60 goto longpath

echo.
echo [1/5] Visual Studio C++ tools
set "VSDIR="
pushd "%ProgramFiles(x86)%\Microsoft Visual Studio\Installer" 2>nul
if errorlevel 1 goto novs
for /f "delims=" %%I in ('vswhere.exe -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath 2^>nul') do set "VSDIR=%%I"
popd
if not defined VSDIR goto novs
echo Found: %VSDIR%

echo.
echo [2/5] CMake
set "CMAKE="
call :try_cmake "%VSDIR%\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
if not defined CMAKE for /f "delims=" %%I in ('where cmake 2^>nul') do call :try_cmake "%%I"
if not defined CMAKE call :try_cmake "%ROOT%\tools\cmake-%CMAKE_VER%-windows-x86_64\bin\cmake.exe"
if not defined CMAKE call :download_cmake
if not defined CMAKE goto fail
echo Using: %CMAKE%
"%CMAKE%" --version

echo.
echo [3/5] JUCE %JUCE_TAG%
if exist "%ROOT%\JUCE\CMakeLists.txt" goto have_juce
where git >nul 2>nul
if errorlevel 1 goto juce_zip
echo Downloading the JUCE framework with git from github.com/juce-framework/JUCE, about 130 MB, into the JUCE folder next to this file.
git clone --depth 1 --branch %JUCE_TAG% https://github.com/juce-framework/JUCE.git "%ROOT%\JUCE"
if errorlevel 1 goto juce_fail
goto have_juce
:juce_zip
echo Downloading the JUCE framework from github.com/juce-framework/JUCE, about 100 MB, into the JUCE folder next to this file.
if not exist "%ROOT%\tools" mkdir "%ROOT%\tools"
curl.exe -fL --retry 3 -o "%ROOT%\tools\juce.zip" "https://github.com/juce-framework/JUCE/archive/refs/tags/%JUCE_TAG%.zip"
if errorlevel 1 goto juce_fail
echo Unpacking...
tar.exe -xf "%ROOT%\tools\juce.zip" -C "%ROOT%"
if errorlevel 1 goto juce_fail
ren "%ROOT%\JUCE-%JUCE_TAG%" JUCE
if errorlevel 1 goto juce_fail
del "%ROOT%\tools\juce.zip"
:have_juce
findstr /c:"JUCE VERSION %JUCE_TAG% " "%ROOT%\JUCE\CMakeLists.txt" >nul
if errorlevel 1 goto juce_wrong
echo JUCE %JUCE_TAG% is ready.

echo.
echo [4/5] Building. This takes several minutes the first time.
"%CMAKE%" -S "%ROOT%" -B "%ROOT%\build" -A x64 -DKAHOL_COPY_AFTER_BUILD=OFF
if errorlevel 1 goto configure_fail
"%CMAKE%" --build "%ROOT%\build" --config Release --parallel
if errorlevel 1 goto compile_fail

echo.
echo [5/5] Collecting the results
set "VST3=%ROOT%\build\Kahol_artefacts\Release\VST3\KAHOL.vst3"
set "EXE=%ROOT%\build\Kahol_artefacts\Release\Standalone\KAHOL.exe"
set "DIST=%ROOT%\dist"
set "WHY=The VST3 plug-in was not produced."
if not exist "%VST3%\" goto fail
set "WHY=The standalone app was not produced."
if not exist "%EXE%" goto fail
if not exist "%DIST%" mkdir "%DIST%"
set "WHY=The results could not be copied to the dist folder."
robocopy "%VST3%" "%DIST%\KAHOL.vst3" /E /NFL /NDL /NJH /NJS /NP >nul
if errorlevel 8 goto fail
copy /y "%EXE%" "%DIST%\KAHOL.exe" >nul
if errorlevel 1 goto fail

>"%DIST%\README.txt" echo KAHOL for Windows, 64-bit
>>"%DIST%\README.txt" echo.
>>"%DIST%\README.txt" echo KAHOL.exe   The standalone app. Double-click it. Open Options, then Audio/MIDI Settings,
>>"%DIST%\README.txt" echo             choose your audio interface, ASIO if it has a driver, and untick Mute audio input.
>>"%DIST%\README.txt" echo             Play with headphones.
>>"%DIST%\README.txt" echo.
>>"%DIST%\README.txt" echo KAHOL.vst3  The plug-in. Copy this whole folder into
>>"%DIST%\README.txt" echo             C:\Program Files\Common Files\VST3
>>"%DIST%\README.txt" echo             and rescan plug-ins in your DAW.
>>"%DIST%\README.txt" echo.
>>"%DIST%\README.txt" echo Windows may warn that the publisher is unknown, because these files are not code-signed.
>>"%DIST%\README.txt" echo Built with JUCE under the AGPLv3 licence. The source code is the KAHOL-plugin project folder
>>"%DIST%\README.txt" echo that these files were built from. Ask whoever sent them to you for it.

rem A zip of the results, ready to pass on to other Windows users.
pushd "%DIST%"
if exist KAHOL-windows.zip del KAHOL-windows.zip
tar.exe -a -c -f KAHOL-windows.zip KAHOL.exe KAHOL.vst3 README.txt
if errorlevel 1 echo Note: the zip for sharing could not be created. The files in the dist folder are still fine.
popd

rem Installing the plug-in for all users only works when this file was started with "Run as administrator".
set "INSTALLED="
robocopy "%DIST%\KAHOL.vst3" "%CommonProgramFiles%\VST3\KAHOL.vst3" /E /NFL /NDL /NJH /NJS /NP >nul 2>nul
if not errorlevel 8 set "INSTALLED=1"

echo.
echo KAHOL_BUILD_RESULT=OK
echo KAHOL_BUILD_RESULT=OK >> "%LOG%"
echo.
echo Results are in: %DIST%
echo   KAHOL.exe           the standalone app, double-click to run
echo   KAHOL.vst3          the plug-in
echo   KAHOL-windows.zip   both of them, ready to send to other Windows users
echo.
if defined INSTALLED echo The plug-in was also installed in %CommonProgramFiles%\VST3. Rescan plug-ins in your DAW.
if not defined INSTALLED echo To use the plug-in in a DAW, copy the KAHOL.vst3 folder into %CommonProgramFiles%\VST3 and rescan plug-ins.
start "" explorer "%DIST%"
echo.
pause
exit /b 0

rem ---------------------------------------------------------------- helpers

:try_cmake
rem Accepts the CMake at %1 when it exists and is version 3.22 or newer.
if defined CMAKE exit /b 0
if not exist "%~1" exit /b 0
set "CMV="
for /f "tokens=3" %%V in ('""%~1" --version"') do if not defined CMV set "CMV=%%V"
if not defined CMV exit /b 0
set "CMA=0"
set "CMB=0"
for /f "tokens=1,2 delims=." %%A in ("%CMV%") do set "CMA=%%A" & set "CMB=%%B"
if not defined CMA set "CMA=0"
if not defined CMB set "CMB=0"
if %CMA% GTR 3 set "CMAKE=%~1"
if %CMA% EQU 3 if %CMB% GEQ 22 set "CMAKE=%~1"
exit /b 0

:download_cmake
echo CMake 3.22 or newer was not found.
echo Downloading CMake %CMAKE_VER%, 54 MB, from github.com/Kitware/CMake into the tools folder next to this file.
if not exist "%ROOT%\tools" mkdir "%ROOT%\tools"
set "WHY=CMake could not be downloaded. Check the internet connection and run this file again."
curl.exe -fL --retry 3 -o "%ROOT%\tools\cmake.zip" "https://github.com/Kitware/CMake/releases/download/v%CMAKE_VER%/cmake-%CMAKE_VER%-windows-x86_64.zip"
if errorlevel 1 exit /b 1
set "WHY=The downloaded CMake file does not match its published checksum."
set "HASH="
for /f "skip=1 delims=" %%H in ('certutil -hashfile "%ROOT%\tools\cmake.zip" SHA256') do if not defined HASH set "HASH=%%H"
if not defined HASH exit /b 1
set "HASH=%HASH: =%"
if /i not "%HASH%"=="%CMAKE_SHA%" exit /b 1
echo Unpacking...
set "WHY=CMake could not be unpacked."
tar.exe -xf "%ROOT%\tools\cmake.zip" -C "%ROOT%\tools"
if errorlevel 1 exit /b 1
del "%ROOT%\tools\cmake.zip"
set "WHY=The downloaded CMake does not run."
call :try_cmake "%ROOT%\tools\cmake-%CMAKE_VER%-windows-x86_64\bin\cmake.exe"
exit /b 0

rem ---------------------------------------------------------------- failures

:notextracted
echo.
echo The project files are not next to this file.
echo Extract the whole KAHOL-plugin folder from the zip first, then run build-windows.bat from inside it.
echo.
pause
exit /b 1

:longpath
set "WHY=This folder's path is too long for the build. Move the KAHOL-plugin folder to C:\KAHOL-plugin and run this file again."
goto fail

:novs
echo.
echo The Visual Studio C++ tools were not found.
echo Install the free "Build Tools for Visual Studio" from
echo     https://visualstudio.microsoft.com/downloads/
echo and tick "Desktop development with C++" in its installer. It is a download of several GB.
echo Then run this file again.
set "WHY=The Visual Studio C++ tools are not installed."
goto fail

:juce_fail
set "WHY=JUCE could not be downloaded or unpacked. Check the internet connection and run this file again."
goto fail

:juce_wrong
set "WHY=The JUCE folder is not version %JUCE_TAG%. Move the JUCE folder away and run this file again."
goto fail

:configure_fail
echo Saving the error to build-windows.log
"%CMAKE%" -S "%ROOT%" -B "%ROOT%\build" -A x64 -DKAHOL_COPY_AFTER_BUILD=OFF >> "%LOG%" 2>&1
set "WHY=CMake could not set up the project."
goto fail

:compile_fail
echo Saving the error to build-windows.log
"%CMAKE%" --build "%ROOT%\build" --config Release >> "%LOG%" 2>&1
set "WHY=The code did not compile."
goto fail

:fail
echo.
echo BUILD FAILED: %WHY%
echo BUILD FAILED: %WHY% >> "%LOG%"
echo KAHOL_BUILD_RESULT=FAILED >> "%LOG%"
echo The log is saved in: %LOG%
echo.
pause
exit /b 1
