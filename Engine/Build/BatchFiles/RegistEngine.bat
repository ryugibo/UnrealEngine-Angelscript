@rem Copyright ryugibo. All Rights Reserved.

@echo off
setlocal enabledelayedexpansion

pushd "%~dp0.."
set "JSON_FILE=%CD%\Build.version"
popd

set "TMP_FILE=%TEMP%\ue_%RANDOM%.txt"

powershell -NoProfile -Command ^
    "$JSON = Get-Content -LiteralPath '%JSON_FILE%' | ConvertFrom-Json; " ^
    "Set-Content -Path '%TMP_FILE%' -Value \"$($JSON.MajorVersion).$($JSON.MinorVersion).$($JSON.PatchVersion)-Angelscript\""

set /p NAME=<%TMP_FILE%

del %TMP_FILE%

echo NAME=%NAME%

set "FLAG_REGIST=1"

if "%~1"=="/clean" (
	set "FLAG_REGIST=0"
	shift
)

if "%~1"=="/name" (
	set "NAME=%~2"
	shift
)

set "FULL_PATH=%~dp0"
set "TARGET=\Engine\Build\BatchFiles\"

set "ENGINE_PATH=!FULL_PATH:%TARGET%=!"
set "ENGINE_PATH=!ENGINE_PATH:\=/!"

set "ROOT_KEY=HKCU\Software\Epic Games\Unreal Engine\Builds"

for /f "tokens=1 delims= " %%A in ('reg query "%ROOT_KEY%" 2^>nul ^| findstr /i "%ENGINE_PATH%"') do (
    set "FOUND_KEY=%%A"
)

if defined FOUND_KEY (
	reg delete "%ROOT_KEY%" /v %FOUND_KEY% /f > NUL 2>&1
) 

reg delete "HKCU\Software\Epic Games\Unreal Engine\Builds" /v %NAME% /f > NUL 2>&1

if "%FLAG_REGIST%"=="1" (
	reg add "%ROOT_KEY%" /v %NAME% /t REG_SZ /d %ENGINE_PATH% /f > NUL 2>&1
)

