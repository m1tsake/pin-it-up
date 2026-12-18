param([string]$CompilerBin = 'C:\mingw64\bin', [string]$ProductFolder = '..\Pin it up-build')
$ErrorActionPreference = 'Stop'
Set-Location -LiteralPath $PSScriptRoot
$product = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot $ProductFolder))
$utilityPath = Join-Path $product 'Pin it up.exe'
if (@(Get-Process -Name 'Pin it up','置顶助手','pin-worker32' -ErrorAction SilentlyContinue).Count) {
    throw '请先从托盘退出正在运行的 Pin it up 或旧版置顶助手，再执行集成测试。'
}
if (!(Test-Path -LiteralPath $utilityPath)) { throw '请先执行 build.ps1。' }
$testFolder = Join-Path $PSScriptRoot '.tests'
New-Item -ItemType Directory -Path $testFolder -Force | Out-Null
function Run([string]$Tool, [string[]]$Arguments) {
    & (Join-Path $CompilerBin $Tool) @Arguments
    if ($LASTEXITCODE -ne 0) { throw "$Tool failed ($LASTEXITCODE)" }
}
$extraImports = @{
    user32 = @('RegisterClassW@4','CreateWindowExW@48','DefWindowProcW@16','SendMessageW@16',
        'GetTopWindow@4','GetWindow@8','AppendMenuW@16','GetMenuState@12','SetWindowPos@28','DestroyWindow@4')
    kernel32 = @('GetTickCount@0','Sleep@4')
    msvcrt = @('fopen','fprintf','fflush','fclose')
}
foreach ($name in $extraImports.Keys) {
    $definition = Join-Path $testFolder "$name.def"
    @("LIBRARY $name.dll",'EXPORTS') + $extraImports[$name] | Set-Content -LiteralPath $definition -Encoding ascii
    Run 'dlltool.exe' @('-m','i386','-f','--32','-k','-d',$definition,'-l',(Join-Path $testFolder "$name.a"))
}
Run 'gcc.exe' @('-std=c11','-Os','-Wall','-Wextra','-Wno-unused-function','integration-test.c',
    '-o',(Join-Path $testFolder 'test-x64.exe'),'-static-libgcc','-luser32','-lkernel32')
Run 'gcc.exe' @('-m32','-nostdlib','-std=c11','-Os','-Wall','-Wextra','-Wno-unused-function',
    'integration-test.c','-o',(Join-Path $testFolder 'test-x86.exe'),'-Wl,--entry,_PinTestEntry',
    '-Wl,--subsystem,windows','.build\libuser32.a','.build\libkernel32.a',
    (Join-Path $testFolder 'user32.a'),(Join-Path $testFolder 'kernel32.a'),(Join-Path $testFolder 'msvcrt.a'))
foreach ($architecture in @('x64','x86')) {
    $utility = Start-Process -FilePath $utilityPath -WindowStyle Hidden -PassThru
    try {
        Start-Sleep -Milliseconds 700
        $test = Start-Process -FilePath (Join-Path $testFolder "test-$architecture.exe") `
            -WorkingDirectory $testFolder -WindowStyle Hidden -PassThru -Wait
        Get-Content -LiteralPath (Join-Path $testFolder "integration-$architecture.txt")
        if ($test.ExitCode -ne 0) { throw "$architecture integration test failed." }
        if (!$utility.WaitForExit(6000)) { throw '工具未在预期时间退出。' }
    } finally {
        if (!$utility.HasExited) {
            Start-Process -FilePath $utilityPath -ArgumentList '--exit' -WindowStyle Hidden -Wait
            $utility.WaitForExit(6000) | Out-Null
        }
    }
}
