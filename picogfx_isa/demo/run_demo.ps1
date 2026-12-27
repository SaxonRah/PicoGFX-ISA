# Runs PGDEMO.EXE in the ISA8888 build of DOSBox-X, on the real PicoGFX card.
# Run `it8888ctl setup` once per boot first. Needs an administrator PowerShell.
param([string]$Isa8888 = "$env:USERPROFILE\Documents\GitHub\ISA8888")
$ErrorActionPreference = "Stop"
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$exe  = Join-Path $Isa8888 "software\emulators\dosbox-x\upstream\bin\x64\Release SDL2\dosbox-x.exe"
if (-not (Test-Path $exe)) { Write-Host "MISSING: $exe"; exit 1 }
if (Get-Process dosbox-x, it8888ctl -ErrorAction SilentlyContinue) { Write-Host "Close DOSBox-X and it8888ctl first."; exit 1 }
$log = Join-Path $here "picogfx-dosbox.log"
if (Test-Path $log) { Remove-Item $log }
$a = @("-conf", "`"$here\picogfx.conf`"", "-set", "`"log logfile=$log`"", "-c", "`"mount c .`"", "-c", "c:", "-c", "PGDEMO")
$p = Start-Process -FilePath $exe -ArgumentList $a -WorkingDirectory $here -PassThru
$p.WaitForExit()
if (Test-Path $log) { Get-Content $log | Where-Object { $_ -match "ISA8888" } }
