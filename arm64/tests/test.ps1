param(
    [string]$Python = "python",
    [string]$Compiler = 'clang.exe'
)
$ErrorActionPreference = 'Stop'
& $Python -B "$PSScriptRoot/check.py" --cc $Compiler
if ($LASTEXITCODE -ne 0) { throw "OneShot PC check of translated C failed ($LASTEXITCODE)" }
& $Python -B "$PSScriptRoot/affinity.py" --cc $Compiler
if ($LASTEXITCODE) {throw "Guest CPU selection failed"}
& $Python -B "$PSScriptRoot/script_dispatch.py"
if ($LASTEXITCODE) {throw "VM jump table verification failed"}
& $Python -B "$PSScriptRoot/fastlookup.py" --cc $Compiler
if ($LASTEXITCODE) {throw "Script lookup verification failed"}
& $Python -B "$PSScriptRoot/fastmemory.py" --cc $Compiler
if ($LASTEXITCODE -ne 0) { throw "OneShot CRT adapter check failed ($LASTEXITCODE)" }
& $Python -B "$PSScriptRoot/fastinflate.py" --cc $Compiler
if ($LASTEXITCODE) {throw "Archive inflate verification failed"}
& $Python -B "$PSScriptRoot/fastbounds.py" --cc $Compiler
if ($LASTEXITCODE) {throw "Plane classification verification failed"}
& $Python -B "$PSScriptRoot/fastfrustum.py" --cc $Compiler
if ($LASTEXITCODE) {throw "BSP box walk verification failed"}
& $Python -B "$PSScriptRoot/direct_upload.py" --cc $Compiler
if ($LASTEXITCODE) {throw "D3D11 upload verification failed"}
foreach ($source in @('controller.c','render/test_lighting.c','frame_clock.cpp')) {
    $out=Join-Path ([IO.Path]::GetTempPath()) ("hr-test-"+[guid]::NewGuid().ToString("N")+".exe")
    try {
        if ($source.EndsWith('.cpp')) {
            & $Compiler --driver-mode=g++ --target=x86_64-w64-windows-gnu -std=c++17 -O2 -static "$PSScriptRoot/$source" -o $out
        } else {
            & $Compiler -std=gnu11 -O2 -fno-strict-aliasing "$PSScriptRoot/$source" -o $out
        }
        if ($LASTEXITCODE) {throw "Compile failed for $source"}
        & $out
        if ($LASTEXITCODE) {throw "Test failed for $source"}
    } finally {
        if (Test-Path -LiteralPath $out) {Remove-Item -LiteralPath $out}
    }
}
