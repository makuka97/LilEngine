param(
    [ValidateSet("test", "build", "run", "release", "web", "clean")]
    [string]$Task = "run"
)

$ErrorActionPreference = "Stop"

if ($Task -eq "clean") {
    if (Test-Path "build") { Remove-Item -Recurse -Force "build" }
    Write-Host "Cleaned build directory." -ForegroundColor Cyan
    exit 0
}

$RaylibSrc = "C:\raylib\raylib\src"
if ($env:RAYLIB_PATH -and (Test-Path $env:RAYLIB_PATH)) {
    $RaylibSrc = $env:RAYLIB_PATH
}

New-Item -ItemType Directory -Force -Path "build" | Out-Null

$CommonFlags = @("-std=c11", "-O2", "-Wall", "-Wextra", "-Isrc")
$AppSources = @(
    "src/main.c",
    "src/sim.c",
    "src/terrain.c",
    "src/player.c",
    "src/water.c",
    "src/foliage.c",
    "src/animals.c",
    "src/atmosphere.c",
    "src/touch_controls.c",
    "src/audio_synth.c",
    "src/weather.c",
    "src/survival.c"
)

function Ensure-DesktopGcc {
    if (-not (Get-Command gcc -ErrorAction SilentlyContinue)) {
        if (Test-Path "C:\raylib\w64devkit\bin\gcc.exe") {
            $env:PATH = "C:\raylib\w64devkit\bin;$env:PATH"
        } else {
            Write-Error "gcc not found. Add MinGW/w64devkit bin folder to PATH."
        }
    }
}

function Invoke-Tests {
    Ensure-DesktopGcc
    Write-Host "[Phase 9] Compiling full regression test runner..." -ForegroundColor Cyan
    $TestSources = @(
        "tests/test_runner.c",
        "src/sim.c",
        "src/terrain.c",
        "src/player.c",
        "src/water.c",
        "src/foliage.c",
        "src/animals.c",
        "src/atmosphere.c",
        "src/touch_controls.c",
        "src/audio_synth.c",
        "src/weather.c",
        "src/survival.c"
    )
    & gcc @CommonFlags -DHEADLESS_TEST @TestSources -o build/tests.exe -lm
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

    Write-Host "[Phase 9] Running automated suite..." -ForegroundColor Cyan
    & .\build\tests.exe
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
}

function Invoke-Build {
    Ensure-DesktopGcc
    Write-Host "[Desktop] Compiling wilderness.exe..." -ForegroundColor Cyan
    $RaylibFlags = @("-I$RaylibSrc", "-L$RaylibSrc")
    $LinkFlags = @("-lraylib", "-lopengl32", "-lgdi32", "-lwinmm")
    & gcc @CommonFlags @RaylibFlags @AppSources -o build/wilderness.exe @LinkFlags
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    Write-Host "Build succeeded: build\wilderness.exe" -ForegroundColor Green
}

function Invoke-Release {
    Ensure-DesktopGcc
    New-Item -ItemType Directory -Force -Path "build/release" | Out-Null
    Write-Host "[Release] Compiling standalone desktop release..." -ForegroundColor Cyan
    $RaylibFlags = @("-I$RaylibSrc", "-L$RaylibSrc")
    $RelFlags = @("-std=c11", "-O3", "-s", "-DNDEBUG", "-Wall", "-Wextra", "-Isrc")
    $LinkFlags = @("-lraylib", "-lopengl32", "-lgdi32", "-lwinmm", "-mwindows")
    & gcc @RelFlags @RaylibFlags @AppSources -o build/release/wilderness.exe @LinkFlags
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

    if (Test-Path "assets") {
        Copy-Item -Path "assets" -Destination "build/release/assets" -Recurse -Force
    }
    Write-Host "Release ready: build\release\wilderness.exe (with assets/)" -ForegroundColor Green
}

function Invoke-Web {
    if (-not (Get-Command emcc -ErrorAction SilentlyContinue)) {
        $Candidates = @(
            "C:\emsdk",
            "C:\raylib\emsdk",
            "$env:USERPROFILE\emsdk"
        )
        $Found = $false
        foreach ($dir in $Candidates) {
            if (Test-Path "$dir\emsdk_env.ps1") {
                Write-Host "[Web] Activating Emscripten from $dir..." -ForegroundColor Cyan
                & "$dir\emsdk_env.ps1" | Out-Null
                $Found = $true
                break
            }
        }
        if (-not $Found -and -not (Get-Command emcc -ErrorAction SilentlyContinue)) {
            Write-Error "Emscripten (emcc) not found. Install emsdk to C:\emsdk or run emsdk_env.ps1 first."
        }
    }

    $WebLibDir = "build/web_lib"
    $WebRaylibA = "$WebLibDir/libraylib.a"
    if (-not (Test-Path $WebRaylibA)) {
        New-Item -ItemType Directory -Force -Path $WebLibDir | Out-Null
        Write-Host "[Web] Building WebGL 2.0 libraylib.a (one-time cache)..." -ForegroundColor Cyan
        $RaylibModules = @("rcore", "rshapes", "rtextures", "rtext", "rmodels", "utils", "raudio")
        $ObjFiles = @()
        foreach ($mod in $RaylibModules) {
            $cFile = "$RaylibSrc/$mod.c"
            $oFile = "$WebLibDir/$mod.o"
            if (Test-Path $cFile) {
                & emcc -c $cFile -o $oFile -Os -Wall -DPLATFORM_WEB -DGRAPHICS_API_OPENGL_ES3 "-I$RaylibSrc" "-I$RaylibSrc/external/glfw/include"
                if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
                $ObjFiles += $oFile
            }
        }
        & emar rcs $WebRaylibA @ObjFiles
        if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    }

    New-Item -ItemType Directory -Force -Path "build/web" | Out-Null
    Write-Host "[Web] Compiling WebAssembly build..." -ForegroundColor Cyan
    $WebFlags = @(
        "-std=c11", "-O2", "-Wall", "-Wextra",
        "-DPLATFORM_WEB", "-DGRAPHICS_API_OPENGL_ES3",
        "-Isrc", "-I$RaylibSrc",
        "-s", "USE_GLFW=3",
        "-s", "MIN_WEBGL_VERSION=2",
        "-s", "MAX_WEBGL_VERSION=2",
        "-s", "ALLOW_MEMORY_GROWTH=1",
        "-s", "INITIAL_MEMORY=67108864",
        "--shell-file", "web/shell.html"
    )
    if (Test-Path "assets") {
        $WebFlags += @("--preload-file", "assets")
    }

    & emcc @WebFlags @AppSources $WebRaylibA -o "build/web/index.html"
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

    $ZipPath = "build/wilderness_web.zip"
    if (Test-Path $ZipPath) { Remove-Item -Force $ZipPath }
    Compress-Archive -Path "build/web/*" -DestinationPath $ZipPath
    Write-Host "WebAssembly build & itch.io zip ready: $ZipPath" -ForegroundColor Green
}

switch ($Task) {
    "test"    { Invoke-Tests }
    "build"   { Invoke-Tests; Invoke-Build }
    "run"     { Invoke-Tests; Invoke-Build; & .\build\wilderness.exe }
    "release" { Invoke-Tests; Invoke-Release }
    "web"     { Invoke-Tests; Invoke-Web }
}
