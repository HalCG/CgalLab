@echo off
setlocal
REM Portable w64devkit — CGAL via vcpkg OR manual Downloads\cgal_deps
set "W64DEVKIT=%USERPROFILE%\Downloads\w64devkit"
if not "%~1"=="" set "W64DEVKIT=%~1"

if not exist "%W64DEVKIT%\bin\g++.exe" (
  echo [ERROR] g++.exe not found: %W64DEVKIT%\bin
  exit /b 1
)

set "PATH=%W64DEVKIT%\bin;%PATH%"
cd /d "%~dp0"

echo Using: %W64DEVKIT%
g++ --version | findstr /i "g++"
cmake --version | findstr /i "version"

if not exist build_mingw mkdir build_mingw

REM Prefer manual cgal_deps if present (avoids MinGW boost-winapi vcpkg failures)
set "CGAL_DEPS=%USERPROFILE%\Downloads\cgal_deps"
set "CMAKE_EXTRA="

if exist "%CGAL_DEPS%\CGAL-6.0.1\include\CGAL\Surface_mesh.h" if exist "%CGAL_DEPS%\boost_1_86_0\boost\version.hpp" (
  echo Manual CGAL/Boost: %CGAL_DEPS%
  cmake -S . -B build_mingw -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release ^
    -DCGAL_DEPS_ROOT="%CGAL_DEPS%"
  if errorlevel 1 exit /b 1
  goto :build
)

REM Fallback: vcpkg
set "VCPKG_ROOT=%USERPROFILE%\Downloads\vcpkg_cgal"
if not exist "%VCPKG_ROOT%\scripts\buildsystems\vcpkg.cmake" set "VCPKG_ROOT=%USERPROFILE%\Downloads\vcpkg"
set "VCPKG_CMAKE=%VCPKG_ROOT%\scripts\buildsystems\vcpkg.cmake"
if not exist "%VCPKG_CMAKE%" (
  echo [ERROR] Neither manual cgal_deps nor vcpkg toolchain found.
  echo Unpack CGAL-6.0.1 + boost_1_86_0 under %CGAL_DEPS%
  echo or: vcpkg install cgal:x64-mingw-dynamic
  exit /b 1
)

echo Toolchain: %VCPKG_CMAKE%
set "VCPKG_DEFAULT_HOST_TRIPLET=x64-mingw-dynamic"
cmake -S . -B build_mingw -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release ^
  -DCMAKE_TOOLCHAIN_FILE="%VCPKG_CMAKE%" ^
  -DVCPKG_TARGET_TRIPLET=x64-mingw-dynamic ^
  -DVCPKG_HOST_TRIPLET=x64-mingw-dynamic
if errorlevel 1 exit /b 1

:build
cmake --build build_mingw -j %NUMBER_OF_PROCESSORS%
if errorlevel 1 exit /b 1

echo.
echo OK: build_mingw\CgalLab.exe
echo OK: build_mingw\CgalLabSmoke.exe
endlocal
