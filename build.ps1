#Requires -Version 5.1
Set-StrictMode -Version Latest
$ErrorActionPreference = "Stop"

$Root = Split-Path -Parent $MyInvocation.MyCommand.Path
Set-Location $Root

if (Get-Command cl -ErrorAction SilentlyContinue) {
    Write-Host "Building fetch3d.exe with MSVC cl..."
    & cl /nologo /O2 /W3 fetch3d.c /Fe:fetch3d.exe /link ws2_32.lib iphlpapi.lib user32.lib advapi32.lib
} elseif (Get-Command gcc -ErrorAction SilentlyContinue) {
    Write-Host "Building fetch3d.exe with MinGW gcc..."
    & gcc -O2 -Wall fetch3d.c -o fetch3d.exe -liphlpapi -lws2_32 -luser32 -ladvapi32 -lm
} elseif (Get-Command clang -ErrorAction SilentlyContinue) {
    Write-Host "Building fetch3d.exe with clang..."
    & clang -O2 -Wall fetch3d.c -o fetch3d.exe -liphlpapi -lws2_32 -luser32 -ladvapi32
} else {
    Write-Error "No C compiler found (cl, gcc, or clang). Install Visual Studio Build Tools or MSYS2 MinGW-w64 (winget install MSYS2.MSYS2)."
}

Write-Host "Built: $Root\fetch3d.exe"
