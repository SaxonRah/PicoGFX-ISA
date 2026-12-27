# PicoGFX on the ISA8888: run the DOS programs on the real card, update firmware.
#   .\pgfx.ps1 demo            shapes, then the test picture
#   .\pgfx.ps1 speed           try every link speed, count errors, time a picture
#   .\pgfx.ps1 speed 5         only speed 5
#   .\pgfx.ps1 flash-picogus   PICOGUS.BIN over the ISA bus (firmware build 3 or later on the card)
#   .\pgfx.ps1 flash-pico      PICO.UF2 to the Pico Plus 2, if its USB cable is in this PC
# All but flash-pico need an administrator PowerShell and `it8888ctl setup` once per boot.
param(
    [Parameter(Mandatory)][ValidateSet("demo", "speed", "flash-picogus", "flash-pico")][string]$What,
    [string]$Arg = "",
    [string]$Isa8888 = "$env:USERPROFILE\Documents\GitHub\ISA8888"
)
$ErrorActionPreference = "Stop"
$here = Split-Path -Parent $MyInvocation.MyCommand.Path

if ($What -eq "flash-pico") {
    $uf2 = Join-Path $here "PICO.UF2"
    if (-not (Test-Path $uf2)) { Write-Host "MISSING: $uf2"; exit 1 }
    function Find-Drive { (Get-CimInstance Win32_LogicalDisk -Filter "VolumeName='RP2350'" | Select-Object -First 1).DeviceID }
    $drive = Find-Drive
    if (-not $drive) {
        # Opening the board's serial port at 1200 baud restarts it into its boot loader.
        $port = Get-PnpDevice -PresentOnly -Class Ports -ErrorAction SilentlyContinue |
            Where-Object { $_.InstanceId -match "VID_2E8A" -and $_.FriendlyName -match "\((COM\d+)\)" } | Select-Object -First 1
        if (-not $port) { Write-Host "No Pico Plus 2 on this PC's USB. Plug its cable in here, or hold BOOTSEL and copy PICO.UF2 by hand."; exit 1 }
        $com = [regex]::Match($port.FriendlyName, "COM\d+").Value
        Write-Host "Restarting the board on $com into its boot loader."
        $sp = New-Object System.IO.Ports.SerialPort $com, 1200
        try { $sp.Open(); $sp.Close() } catch { Write-Host "($($_.Exception.Message))" }
        for ($i = 0; $i -lt 40 -and -not $drive; $i++) { Start-Sleep -Milliseconds 500; $drive = Find-Drive }
        if (-not $drive) { Write-Host "RESULT: FAIL, no RP2350 drive appeared. Hold BOOTSEL and copy PICO.UF2 by hand."; exit 1 }
    }
    Copy-Item $uf2 "$drive\"
    for ($i = 0; $i -lt 40 -and (Find-Drive); $i++) { Start-Sleep -Milliseconds 500 }
    if (Find-Drive) { Write-Host "RESULT: FAIL, the board did not restart after the copy."; exit 1 }
    Write-Host "RESULT: PASS, PICO.UF2 copied and the board restarted."
    exit 0
}

$exe = Join-Path $Isa8888 "software\emulators\dosbox-x\upstream\bin\x64\Release SDL2\dosbox-x.exe"
if (-not (Test-Path $exe)) { Write-Host "MISSING: $exe"; exit 1 }
if (Get-Process dosbox-x, it8888ctl -ErrorAction SilentlyContinue) { Write-Host "Close DOSBox-X and it8888ctl first."; exit 1 }
$cmd, $txt = switch ($What) {
    "demo"          { "PGDEMO", "" }
    "speed"         { "PGSPEED $Arg".Trim(), "PGSPEED.TXT" }
    "flash-picogus" { "PGFLASH PICOGUS.BIN", "PGFLASH.TXT" }
}
$log = Join-Path $here "picogfx-dosbox.log"
foreach ($f in @($log) + $(if ($txt) { Join-Path $here $txt })) { if (Test-Path $f) { Remove-Item $f } }
$a = @("-conf", "`"$here\picogfx.conf`"", "-set", "`"log logfile=$log`"", "-c", "`"mount c .`"", "-c", "c:", "-c", "`"$cmd`"")
if ($txt) { $a += @("-c", "exit") }     # the result is in the text file
$p = Start-Process -FilePath $exe -ArgumentList $a -WorkingDirectory $here -PassThru
$p.WaitForExit()
if (Test-Path $log) { Get-Content $log | Where-Object { $_ -match "ISA8888" } }
if ($txt) {
    $t = Join-Path $here $txt
    if (Test-Path $t) { Write-Host ""; Get-Content $t } else { Write-Host "No $txt was written: the card did not answer. Run it8888ctl setup first." }
}
