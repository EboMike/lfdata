<#
.SYNOPSIS
    Runs the live_renderer application.

.DESCRIPTION
    Launches the compiled live_renderer executable with optional configuration arguments.
    Automatically ensures the binary is compiled and up to date before launching.
    Passes through any additional command line options (e.g. --lfstats-test-mode) to the binary.
    Relative paths in command line arguments and referenced config files are resolved
    relative to the directory from which this script is invoked.

.PARAMETER Config
    Build configuration to run: 'Release' (default) or 'Debug'.

.PARAMETER ConfigFile
    Path to the main YAML configuration file (passed via --config).

.PARAMETER NoBuild
    If specified, skips rebuilding and launches the existing binary immediately.

.PARAMETER ExtraArgs
    Additional command line arguments passed directly down to the live_renderer executable.
#>
[CmdletBinding(PositionalBinding = $false)]
param (
    [string]$Config = 'Release',
    [string]$ConfigFile = '',
    [switch]$NoBuild,
    [Parameter(ValueFromRemainingArguments = $true)]
    [string[]]$ExtraArgs
)

$ErrorActionPreference = 'Stop'
$callerDir = (Get-Location).Path
$repoRoot = (Get-Item $PSScriptRoot).Parent.FullName

function Resolve-CallerPath {
    param (
        [string]$PathValue,
        [string]$BaseDir
    )
    if ([string]::IsNullOrWhiteSpace($PathValue)) {
        return $PathValue
    }
    if ([System.IO.Path]::IsPathRooted($PathValue)) {
        return [System.IO.Path]::GetFullPath($PathValue)
    }
    return [System.IO.Path]::GetFullPath((Join-Path $BaseDir $PathValue))
}

$pathFlags = @(
    '--config',
    '--preferences',
    '--lfstats-test-data-dir',
    '--lfstats_test_data_dir',
    '--test-data-dir',
    '--test_data_dir',
    '--caller-dir'
)

$argsList = [System.Collections.Generic.List[string]]::new()
$hasCallerDir = $false

if ($ConfigFile -ne '') {
    $argsList.Add('--config')
    $argsList.Add((Resolve-CallerPath -PathValue $ConfigFile -BaseDir $callerDir))
}

if ($null -ne $ExtraArgs) {
    for ($i = 0; $i -lt $ExtraArgs.Count; $i++) {
        $arg = $ExtraArgs[$i]
        if ($arg -ieq 'debug') {
            $Config = 'Debug'
        } elseif ($arg -ieq 'release') {
            $Config = 'Release'
        } elseif ($pathFlags -contains $arg.ToLowerInvariant()) {
            if ($arg.ToLowerInvariant() -eq '--caller-dir') {
                $hasCallerDir = $true
            }
            $argsList.Add($arg)
            if ($i + 1 -lt $ExtraArgs.Count) {
                $i++
                $argsList.Add((Resolve-CallerPath -PathValue $ExtraArgs[$i] -BaseDir $callerDir))
            }
        } else {
            $matchedEquals = $false
            foreach ($flag in $pathFlags) {
                $prefix = "$flag="
                if ($arg.StartsWith($prefix, [System.StringComparison]::OrdinalIgnoreCase)) {
                    if ($flag -eq '--caller-dir') {
                        $hasCallerDir = $true
                    }
                    $rawVal = $arg.Substring($prefix.Length)
                    $resolvedVal = Resolve-CallerPath -PathValue $rawVal -BaseDir $callerDir
                    $argsList.Add("$flag=$resolvedVal")
                    $matchedEquals = $true
                    break
                }
            }
            if (-not $matchedEquals) {
                $argsList.Add($arg)
            }
        }
    }
}

if (-not $hasCallerDir) {
    $argsList.Add('--caller-dir')
    $argsList.Add($callerDir)
}

Set-Location $repoRoot

$exePath = "$repoRoot\build\$Config\live_renderer.exe"
if (-not $NoBuild -or -not (Test-Path $exePath)) {
    Write-Host "Ensuring live_renderer ($Config) is up to date..." -ForegroundColor Cyan
    & "$PSScriptRoot\build_renderer.ps1" -Config $Config -Target live_renderer
    if ($LASTEXITCODE -ne 0) {
        Write-Error "Failed to build live_renderer."
        exit 1
    }
}

Write-Host "Starting live_renderer from $exePath..." -ForegroundColor Green
& $exePath @argsList
exit $LASTEXITCODE
