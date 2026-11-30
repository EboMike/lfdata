@echo off
setlocal EnableDelayedExpansion

set "CALLER_DIR=%CD%"
set "SCRIPT_DIR=%~dp0"
for %%i in ("%SCRIPT_DIR%..") do set "REPO_ROOT=%%~fi"

set "CONFIG=Release"
set "APP_ARGS="
set "HAS_CALLER_DIR=0"

:parse_args
if "%~1"=="" goto after_args
if /i "%~1"=="debug" (
    set "CONFIG=Debug"
    shift
    goto parse_args
)
if /i "%~1"=="release" (
    set "CONFIG=Release"
    shift
    goto parse_args
)
if /i "%~1"=="--build-config" (
    set "CONFIG=%~2"
    shift
    shift
    goto parse_args
)

if /i "%~1"=="--caller-dir" (
    set "HAS_CALLER_DIR=1"
    call :resolve_path "%~2" RESOLVED_PATH
    set "APP_ARGS=!APP_ARGS! %~1 "!RESOLVED_PATH!""
    shift
    shift
    goto parse_args
)

call :is_path_flag "%~1" IS_PFLAG
if "!IS_PFLAG!"=="1" (
    if not "%~2"=="" (
        call :resolve_path "%~2" RESOLVED_PATH
        set "APP_ARGS=!APP_ARGS! %~1 "!RESOLVED_PATH!""
        shift
        shift
        goto parse_args
    )
)

set "ARG_CUR=%~1"
for %%K in (--config --preferences --lfstats-test-data-dir --lfstats_test_data_dir --test-data-dir --test_data_dir --caller-dir) do (
    set "PREFIX=%%K="
    call :starts_with "!ARG_CUR!" "!PREFIX!" MATCHED
    if "!MATCHED!"=="1" (
        if /i "%%K"=="--caller-dir" set "HAS_CALLER_DIR=1"
        call :strip_prefix "!ARG_CUR!" "!PREFIX!" RAW_VAL
        call :resolve_path "!RAW_VAL!" RESOLVED_PATH
        set "APP_ARGS=!APP_ARGS! %%K="!RESOLVED_PATH!""
        shift
        goto parse_args
    )
)

set "APP_ARGS=!APP_ARGS! %1"
shift
goto parse_args

:after_args
if "!HAS_CALLER_DIR!"=="0" (
    set "APP_ARGS=!APP_ARGS! --caller-dir "!CALLER_DIR!""
)

cd /d "%REPO_ROOT%"

set "EXE_PATH=%REPO_ROOT%\build\%CONFIG%\live_renderer.exe"
if not exist "%EXE_PATH%" (
    echo Executable not found at %EXE_PATH%. Building first...
    call "%REPO_ROOT%\scripts\build_renderer.bat" %CONFIG% renderer
    if errorlevel 1 (
        echo Failed to build live_renderer.
        exit /b 1
    )
)

echo Starting live_renderer...
if defined APP_ARGS (
    "%EXE_PATH%" !APP_ARGS!
) else (
    "%EXE_PATH%"
)
exit /b %ERRORLEVEL%

:is_path_flag
set "%~2=0"
for %%F in (--config --preferences --lfstats-test-data-dir --lfstats_test_data_dir --test-data-dir --test_data_dir) do (
    if /i "%~1"=="%%F" set "%~2=1"
)
goto :eof

:starts_with
set "SW_STR=%~1"
set "SW_PRE=%~2"
set "%~3=0"
for /f "delims=" %%L in ('cmd /c "echo(!SW_PRE!"') do set "SW_CHECK=%%L"
if /i "!SW_STR:~0,9!"=="!SW_PRE!" set "%~3=1"
if /i "!SW_STR:~0,14!"=="!SW_PRE!" set "%~3=1"
if /i "!SW_STR:~0,16!"=="!SW_PRE!" set "%~3=1"
if /i "!SW_STR:~0,22!"=="!SW_PRE!" set "%~3=1"
if /i "!SW_STR:~0,13!"=="!SW_PRE!" set "%~3=1"
goto :eof

:strip_prefix
set "SP_STR=%~1"
set "SP_PRE=%~2"
set "%~3=!SP_STR:*=!"
goto :eof

:resolve_path
set "RAW_P=%~1"
if "!RAW_P!"=="" (
    set "%~2="
    goto :eof
)
if "!RAW_P:~1,1!"==":" (
    for %%F in ("!RAW_P!") do set "%~2=%%~fF"
    goto :eof
)
if "!RAW_P:~0,2!"=="\\" (
    set "%~2=!RAW_P!"
    goto :eof
)
if "!RAW_P:~0,1!"=="\" (
    for %%F in ("!RAW_P!") do set "%~2=%%~fF"
    goto :eof
)
if "!RAW_P:~0,1!"=="/" (
    for %%F in ("!RAW_P!") do set "%~2=%%~fF"
    goto :eof
)
for %%F in ("%CALLER_DIR%\!RAW_P!") do set "%~2=%%~fF"
goto :eof
