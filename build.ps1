param([string]$CompilerBin = 'C:\mingw64\bin', [string]$Output = '..\Pin it up-build')
$ErrorActionPreference = 'Stop'
Set-Location -LiteralPath $PSScriptRoot
$outputPath = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot $Output))
$buildPath = Join-Path $PSScriptRoot '.build'
New-Item -ItemType Directory -Path $buildPath,(Join-Path $outputPath 'support') -Force | Out-Null

function Run([string]$Tool, [string[]]$Arguments) {
    & (Join-Path $CompilerBin $Tool) @Arguments
    if ($LASTEXITCODE -ne 0) { throw "$Tool failed ($LASTEXITCODE)" }
}
# GCC can emit i386 code even when its default CRT is x64. These small import
# libraries bind the worker directly to Windows' existing system DLLs.
$imports = @{
    user32 = @('CallNextHookEx@16','CheckMenuItem@12','DeleteMenu@12','FindWindowW@8',
        'GetAncestor@8','GetMenuItemCount@4','GetMenuItemInfoW@16','GetPropW@8',
        'GetSystemMenu@8','GetWindowLongW@8','GetWindowThreadProcessId@8',
        'InsertMenuItemW@16','IsWindow@4','PostMessageW@16','RegisterWindowMessageW@4',
        'SetWindowsHookExW@16','UnhookWindowsHookEx@4','DispatchMessageW@4',
        'MsgWaitForMultipleObjects@20','PeekMessageW@20','TranslateMessage@4','wsprintfW')
    kernel32 = @('DisableThreadLibraryCalls@4','GetCurrentProcessId@0','CloseHandle@4',
        'FreeLibrary@4','GetModuleFileNameW@12','GetProcAddress@8','LoadLibraryExW@12',
        'OpenEventW@12','OpenProcess@12','SetEvent@4','GetModuleHandleW@4',
        'ExitProcess@4','GetCommandLineW@0','LocalFree@4')
    shell32 = @('CommandLineToArgvW@8')
    msvcrt = @('wcscpy','wcsrchr','wcstoul','memset','memcpy')
}
foreach ($name in $imports.Keys) {
    $definition = Join-Path $buildPath "$name.def"
    @("LIBRARY $name.dll", 'EXPORTS') + $imports[$name] | Set-Content -LiteralPath $definition -Encoding ascii
    Run 'dlltool.exe' @('-m','i386','-f','--32','-k','-d',$definition,'-l',(Join-Path $buildPath "lib$name.a"))
}
$base = @('-std=c11','-Os','-Wall','-Wextra','-Wno-unused-function','-Wno-cast-function-type')
Run 'windres.exe' @('-i','app.rc','-o',(Join-Path $buildPath 'app.res.o'))
Run 'gcc.exe' ($base + @('-shared','hook.c','-o',(Join-Path $outputPath 'support\pin64.dll'),
    '-Wl,--kill-at','-Wl,--dynamicbase','-Wl,--nxcompat','-s','-static-libgcc','-luser32','-lkernel32'))
Run 'gcc.exe' ($base + @('-mwindows','main.c','entry.c',(Join-Path $buildPath 'app.res.o'),
    '-o',(Join-Path $outputPath 'Pin it up.exe'),'-s','-static-libgcc',
    '-Wl,--dynamicbase','-Wl,--nxcompat','-luser32','-lshell32','-ldwmapi','-lkernel32'))
$libs = @((Join-Path $buildPath 'libuser32.a'),(Join-Path $buildPath 'libkernel32.a'),
    (Join-Path $buildPath 'libshell32.a'),(Join-Path $buildPath 'libmsvcrt.a'))
Run 'gcc.exe' ($base + @('-m32','-nostdlib','-shared','hook.c','-o',
    (Join-Path $outputPath 'support\pin32.dll'),'-Wl,--entry,_DllMain@12','-Wl,--kill-at',
    '-Wl,--dynamicbase','-Wl,--nxcompat','-s') + $libs)
Run 'gcc.exe' ($base + @('-m32','-nostdlib','-mwindows','worker.c','entry.c','native-entry.c','-o',
    (Join-Path $outputPath 'support\pin-worker32.exe'),'-Wl,--entry,_PinEntry',
    '-Wl,--dynamicbase','-Wl,--nxcompat','-s') + $libs)
Get-ChildItem -LiteralPath $outputPath -Recurse -File | Select-Object Name,Length
