@echo off
setlocal
rem Use the x64 Native Tools Command Prompt for Visual Studio.
where cl.exe >nul 2>&1
if errorlevel 1 (
  echo Open the x64 Native Tools Command Prompt for Visual Studio and retry. 1>&2
  exit /b 1
)
set "sdk_arg="
if defined VICEHOOK_SDK set sdk_arg="-DVICEHOOK_SDK:PATH=%VICEHOOK_SDK%/."
cmake -S "%~dp0." -B "%~dp0build-ninja" -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON %sdk_arg% %*
if errorlevel 1 exit /b %errorlevel%
cmake --build "%~dp0build-ninja" --parallel
exit /b %errorlevel%
