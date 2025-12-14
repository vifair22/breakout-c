param(
    [string]$Config = $env:CONFIG
)

$ErrorActionPreference = "Stop"

if (-not $Config) {
    $Config = "Release"
}

$scriptDir = Split-Path -Parent $MyInvocation.MyCommand.Definition
Push-Location $scriptDir
try {
    $buildDir = Join-Path $scriptDir "build"
    $cache = Join-Path $buildDir "CMakeCache.txt"

    if (-not (Test-Path $cache)) {
        cmake -S $scriptDir -B $buildDir
    }

    cmake --build $buildDir --config $Config
}
finally {
    Pop-Location
}
