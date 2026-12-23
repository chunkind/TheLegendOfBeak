@echo off
setlocal DisableDelayedExpansion
set "protoc=%~dp0protoc.exe"
if not exist "%protoc%" (
    echo GenPackets: Missing compiler "%protoc%". 1>&2
    exit /b 1
)

pushd "%~dp0" || exit /b 1
set "packetDir=%TEMP%\TheLegendOfBeak-protoc-%RANDOM%-%RANDOM%"
mkdir "%packetDir%" || (
    popd
    exit /b 1
)
"%protoc%" --proto_path=. --cpp_out="%packetDir%" Enum.proto Struct.proto Protocol.proto
if errorlevel 1 goto :failed

rem Keep checked-in files and their timestamps when only line endings or trailing spaces differ.
"%SystemRoot%\System32\WindowsPowerShell\v1.0\powershell.exe" -NoProfile -NonInteractive -Command ^
    "$ErrorActionPreference = 'Stop';" ^
    "function Read-GeneratedSource($file) { [IO.File]::ReadAllText($file) -creplace '(?m)[ \t]*\r?$', '' }" ^
    "foreach ($file in 'Enum.pb.h','Enum.pb.cc','Struct.pb.h','Struct.pb.cc','Protocol.pb.h','Protocol.pb.cc') {" ^
    "    $source = Join-Path $env:packetDir $file;" ^
    "    $generated = Read-GeneratedSource $source;" ^
    "    foreach ($project in 'Server\Common','Client','DummyClient') {" ^
    "        $target = Join-Path ('..\..\..\' + $project) $file;" ^
    "        if (![IO.File]::Exists($target) -or (Read-GeneratedSource $target) -cne $generated) {" ^
    "            [IO.File]::Copy($source, $target, $true);" ^
    "        }" ^
    "    }" ^
    "}"
if errorlevel 1 goto :failed
set "result=0"
goto :cleanup

:failed
set "result=1"

:cleanup
for %%F in (Enum.pb.h Enum.pb.cc Struct.pb.h Struct.pb.cc Protocol.pb.h Protocol.pb.cc) do (
    if exist "%packetDir%\%%F" del /q "%packetDir%\%%F"
)
if exist "%packetDir%\" rmdir "%packetDir%"
popd
exit /b %result%
