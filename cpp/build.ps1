<#
.SYNOPSIS
    Configure, build and test the C++ port with MSVC, Ninja, Qt 6 and vcpkg.

.EXAMPLE
    .\build.ps1                    # release build + tests
    .\build.ps1 -Preset debug      # debug build + tests
    .\build.ps1 -NoTests -Run      # build and start the app

    Defaults: Qt in C:\Qt\6.12.1\msvc2022_64, vcpkg in C:\vcpkg. Override with the
    QT_ROOT and VCPKG_ROOT environment variables.
#>
param(
    [ValidateSet('release', 'debug')] [string] $Preset = 'release',
    [switch] $NoTests,
    [switch] $Run,
    [switch] $Clean
)
$ErrorActionPreference = 'Stop'
Set-Location $PSScriptRoot

if (-not $env:QT_ROOT) { $env:QT_ROOT = 'C:\Qt\6.12.1\msvc2022_64' }
if (-not $env:VCPKG_ROOT) { $env:VCPKG_ROOT = 'C:\vcpkg' }
foreach ($required in @("$env:QT_ROOT\lib\cmake\Qt6\Qt6Config.cmake", "$env:VCPKG_ROOT\scripts\buildsystems\vcpkg.cmake")) {
    if (-not (Test-Path $required)) { throw "Not found: $required (set QT_ROOT / VCPKG_ROOT)" }
}

# Load the MSVC x64 environment once per shell.
if (-not (Get-Command cl.exe -ErrorAction SilentlyContinue)) {
    $vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
    $vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    if (-not $vs) { throw 'Visual Studio with the C++ x64 tools was not found.' }
    $vcvars = Join-Path $vs 'VC\Auxiliary\Build\vcvars64.bat'
    cmd /s /c "`"$vcvars`" >nul && set" | ForEach-Object {
        if ($_ -match '^([^=]+)=(.*)$') { Set-Item -Path "env:$($Matches[1])" -Value $Matches[2] }
    }
}

if ($Clean -and (Test-Path "build\$Preset")) { Remove-Item -Recurse -Force "build\$Preset" }

cmake --preset $Preset
if ($LASTEXITCODE) { exit $LASTEXITCODE }
cmake --build --preset $Preset
if ($LASTEXITCODE) { exit $LASTEXITCODE }
if (-not $NoTests) {
    ctest --preset $Preset
    if ($LASTEXITCODE) { exit $LASTEXITCODE }
}
if ($Run) { & "build\$Preset\XMLuvation.exe" }
