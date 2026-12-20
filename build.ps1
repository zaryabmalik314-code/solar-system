# Compiles and starts Solar System.   .\build.ps1
Set-Location $PSScriptRoot
g++ -std=c++17 -O2 -Wall -Wextra src/main.cpp -o SolarSystem.exe -static -mwindows -lopengl32 -lglu32 -lgdi32 -lwinmm
if ($LASTEXITCODE -ne 0) { Write-Host "Compile failed" -ForegroundColor Red; exit 1 }
Start-Process .\SolarSystem.exe
