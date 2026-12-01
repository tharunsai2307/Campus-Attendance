@echo off
setlocal
cd /d "%~dp0"

title Campus Attendance and Eligibility Analyzer

echo ==========================================================================
echo   Campus Attendance and Eligibility Analyzer - Launcher
echo ==========================================================================
echo.

echo [INFO] Ensuring no previous server instance is running...
taskkill /F /IM CampusAttendanceServer.exe >nul 2>&1
timeout /t 1 /nobreak >nul

echo [INFO] Building latest C REST API server...
mingw32-make -B server
if errorlevel 1 (
    echo.
    echo [ERROR] Could not overwrite CampusAttendanceServer.exe.
    echo         Please close any open "Campus Attendance Server" window or
    echo         end CampusAttendanceServer.exe in Task Manager, then run this again.
    pause
    exit /b 1
)

if not exist "web\dist\index.html" (
    echo [INFO] Frontend production build not found. Building web\dist...
    pushd web
    if not exist "node_modules" call npm install --no-audit --no-fund
    call npm run build
    popd
    if not exist "web\dist\index.html" (
        echo [ERROR] Frontend build failed.
        pause
        exit /b 1
    )
)

echo [INFO] Starting C REST API server on http://localhost:8080 ...
start "Campus Attendance Server (Port 8080)" cmd /c "CampusAttendanceServer.exe"

timeout /t 2 /nobreak >nul
echo [INFO] Opening http://localhost:8080 in your default browser...
start "" "http://localhost:8080"

echo.
echo [OK] Application launched!
echo      Close the "Campus Attendance Server (Port 8080)" window when you are done.
echo.
pause
