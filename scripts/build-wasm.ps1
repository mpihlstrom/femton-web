$ErrorActionPreference = "Stop"

$emsdkEnv = "C:\emsdk\emsdk_env.ps1"
if (-not (Get-Command em++ -ErrorAction SilentlyContinue)) {
    if (Test-Path $emsdkEnv) {
        & $emsdkEnv | Out-Null
    } else {
        throw "em++ not found and C:\emsdk\emsdk_env.ps1 does not exist."
    }
}

$root = Split-Path -Parent $PSScriptRoot
$wasmSrc = Join-Path $root "wasm\src"
$wasmInc = Join-Path $root "wasm\include"
$outDir = Join-Path $root "public"
New-Item -ItemType Directory -Force -Path $outDir | Out-Null

$sources = @(
    "common/color.cpp",
    "common/common.cpp",
    "complex/canvas.cpp",
    "complex/complex.cpp",
    "complex/config.cpp",
    "complex/contour.cpp",
    "complex/edge.cpp",
    "complex/equations.cpp",
    "complex/image_mesh.cpp",
    "complex/moveconcur.cpp",
    "complex/moveconsec.cpp",
    "complex/movekinetic.cpp",
    "complex/node.cpp",
    "complex/trigon.cpp",
    "camera.cpp",
    "state.cpp",
    "util.cpp",
    "tool/tools.cpp",
    "globals.cpp",
    "wasm_api.cpp"
) | ForEach-Object { Join-Path $wasmSrc $_ }

$outJs = Join-Path $outDir "femton.js"

$flags = @(
    "-O3",
    "-std=c++17",
    "-I$wasmSrc",
    "-I$wasmInc",
    "-DWASM_BUILD",
    "-Wno-unused-variable",
    "-Wno-unused-but-set-variable",
    "-Wno-sign-compare",
    "-sMODULARIZE=1",
    "-sEXPORT_ES6=1",
    "-sEXPORT_NAME=createFemtonModule",
    "-sALLOW_MEMORY_GROWTH=1",
    "-sINITIAL_MEMORY=134217728",
    "-sEXPORTED_FUNCTIONS=['_malloc','_free']",
    "-sEXPORTED_RUNTIME_METHODS=['HEAPU8','HEAPF32','HEAP32','HEAPU32']",
    "-o", $outJs
)

Write-Host "Compiling femton WASM core..."
& em++ @sources @flags
if ($LASTEXITCODE -ne 0) {
    throw "em++ failed with exit code $LASTEXITCODE"
}
Write-Host "Built $outJs and femton.wasm successfully."
