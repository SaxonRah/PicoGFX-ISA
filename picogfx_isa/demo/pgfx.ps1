# PicoGFX on the ISA8888: run the DOS programs on the real card, update firmware.
#   .\pgfx.ps1 demo            shapes, then the test picture
#   .\pgfx.ps1 speed           try every link speed, count errors, time a picture
#   .\pgfx.ps1 speed 5         only speed 5
#   .\pgfx.ps1 dos             a C: prompt on the PicoGFX's monitor, for any DOS program; C: is the ISA8888 test folder
#   .\pgfx.ps1 dos C:\GAMES    the same with your own folder as C:
#   .\pgfx.ps1 game            Doom from the ISA8888 test folder, on the PicoGFX's monitor
#   .\pgfx.ps1 game C:\GAMES\KEEN KEEN4E.EXE   your own game: its folder, then what to type
#   .\pgfx.ps1 bench           Quake's timedemo with several DOSBox-X settings, by itself: a table of frames a second
#   .\pgfx.ps1 record [folder run]   like game, but the card is not used: the pictures go to GAME.REC
#   .\pgfx.ps1 replay          GAME.REC to the card, without the game
#   .\pgfx.ps1 watch           test of the yellow text that the card shows when the PC freezes
#   .\pgfx.ps1 flash-picogus   PICOGUS.BIN over the ISA bus (firmware build 3 or later on the card)
#   .\pgfx.ps1 flash-pico      PICO.UF2 to the Pico Plus 2, if its USB cable is in this PC
# All but flash-pico need an administrator PowerShell and `it8888ctl setup` once per boot.
param(
    [Parameter(Mandatory)][ValidateSet("demo", "speed", "dos", "game", "bench", "record", "replay", "watch", "flash-picogus", "flash-pico")][string]$What,
    [string]$Arg = "",
    [string]$Run = "",
    [string]$Try = "",       # for game and dos: isa8888 screen try=, to search for a fault
    [switch]$Keep,           # for game and dos: keep what the card gets in LASTGAME.REC, and when in LASTGAME.REC.txt
    [switch]$OneCore,        # for game and dos: DOSBox-X on one processor core
    [switch]$NoCard,         # for game and dos: without the PicoGFX, to compare the speed
    [string]$Cycles = "",    # for game and dos: DOSBox-X cycles in place of game.conf's, such as "max 105%"
    [ValidateRange(-1, 10)][int]$Frameskip = -1,   # for game and dos: screens to skip after each one, in place of game.conf's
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
if ($What -eq "bench") {
    $dir = $(if ($Arg) { $Arg } else { Join-Path $Isa8888 "software\testbed\hdd\cd\QUAKE" })
    if (-not (Test-Path (Join-Path $dir "QUAKE.EXE"))) { Write-Host "No QUAKE.EXE in $dir"; exit 1 }
    $dir = (Resolve-Path $dir).Path.TrimEnd("\")
    if ($dir -match " ") { Write-Host "The folder's path has a space in it. Copy Quake to one without."; exit 1 }
    $con = Join-Path (Join-Path $dir "ID1") "QCONSOLE.LOG"     # Quake writes its console here with -condebug
    $out = Join-Path $here "BENCH.TXT"
    $runs = @(
        @("card, as in game.conf"),
        @("no card", "isa8888 enabled=false"),
        @("card, own cores", "isa8888 screen try=pin"),
        @("card, output opengl", "sdl output=opengl"),
        @("card, frameskip 1", "render frameskip=1"),
        @("card, as in game.conf again")
    )
    Write-Host "$($runs.Count) runs of about a minute each. Leave the DOSBox-X window in front and don't press anything."
    $cpu = Get-CimInstance Win32_Processor -ErrorAction SilentlyContinue | Select-Object -First 1
    $gpu = @(Get-CimInstance Win32_VideoController -ErrorAction SilentlyContinue | ForEach-Object { $_.Name }) -join " + "
    $head = "Quake timedemo demo1, $(Get-Date -Format 'yyyy-MM-dd HH:mm'), $($cpu.Name), $($cpu.NumberOfCores) cores, $($cpu.NumberOfLogicalProcessors) logical, $gpu"
    Write-Host $head
    $head | Set-Content -Encoding ascii $out
    foreach ($r in $runs) {
        if (Test-Path $con) { Remove-Item $con }
        $a = @("-conf", "`"$here\game.conf`"", "-set", "`"dosbox quit warning=false`"", "-c", "`"mount c $dir`"", "-c", "c:", "-c", "`"QUAKE -condebug +timedemo demo1`"")
        foreach ($s in $r | Select-Object -Skip 1) { $a += @("-set", "`"$s`"") }
        $p = Start-Process -FilePath $exe -ArgumentList $a -WorkingDirectory $here -PassThru
        $fps = $null
        for ($i = 0; $i -lt 240 -and -not $fps -and -not $p.HasExited; $i++) {
            Start-Sleep -Seconds 1
            $fps = Get-Content $con -ErrorAction SilentlyContinue | Where-Object { $_ -match "frames .*seconds .*fps" } | Select-Object -Last 1
        }
        $line = "{0,-34} {1}" -f $r[0], $(if ($fps) { $fps.Trim() } elseif ($p.HasExited) { "no result: DOSBox-X closed" } else { "no result in $i s" })
        Write-Host $line
        Add-Content -Encoding ascii $out $line
        if (-not $p.HasExited) {
            $p.Refresh()
            [void]$p.CloseMainWindow()
            if (-not $p.WaitForExit(15000)) { Write-Host "Please close the DOSBox-X window."; $p.WaitForExit() }
        }
    }
    Write-Host "Saved in $out"
    exit 0
}
$conf = "picogfx.conf"; $dir = "."
if ($What -in "dos", "game", "record") {
    $conf = "game.conf"
    $dir = $(if ($Arg) { $Arg } elseif ($What -eq "dos") { Join-Path $Isa8888 "software\testbed\hdd" } else { Join-Path $Isa8888 "software\testbed\hdd\doom" })
    $doom = -not $Arg -and $What -ne "dos"
    if ($doom) { $Run = "DOOM -config doompgfx.cfg" }
    if (-not (Test-Path $dir -PathType Container)) { Write-Host "No folder $dir"; exit 1 }
    if ($doom -and -not (Test-Path (Join-Path $dir "DOOM.EXE"))) { Write-Host "No DOOM.EXE in $dir. Name a game folder: .\pgfx.ps1 game C:\GAMES\KEEN KEEN4E.EXE"; exit 1 }
    $dir = (Resolve-Path $dir).Path.TrimEnd("\")
    if ($dir -match "[:]$") { Write-Host "Name a folder, not a whole drive."; exit 1 }
    if ($doom) {   # sound as in game.conf, in a file of its own
        (Get-Content (Join-Path $dir "DOOMSBM.CFG")) -replace '^(snd_musicdevice\s+)\d+', '${1}2' -replace '^(snd_sfxdevice\s+)\d+', '${1}3' `
            -replace '^(snd_sbport\s+)\d+', '${1}544' -replace '^(snd_sbirq\s+)\d+', '${1}5' -replace '^(snd_sbdma\s+)\d+', '${1}1' |
            Set-Content -Encoding ascii (Join-Path $dir "DOOMPGFX.CFG")
    }
    if ("$dir$Run" -match '"') { Write-Host "No quotation marks, please."; exit 1 }
    if ($dir -match " ") { Write-Host "The folder's path has a space in it. Copy the game to one without, such as C:\GAMES\KEEN."; exit 1 }
}
$cmd, $txt = switch ($What) {
    "demo"          { "PGDEMO", "" }
    "speed"         { "PGSPEED $Arg".Trim(), "PGSPEED.TXT" }
    "dos"           { $Run, "" }
    "game"          { $Run, "" }
    "record"        { $Run, "" }
    "replay"        { "PGSPEED 8 GAME.REC", "PGSPEED.TXT" }
    "watch"         { "PGSPEED 8 WATCH", "PGSPEED.TXT" }
    "flash-picogus" { "PGFLASH PICOGUS.BIN", "PGFLASH.TXT" }
}
$log = Join-Path $here "picogfx-dosbox.log"
foreach ($f in @($log) + $(if ($txt) { Join-Path $here $txt })) { if (Test-Path $f) { Remove-Item $f } }
$a = @("-conf", "`"$here\$conf`"", "-set", "`"log logfile=$log`"", "-c", "`"mount c $dir`"", "-c", "c:")
if ($cmd) { $a += @("-c", "`"$cmd`"") }
if ($txt -or ($What -in "game", "record" -and $cmd)) { $a += @("-c", "exit") }     # the result is in the text file or the log
if ($What -eq "record") { $a += @("-set", "`"isa8888 screen=record`"", "-set", "`"isa8888 screen file=$here\GAME.REC`"") }
if ($What -in "dos", "game" -and $Keep) { $a += @("-set", "`"isa8888 screen file=$here\LASTGAME.REC`"") }
if ($What -in "dos", "game" -and $NoCard) { $a += @("-set", "`"isa8888 enabled=false`"") }
if ($What -in "dos", "game" -and $Cycles) { $a += @("-set", "`"cpu cycles=$Cycles`"") }
if ($What -in "dos", "game" -and $Frameskip -ge 0) { $a += @("-set", "`"render frameskip=$Frameskip`"") }
if ($Try) { $a += @("-set", "`"isa8888 screen try=$Try`"") }
$p = Start-Process -FilePath $exe -ArgumentList $a -WorkingDirectory $here -PassThru
if ($OneCore) { $p.ProcessorAffinity = 2 }
$p.WaitForExit()
if (Test-Path $log) { Get-Content $log | Where-Object { $_ -match "ISA8888" } }
if ($What -in "dos", "game" -and -not $NoCard -and -not (Select-String -Path $log -Pattern "PicoGFX" -SimpleMatch -Quiet)) {
    Write-Host "RESULT: this DOSBox-X does not know the PicoGFX yet, so nothing went to its monitor. Build it: software\emulators\dosbox-x\build.ps1 in ISA8888."
}
if ($txt) {
    $t = Join-Path $here $txt
    if (Test-Path $t) { Write-Host ""; Get-Content $t } else { Write-Host "No $txt was written: the card did not answer. Run it8888ctl setup first." }
}
