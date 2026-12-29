# PicoGFX on the ISA8888: run the DOS programs on the real card, update firmware.
#   .\pgfx.ps1 demo            shapes, then the test picture
#   .\pgfx.ps1 speed           try every link speed, count errors, time a picture
#   .\pgfx.ps1 speed 5         only speed 5
#   .\pgfx.ps1 room            3D drawn by the card: a check of its 8 MB, timed flights through a room (2 minutes), then walk in it yourself
#   .\pgfx.ps1 room TEST       without the walk; room WALK: only the walk
#   .\pgfx.ps1 triangles       how many triangles a second the card draws when the PC sends each one, as for a 3dfx card (1 minute)
#   .\pgfx.ps1 level           the level of Quake's demo1, drawn by the card: the demo three times (2 to 3 minutes), then fly in it yourself
#   .\pgfx.ps1 level "DEMO2 TEST"   another demo; TEST: without the flying, FLY: only the flying
#   .\pgfx.ps1 level DEMO1 C:\QUAKE   Quake from another folder than the ISA8888 test folder
#   .\pgfx.ps1 quake           Quake itself, drawn by the card, with its status bar, menus and console
#   .\pgfx.ps1 quake "+map e1m1"    straight into a level; a third word names another Quake folder
#   .\pgfx.ps1 compare         demo1, some moments drawn by Quake's own renderer and by the card: how much differs, and pictures of both in QSAVE
#   .\pgfx.ps1 compare demo3   another demo; "+map e1m2": a level, until you leave it by its menu
#   .\pgfx.ps1 redguard        The Elder Scrolls Adventures: Redguard, its 3dfx version, drawn by the card; from Downloads\REDGUARD
#   .\pgfx.ps1 redguard C:\REDGUARD D:\DISC2.CUE   another folder; then the Play Disc if you have it: an image (.iso, .cue) or a folder
#   .\pgfx.ps1 screamer        Screamer 2, its 3dfx version, drawn by the card; from Downloads\SCREAMER
#   .\pgfx.ps1 extreme         Extreme Assault, the same; from Downloads\EXTREME
#   .\pgfx.ps1 extreme C:\GAMES\EXTREME D:\EXTREME.CUE   another folder; then its disc, if that is not in the folder as a .cue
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
#   -Gus                       with game, dos, screamer, extreme or redguard: a PicoGUS on the same ISA8888 makes the sound
#                              (240h, IRQ 5, DMA 1). Choose Gravis UltraSound in the game's own sound setup first. For Doom and
#                              other games that are set up for it already: dev_gus_doom.ps1 -PicoGfx in ISA8888.
# All but flash-pico need an administrator PowerShell and `it8888ctl setup` once per boot.
param(
    [Parameter(Mandatory)][ValidateSet("demo", "speed", "room", "triangles", "level", "quake", "compare", "redguard", "screamer", "extreme", "dos", "game", "bench", "record", "replay", "watch", "flash-picogus", "flash-pico")][string]$What,
    [string]$Arg = "",
    [string]$Run = "",
    [string]$Try = "",       # for game and dos: isa8888 screen try=, to search for a fault
    [switch]$Keep,           # for game and dos: keep what the card gets in LASTGAME.REC, and when in LASTGAME.REC.txt
    [switch]$OneCore,        # for game and dos: DOSBox-X on one processor core
    [switch]$Gus,            # for game, dos and the 3dfx games: sound from a PicoGUS next to the PicoGFX, not from the PC
    [switch]$NoCard,         # for game and dos: without the PicoGFX, to compare the speed
    [string]$Cycles = "",    # for game, dos, triangles, level, quake and the 3dfx games: DOSBox-X cycles in place of ours, such as "max 105%" or "fixed 60000"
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
if ($Gus -and ($What -notin "game", "dos", "screamer", "extreme", "redguard" -or $NoCard)) { Write-Host "-Gus is for game, dos, screamer, extreme and redguard, with the PicoGFX."; exit 1 }
if ($Gus -and $What -eq "game" -and -not $Arg) { Write-Host "Doom with both cards: $Isa8888\software\emulators\dosbox-x\run\dev_gus_doom.ps1 -PicoGfx"; exit 1 }
if ($Gus -and -not (Select-String -Path $exe -Pattern "gfx ports" -SimpleMatch -Quiet)) { Write-Host "This DOSBox-X does not know -Gus yet. Build it: $Isa8888\software\emulators\dosbox-x\build.ps1"; exit 1 }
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
$more = @()
if ($What -in "level", "quake", "compare") {
    $id1 = Join-Path $(if ($Run) { $Run } else { Join-Path $Isa8888 "software\testbed\hdd\cd\QUAKE" }) "ID1"
    if (-not (Test-Path (Join-Path $id1 "PAK0.PAK"))) { Write-Host "No PAK0.PAK in $id1. Name your Quake folder: .\pgfx.ps1 level DEMO1 C:\QUAKE or .\pgfx.ps1 quake `"+map e1m1`" C:\QUAKE"; exit 1 }
    $id1 = (Resolve-Path $id1).Path
    if ($id1 -match " ") { Write-Host "The folder's path has a space in it. Copy Quake to one without."; exit 1 }
    if ($What -eq "level" -and $Arg -notmatch "^[A-Za-z0-9_]*( (TEST|FLY))?$") { Write-Host "A demo's name, then TEST or FLY if you like: .\pgfx.ps1 level `"DEMO2 TEST`""; exit 1 }
    if ($Arg -match '"') { Write-Host "No quotation marks, please."; exit 1 }
    $more = @("-c", "`"mount d $(if ($What -in "quake", "compare") { Split-Path $id1 } else { $id1 })`"")
}
function Set-Driver($to) {   # our GLIDE2X.OVL in the game's folder; a driver for a real 3dfx card stays, under another name
    $ovl = Join-Path $to "GLIDE2X.OVL"; $ours = Join-Path $here "GLIDE2X.OVL"
    if (-not (Test-Path $ours)) { Write-Host "MISSING: $ours"; exit 1 }
    if ((Test-Path $ovl) -and -not (Test-Path (Join-Path $to "GLIDE2X.3DF")) -and -not (Select-String -Path $ovl -Pattern "PGGLIDE.TXT" -SimpleMatch -Quiet)) { Move-Item $ovl (Join-Path $to "GLIDE2X.3DF") }
    Copy-Item $ours $ovl -Force
}
if ($What -in "screamer", "extreme") {
    # Each wants to be in the folder where it was installed (C:\S2, C:\BLUEBYTE\EXTREME), and its disc in D:.
    $title, $prog, $name, $home3d = $(if ($What -eq "screamer") { "Screamer 2", "S2_3DFX.EXE", "S2", "SCREAMER" } else { "Extreme Assault", "XA_3DFX.EXE", "BLUEBYTE\EXTREME", "EXTREME" })
    $top = $(if ($Arg) { $Arg } else { Join-Path $env:USERPROFILE "Downloads\$home3d" })
    $exe3d = $(if (Test-Path $top) { Get-ChildItem $top -Recurse -Filter $prog -ErrorAction SilentlyContinue | Where-Object { $_.DirectoryName -like "*\$name" } | Select-Object -First 1 })
    if (-not $exe3d) { Write-Host "No $name\$prog in $top. Name the folder where $title is, its 3dfx version: .\pgfx.ps1 $What C:\GAMES\$home3d"; exit 1 }
    $game = $exe3d.DirectoryName; $dir = $game.Substring(0, $game.Length - $name.Length - 1)
    $disc = $(if ($Run) { $(if (Test-Path $Run) { (Resolve-Path $Run).Path }) } else { (@(Get-ChildItem $top, $dir -Recurse -Filter "*.cue") + @(Get-ChildItem $top, $dir -Recurse -Filter "*.iso") | Select-Object -First 1).FullName })
    if (-not $disc) { Write-Host "$title wants its disc. Name the .cue or .iso file: .\pgfx.ps1 $What $top D:\DISC.CUE"; exit 1 }
    if ("$dir$disc" -match " ") { Write-Host "The path of the game or its disc has a space in it. Copy both to a folder without."; exit 1 }
    if ($dir -match ":$") { $dir += "\" }
    Set-Driver $game
    $said = Join-Path $game "PGOUT.TXT"
    if (Test-Path $said) { Remove-Item $said }
    $more = @("-c", $(if (Test-Path $disc -PathType Container) { "`"mount d $disc -t cdrom`"" } else { "`"imgmount d $disc -t cdrom`"" }))
}
if ($What -eq "redguard") {
    $dir = $(if ($Arg) { $Arg } else { Join-Path $env:USERPROFILE "Downloads\REDGUARD" })
    # RGFX.EXE may be one folder further down, as in a zip
    $exe3d = @("RGFX.EXE", "REDGUARD\RGFX.EXE") | ForEach-Object { Join-Path $dir $_ } | Where-Object { Test-Path $_ } | Select-Object -First 1
    if (-not $exe3d) { Write-Host "No RGFX.EXE in $dir. Name the folder where Redguard is installed, the 3dfx version: .\pgfx.ps1 redguard C:\REDGUARD"; exit 1 }
    $dir = Split-Path (Resolve-Path $exe3d).Path
    if ($dir -match " ") { Write-Host "The folder's path has a space in it. Copy the game to one without, such as C:\GAMES\REDGUARD."; exit 1 }
    # In DOSBox-X the game says "Critical Disk Error" at the top of a drive, so C: is the folder above it.
    $game = $dir; $name = Split-Path $game -Leaf; $dir = (Split-Path $game).TrimEnd("\")
    if ($name -notmatch "^[A-Za-z0-9_-]{1,8}$" -or $dir -match ":$") { Write-Host "The game's folder needs a name of 8 letters or fewer, inside of another folder, such as C:\GAMES\REDGUARD."; exit 1 }
    $said = Join-Path $game "PGOUT.TXT"
    if (Test-Path $said) { Remove-Item $said }
    Set-Driver $game
    # Without this file, which its SETSOUND writes, the game is silent and does not say why.
    if (-not (Test-Path (Join-Path $game "DIG.INI")) -and (Test-Path (Join-Path $game "SOUND\SB16.DIG")) -and -not (Test-Path (Join-Path $game "SOUND\DIG.INI"))) {
        [IO.File]::WriteAllText((Join-Path $game "SOUND\DIG.INI"), "DEVICE      Creative Labs Sound Blaster 16 or AWE32`r`nDRIVER      SB16.DIG`r`nIO_ADDR     220h`r`nIRQ         -1`r`nDMA_8_BIT   -1`r`nDMA_16_BIT  -1`r`n")
        Write-Host "Redguard had no sound set up: it uses DOSBox-X's Sound Blaster now (SOUND\DIG.INI)."
    }
    if (-not $Run) { $Run = (Get-ChildItem $game -Filter "*.cue" -ErrorAction SilentlyContinue | Where-Object { $_.FullName -notmatch " " } | Select-Object -First 1).FullName }   # the Play Disc, with the music
    if ($Run) {
        if (-not (Test-Path $Run)) { Write-Host "No $Run"; exit 1 }
        $disc = (Resolve-Path $Run).Path
        if ($disc -match " ") { Write-Host "The disc's path has a space in it. Rename or move it."; exit 1 }
        $more = @("-c", $(if (Test-Path $disc -PathType Container) { "`"mount d $disc -t cdrom`"" } else { "`"imgmount d $disc -t cdrom`"" }))
    } else {   # it starts without the disc, but wants a drive there
        $none = Join-Path $here "NODISC"
        if (-not (Test-Path $none)) { [void](New-Item -ItemType Directory $none) }
        $more = @("-c", "`"mount d $none -t cdrom`"")
    }
}
$cmd, $txt = switch ($What) {
    "demo"          { "PGDEMO", "" }
    "speed"         { "PGSPEED $Arg".Trim(), "PGSPEED.TXT" }
    "room"          { "PGROOM $Arg".Trim(), $(if ($Arg -eq "WALK") { "" } else { "PGROOM.TXT" }) }
    "triangles"     { "PGTRI", "PGTRI.TXT" }
    "level"         { "PGLEVEL D:\PAK0.PAK $Arg".Trim(), $(if ($Arg -match " FLY$") { "" } else { "PGLEVEL.TXT" }) }
    "quake"         { "PGQUAKE -basedir D: -save C:/QSAVE $Arg".Trim(), "QSAVE\PGQUAKE.TXT" }
    "compare"       { "PGCHECK -basedir D: -save C:/QSAVE -every 20 +host_framerate 0.1 $(if (-not $Arg) { "+playdemo demo1" } elseif ($Arg -match "^\+") { $Arg } else { "+playdemo $Arg" })", "QSAVE\PGCHECK.TXT" }
    "redguard"      { "RGFX > PGOUT.TXT", (Join-Path $game "PGGLIDE.TXT") }
    "screamer"      { "$prog > PGOUT.TXT", (Join-Path $game "PGGLIDE.TXT") }
    "extreme"       { "$prog > PGOUT.TXT", (Join-Path $game "PGGLIDE.TXT") }
    "dos"           { $Run, "" }
    "game"          { $Run, "" }
    "record"        { $Run, "" }
    "replay"        { "PGSPEED 8 GAME.REC", "PGSPEED.TXT" }
    "watch"         { "PGSPEED 8 WATCH", "PGSPEED.TXT" }
    "flash-picogus" { "PGFLASH PICOGUS.BIN", "PGFLASH.TXT" }
}
$log = Join-Path $here "picogfx-dosbox.log"
if ($What -eq "compare") { Get-ChildItem (Join-Path $here "QSAVE") -Filter "CHECK*.BMP" -ErrorAction SilentlyContinue | Remove-Item }
if ($txt -and -not [IO.Path]::IsPathRooted($txt)) { $txt = Join-Path $here $txt }
foreach ($f in @($log) + $(if ($txt) { $txt })) { if (Test-Path $f) { Remove-Item $f } }
$a = @("-conf", "`"$here\$conf`"", "-set", "`"log logfile=$log`"", "-c", "`"mount c $dir`"") + $more + @("-c", "c:")
if ($What -in "redguard", "screamer", "extreme") { $a += @("-c", "`"cd $name`"") }
if ($cmd) { $a += @("-c", "`"$cmd`"") }
if ($txt -or ($What -in "game", "record", "room", "level" -and $cmd)) { $a += @("-c", "exit") }     # the result is in the text file or the log
if ($What -eq "record") { $a += @("-set", "`"isa8888 screen=record`"", "-set", "`"isa8888 screen file=$here\GAME.REC`"") }
if ($What -in "dos", "game" -and $Keep) { $a += @("-set", "`"isa8888 screen file=$here\LASTGAME.REC`"") }
if ($What -in "dos", "game" -and $NoCard) { $a += @("-set", "`"isa8888 enabled=false`"") }
if ($What -in "dos", "game" -and $Cycles) { $a += @("-set", "`"cpu cycles=$Cycles`"") }
if ($What -in "dos", "game" -and $Frameskip -ge 0) { $a += @("-set", "`"render frameskip=$Frameskip`"") }
if ($What -in "triangles", "level", "quake", "compare", "redguard", "screamer", "extreme") {
    # Its own window shows nothing, and drawing that can hold the program up. And a fixed speed: with "max" DOSBox-X
    # takes the waiting for the real card for work of its own, and makes its processor about 15 times slower.
    $a += @("-set", "`"render frameskip=$(if ($What -in "quake", "compare") { 3 } else { 10 })`"", "-set", "`"cpu core=dynamic`"", "-set", "`"cpu cycles=$(if ($Cycles) { $Cycles } elseif ($What -in "redguard", "screamer", "extreme") { 'fixed 300000' } else { 'fixed 100000' })`"")
}
if ($What -in "quake", "compare", "redguard", "screamer", "extreme") { $a += @("-set", "`"dosbox memsize=64`"", "-set", "`"sblaster sbtype=sb16`"", "-set", "`"sblaster sbbase=220`"", "-set", "`"sblaster irq=5`"", "-set", "`"sblaster dma=1`"", "-set", "`"sblaster hdma=5`"", "-set", "`"sdl output=surface`"", "-set", "`"mixer prebuffer=60`"") }   # ms of sound in reserve: with DOSBox-X's 25 only 4 are left after each block
if ($Gus) {
    $a += @("-set", "`"isa8888 card=gus`"", "-set", "`"isa8888 ports=`"", "-set", "`"isa8888 gfx ports=2a0-2af:86a0`"", "-set", "`"isa8888 base=240`"", "-set", "`"isa8888 irq=5`"", "-set", "`"isa8888 dma=1`"", "-set", "`"isa8888 gus upload=ddma`"", "-set", "`"sblaster sbtype=none`"", "-set", "`"sblaster oplmode=none`"")
    $at = [array]::IndexOf($a, "`"mount c $dir`"") + 1     # before the program starts
    $a = $a[0..($at - 1)] + @("-c", "`"SET ULTRASND=240,1,1,5,5`"") + $a[$at..($a.Count - 1)]
}
if ($Try) { $a += @("-set", "`"isa8888 screen try=$Try`"") }
$p = Start-Process -FilePath $exe -ArgumentList $a -WorkingDirectory $here -PassThru
if ($OneCore) { $p.ProcessorAffinity = 2 }
$p.WaitForExit()
if (Test-Path $log) { Get-Content $log | Where-Object { $_ -match "ISA8888" } }
if ($What -in "dos", "game" -and -not $NoCard -and -not (Select-String -Path $log -Pattern "PicoGFX" -SimpleMatch -Quiet)) {
    Write-Host "RESULT: this DOSBox-X does not know the PicoGFX yet, so nothing went to its monitor. Build it: software\emulators\dosbox-x\build.ps1 in ISA8888."
}
if ($txt) {
    $t = $txt
    if (Test-Path $t) {
        Write-Host ""; Get-Content $t
        if (Select-String -Path $t -Pattern "no PicoGFX at port" -SimpleMatch -Quiet) { Write-Host "Nothing answers there until the ISA bridge is set up, once after each start of the PC: run this, then try again:"; Write-Host "& `"$Isa8888\software\drivers\windows\win10-kmdf\it8888vdma\dist\Debug_x64\it8888ctl.exe`" setup" }
    } elseif ($What -eq "redguard") { Write-Host "No $txt was written: Redguard was not left by its menu (Esc, then QUIT), or did not start. It said:"; if (Test-Path $said) { Get-Content $said } } elseif ($What -in "screamer", "extreme") { Write-Host "No $txt was written: $title did not start, or was closed in less than 20 seconds. It said:"; if (Test-Path $said) { Get-Content $said } } elseif ($What -in "quake", "compare") { Write-Host "No $txt was written: Quake was not left by its menu, or did not start." } else { Write-Host "No $txt was written: the card did not answer. Run it8888ctl setup first." }
}
