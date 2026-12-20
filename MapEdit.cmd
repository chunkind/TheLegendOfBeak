@echo off
setlocal
set "client=%~dp0Libraries\Client\Debug\Client.exe"
if not exist "%client%" set "client=%~dp0Libraries\Client\Release\Client.exe"
if not exist "%client%" (
    echo Build Client in Visual Studio first.
    pause
    exit /b 1
)
start "MapEdit" /d "%~dp0Client" "%client%" --mapedit
