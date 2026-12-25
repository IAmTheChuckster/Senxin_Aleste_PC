# Builds the APM shim and installs it into the game folder, roms\Senxin Aleste
# Needs LLVM (clang, lld-link, llvm-dlltool). The dump in .\roms is never modified.
$ErrorActionPreference = 'Stop'
$repo = $PSScriptRoot
$src  = Join-Path $repo 'src\shim'
$work = Join-Path $repo 'work\build'
$game = Join-Path $repo 'roms\Senxin Aleste'

$llvm = Split-Path (Get-Command clang -ErrorAction Stop).Source
New-Item -ItemType Directory -Force $work | Out-Null

function Invoke-Tool($tool) {
    & (Join-Path $llvm $tool) @args
    if ($LASTEXITCODE) { throw "$tool failed ($LASTEXITCODE)" }
}

# Import libraries for the Win32 functions the shim uses (no Windows SDK needed)
$imports = @{
    kernel32 = 'GetModuleHandleW@4 GetModuleFileNameW@12 GetModuleFileNameA@12 VirtualProtect@16 LoadLibraryA@4 GetProcAddress@8 CreateDirectoryW@8 GetPrivateProfileStringA@24 CreateFileA@28 ReadFile@20 WriteFile@20 CloseHandle@4 GetCurrentProcessId@0 GetEnvironmentVariableA@12 GetTickCount@0 GetFileAttributesA@4 ExitProcess@4 GetCommandLineA@0 WritePrivateProfileStringA@16 QueryPerformanceCounter@4 QueryPerformanceFrequency@4 Sleep@4 CreateProcessA@40'
    user32   = 'GetAsyncKeyState@4 GetForegroundWindow@0 GetWindowThreadProcessId@8 AdjustWindowRectEx@16 GetWindowLongA@8 SetWindowLongA@12 CallWindowProcA@20 SetWindowPos@28 GetMonitorInfoA@8 SetProcessDPIAware@0 wsprintfA'
    winmm    = 'joyGetPosEx@8 timeBeginPeriod@4'
    gdi32    = 'CreateCompatibleDC@4 CreateDIBSection@24 CreateFontA@56 SelectObject@8 SetTextColor@8 SetBkMode@8 TextOutA@20 GetTextExtentPoint32A@16 DeleteObject@4 DeleteDC@4'
}
$libs = foreach ($dll in $imports.Keys) {
    $def = Join-Path $work "$dll.def"
    $lib = Join-Path $work "$dll.lib"
    @("LIBRARY $dll.dll", 'EXPORTS') + $imports[$dll].Split(' ') | Set-Content $def -Encoding ascii
    Invoke-Tool llvm-dlltool.exe -m i386 -k -d $def -l $lib
    $lib
}

$obj = Join-Path $work 'apm_shim.obj'
Invoke-Tool clang.exe --target=i686-pc-windows-msvc -O2 -Wall -ffreestanding -fno-builtin -mno-stack-arg-probe -c (Join-Path $src 'apm_shim.c') -o $obj

$dllOut = Join-Path $work 'apm_x86.dll'
Invoke-Tool lld-link.exe /dll /machine:x86 /nodefaultlib /entry:DllMain /safeseh:no "/out:$dllOut" "/implib:$work\apm_x86.lib" $obj @libs

# Web patcher: carry our own files inside index.html (no game data)
$page = Join-Path $repo 'index.html'
$utf8 = New-Object Text.UTF8Encoding $false
$ours = Join-Path $repo 'src\patcher'
$files = $dllOut, (Join-Path $ours 'senxin_shim.ini'), (Join-Path $ours 'README.txt')
$entries = foreach ($file in $files) {
    '  "{0}": "{1}",' -f (Split-Path $file -Leaf), [Convert]::ToBase64String([IO.File]::ReadAllBytes($file))
}
$payload = "// PAYLOAD-BEGIN (written by build.ps1: our own files, base64)`nconst PAYLOAD = {`n" + ($entries -join "`n") + "`n};`n// PAYLOAD-END"
$html = [IO.File]::ReadAllText($page, $utf8)
$html = [regex]::Replace($html, '(?s)// PAYLOAD-BEGIN.*?// PAYLOAD-END', [Text.RegularExpressions.MatchEvaluator] { param($m) $payload })
[IO.File]::WriteAllText($page, $html, $utf8)

# Install into the game folder, keeping the arcade's own DLL the first time
$target = Join-Path $game 'apm_x86.dll'
if (-not (Test-Path (Join-Path $game 'senxin_aleste_apm3.exe'))) {
    Write-Host "No game in $game; only index.html was updated"
    return
}
if ((Test-Path $target) -and -not (Select-String -Path $target -Pattern 'senxin_shim' -Quiet)) {
    Copy-Item $target "$target.original"
}
Copy-Item $dllOut $target -Force
Write-Host "Ready: $game  (run senxin_aleste_apm3.exe there)"
