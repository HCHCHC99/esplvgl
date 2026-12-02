@echo off
setlocal

rem Clean stale build caches for every ESP-IDF project under this folder.
rem A copied/moved project keeps old absolute paths in build\CMakeCache.txt,
rem which makes CMake refuse to build. Deleting build forces a clean regeneration.

set "ROOT=%~dp0"
echo Cleaning build caches under "%ROOT%" ...
echo.

set FOUND=0
for /d %%D in ("%ROOT%*") do (
    if exist "%%D\CMakeLists.txt" (
        set FOUND=1
        echo   [project] %%~nxD
        if exist "%%D\build" (
            echo         remove build
            rd /s /q "%%D\build"
        )
        if exist "%%D\.cache" (
            echo         remove .cache
            rd /s /q "%%D\.cache"
        )
    )
)

echo.
if "%FOUND%"=="0" (
    echo No ESP-IDF project found.
) else (
    echo Done. You can rebuild now.
)
pause
