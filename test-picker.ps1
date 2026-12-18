param([string]$CompilerBin = 'C:\mingw64\bin')
$ErrorActionPreference = 'Stop'
Push-Location -LiteralPath $PSScriptRoot
try {
    New-Item -ItemType Directory -Path '.tests' -Force | Out-Null
    & (Join-Path $CompilerBin 'gcc.exe') -std=c11 -Os -Wall -Wextra -Werror -Wno-unused-function -Wno-cast-function-type picker-test.c -o '.tests\picker-test.exe' -static-libgcc -luser32 -lshell32 -ldwmapi -lkernel32
    if ($LASTEXITCODE -ne 0) { throw 'Picker test compilation failed.' }
    & '.tests\picker-test.exe' | Tee-Object -FilePath '.tests\picker-results.txt'
    if ($LASTEXITCODE -ne 0) { throw 'Picker test failed.' }
} finally { Pop-Location }
