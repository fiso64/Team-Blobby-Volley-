@echo off
rem Builds the game for development on Windows and starts it: the counterpart of run.sh.
rem "run.bat --help" lists the options. Release packages are made by platforms/windows/build-windows.sh.
setlocal EnableExtensions DisableDelayedExpansion
set "ROOT=%~dp0"
set "ROOT=%ROOT:~0,-1%"
set "B=%ROOT%\build\dev-windows"
set "DEPS=%ROOT%\platforms\deps"
set "WHAT=game"
set "BUILD_ONLY="
set "ARGS="

:parse
if "%~1"=="" goto parsed
if "%~1"=="--server" (set "WHAT=server" & shift & goto parse)
if "%~1"=="--test" (set "WHAT=test" & shift & goto parse)
if "%~1"=="--build-only" (set "BUILD_ONLY=1" & shift & goto parse)
if "%~1"=="--" (shift & goto rest)
if "%~1"=="-h" goto help
if "%~1"=="--help" goto help
echo unknown option: %~1 (see --help)
exit /b 2
:rest
if "%~1"=="" goto parsed
set ARGS=%ARGS% %1
shift
goto rest
:parsed

rem the MSYS2 tools: MSYS2_ROOT, else the usual folder
if not defined MSYS2_ROOT set "MSYS2_ROOT=C:\msys64"
if not exist "%MSYS2_ROOT%\usr\bin\bash.exe" (
  echo MSYS2 not found in %MSYS2_ROOT%: install it from https://www.msys2.org or set MSYS2_ROOT
  exit /b 1
)
set "PATH=%MSYS2_ROOT%\mingw64\bin;%MSYS2_ROOT%\usr\bin;%PATH%"
for %%t in (g++ cmake ninja) do if not exist "%MSYS2_ROOT%\mingw64\bin\%%t.exe" (
  echo missing: %%t. In an MSYS2 shell: pacman -S mingw-w64-x86_64-gcc mingw-w64-x86_64-cmake mingw-w64-x86_64-ninja
  exit /b 1
)

if exist "%DEPS%\tinyxml2-9.0.0" if exist "%DEPS%\boost_inc\boost\version.hpp" goto deps_ready
rem Boost headers: the installed package, else unpacked from it without installing it
if defined BOOST_INCLUDE goto fetch
set "BOOST_INCLUDE=%MSYS2_ROOT%\mingw64\include"
if exist "%BOOST_INCLUDE%\boost\version.hpp" goto fetch
set "BOOST_INCLUDE=%DEPS%\boost-msys2\mingw64\include"
if exist "%BOOST_INCLUDE%\boost\version.hpp" goto fetch
echo Boost headers: unpacking the MSYS2 boost package into %DEPS%\boost-msys2
bash -c "set -e; d=$(cygpath -u \"$DEPS\"); mkdir -p \"$d/dl\" \"$d/boost-msys2\"; url=$(pacman -Sp --nodeps --nodeps mingw-w64-x86_64-boost); curl -fL -o \"$d/dl/boost.tar.zst\" \"$url\"; bsdtar -xf \"$d/dl/boost.tar.zst\" -C \"$d/boost-msys2\" mingw64/include/boost"
if errorlevel 1 (
  echo Boost headers not found: in an MSYS2 shell run pacman -S mingw-w64-x86_64-boost, or set BOOST_INCLUDE
  exit /b 1
)
:fetch
bash -c "BOOST_INCLUDE=$(cygpath -u \"$BOOST_INCLUDE\") exec bash \"$(cygpath -u \"$ROOT\")/platforms/fetch-deps.sh\""
if errorlevel 1 exit /b 1
:deps_ready

if not defined BUILD_TYPE set "BUILD_TYPE=RelWithDebInfo"
if not exist "%B%\build.ninja" (
  cmake -S "%ROOT%\platforms\desktop" -B "%B%" -G Ninja -DCMAKE_C_COMPILER=gcc -DCMAKE_CXX_COMPILER=g++ ^
    -DCMAKE_BUILD_TYPE=%BUILD_TYPE% -DCMAKE_POLICY_VERSION_MINIMUM=3.5 || exit /b 1
)
rem half the cores at low priority, so the desktop stays usable
if not defined JOBS set /a "JOBS=(NUMBER_OF_PROCESSORS + 1) / 2"
start "" /b /wait /low cmake --build "%B%" --parallel %JOBS% --target blobby blobby-server team-test
if errorlevel 1 exit /b 1

rem the game reads .\data: the repository's data with the keyboard controls, as the nightly channel
set "R=%B%\run"
if exist "%R%\data" rmdir /s /q "%R%\data"
xcopy /e /i /q /y "%ROOT%\data" "%R%\data" >nul || exit /b 1
if exist "%R%\data\CMakeLists.txt" del "%R%\data\CMakeLists.txt"
copy /y "%ROOT%\platforms\desktop\inputconfig.xml" "%R%\data\inputconfig.xml" >nul || exit /b 1
>"%R%\data\channel.txt" echo nightly

if defined BUILD_ONLY (
  echo built blobby.exe, blobby-server.exe and team-test.exe in %B%\blobby
  exit /b 0
)
cd /d "%R%"
if "%WHAT%"=="server" "%B%\blobby\blobby-server.exe" -n %ARGS%
if "%WHAT%"=="test" "%B%\blobby\team-test.exe" %ARGS%
if "%WHAT%"=="game" start "" /b /wait "%B%\blobby\blobby.exe" %ARGS%
exit /b %ERRORLEVEL%

:help
echo Builds the game for development on Windows and starts it.
echo   run.bat [--build-only] [--server ^| --test] [-- ARGS...]
echo     (no option)   build and start the game
echo     --server      build and start the team server in the foreground (UDP port 1234)
echo     --test        build and run the engine tests (team-test)
echo     --build-only  build blobby, blobby-server and team-test, start nothing
echo Environment variables:
echo   BUILD_TYPE      Debug for a debug build (default: RelWithDebInfo), read by the first build only
echo   JOBS            compile jobs at once (default: half the cores)
echo   MSYS2_ROOT      the MSYS2 folder (default: C:\msys64)
echo   BOOST_INCLUDE   the folder that contains boost (default: from MSYS2)
echo Needs MSYS2 with mingw-w64-x86_64-gcc, -cmake and -ninja. The libraries are downloaded.
exit /b 0
