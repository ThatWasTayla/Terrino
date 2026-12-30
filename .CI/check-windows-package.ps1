# SPDX-FileCopyrightText: 2026 Terrino contributors
#
# SPDX-License-Identifier: CC0-1.0

# Fails if the folder that gets zipped lacks a file Terrino needs.
# Needs dumpbin, so run it from a Visual Studio developer prompt.
param (
    [string] $InstallDir = "Terrino"
)

$ErrorActionPreference = "Stop"
$missing = @()

# Files that are started or loaded by name, so no import list mentions them
foreach ($file in "Terrino.exe", "platforms/qwindows.dll", "support/media/ffmpeg.exe", "support/media/ffprobe.exe") {
    if (!(Test-Path -PathType Leaf "$InstallDir/$file")) {
        $missing += $file
    }
}

# Libraries that Windows itself doesn't come with. Build machines may have
# them installed, so finding them in System32 doesn't count.
$notWindows = '^(lib(ssl|crypto)-|Qt6|msvcp|vcruntime|concrt)'

# Everything Terrino.exe loads at startup, plus what those libraries load.
# libmpv is left out: it's optional, and needs a graphics driver (Vulkan) that
# build machines don't have.
$binaries = @(Get-Item "$InstallDir/*.dll", "$InstallDir/Terrino.exe", "$InstallDir/platforms/*.dll", "$InstallDir/support/media/*.exe" -Exclude "libmpv-2.dll" -ErrorAction SilentlyContinue)
foreach ($binary in $binaries) {
    $output = dumpbin /NOLOGO /DEPENDENTS $binary.FullName
    if ($LASTEXITCODE -ne 0) {
        throw "dumpbin failed for $($binary.Name)"
    }
    $deps = $output -match '^\s+\S+\.dll\s*$' | ForEach-Object { $_.Trim() }
    foreach ($dll in $deps) {
        if ($dll -match '^(api|ext)-ms-' -or (Test-Path "$InstallDir/$dll")) {
            continue
        }
        if ($dll -match $notWindows -or !(Test-Path "$Env:SystemRoot/System32/$dll")) {
            $missing += "$dll (needed by $($binary.Name))"
        }
    }
}

if ($missing.Count -gt 0) {
    Write-Error "Missing from ${InstallDir}:`n$($missing -join "`n")"
    exit 1
}

Write-Output "All needed files are there ($($binaries.Count) programs and libraries checked)."
