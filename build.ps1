# Compiles and starts Solar System.   .\build.ps1
Set-Location $PSScriptRoot
g++ -std=c++17 -O2 -Wall -Wextra src/main.cpp -o new.exe -static -mwindows -lopengl32 -lglu32 -lgdi32 -lwinmm
if ($LASTEXITCODE -ne 0) { Write-Host "Compile failed" -ForegroundColor Red; exit 1 }
# Windows cannot overwrite a program that is open, but it can rename it. So move the old one aside.
Remove-Item old-*.exe -ErrorAction SilentlyContinue
if (Test-Path SolarSystem.exe) { Rename-Item SolarSystem.exe "old-$(Get-Random).exe" }
Rename-Item new.exe SolarSystem.exe
Remove-Item old-*.exe -ErrorAction SilentlyContinue
Start-Process .\SolarSystem.exe
