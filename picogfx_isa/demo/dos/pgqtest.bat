@echo off
rem Quake on the PicoGFX on real DOS: sets up the card, lets PGCHECK compare the
rem card's pictures with Quake's own, times two demos, then starts Quake to play.
rem The report is PGQTEST.TXT, the pictures are QSAVE\CHECK00.BMP and so on.
rem   pgqtest           all of it, about 5 minutes and then Quake
rem   pgqtest nogame    without the playing
rem   pgqtest play      only the playing;  pgqtest play +map e1m1  into a level
rem SET PGPORT=96A0 first if the card is on another ISA8888 than the one at 8000h.
if "%PGPORT%"=="" set PGPORT=86A0
set PGBAD=
set PGARG=-port %PGPORT% -basedir QUAKE -save QSAVE -nosound
echo Quake on the PicoGFX, on DOS >pgqtest.txt
ver >>pgqtest.txt
if not exist quake\id1\pak0.pak goto noquake
if not exist pg8888.exe goto nopg
pg8888 /s >nul
if errorlevel 2 goto loaded
if not errorlevel 1 goto loaded
:nopg
if not exist gus8888.exe goto nogus
gus8888 /s >nul
if not errorlevel 1 goto loaded
:nogus
echo .... setup >>pgqtest.txt
it8dos setup >>pgqtest.txt
if errorlevel 1 goto nosetup
if "%1"=="play" goto play

echo.
echo 1 of 3: Quake's own pictures and the card's, 2 to 4 minutes. Look at the PicoGFX.
echo .... pictures: started >>pgqtest.txt
if exist qsave\pgcheck.txt del qsave\pgcheck.txt
pgcheck %PGARG% -every 20 +host_framerate 0.1 +playdemo demo1
if errorlevel 2 set PGBAD=1
if errorlevel 2 goto checked
if errorlevel 1 goto stopcheck
:checked
type qsave\pgcheck.txt >>pgqtest.txt

echo.
echo 2 of 3: demo1 as fast as it goes.
echo .... timedemo demo1: started >>pgqtest.txt
if exist qsave\pgquake.txt del qsave\pgquake.txt
pgquake %PGARG% -bench +timedemo demo1
if errorlevel 1 goto stopquake
type qsave\pgquake.txt >>pgqtest.txt

echo.
echo 3 of 3: demo3 as fast as it goes.
echo .... timedemo demo3: started >>pgqtest.txt
if exist qsave\pgquake.txt del qsave\pgquake.txt
pgquake %PGARG% -bench +timedemo demo3
if errorlevel 1 goto stopquake
type qsave\pgquake.txt >>pgqtest.txt
if "%1"=="nogame" goto end
goto game

:play
shift
:game
echo.
echo Now Quake to play. Leave it by its menu: Esc, Quit, Y.
echo .... play: started >>pgqtest.txt
if exist qsave\pgquake.txt del qsave\pgquake.txt
pgquake %PGARG% %1 %2 %3 %4
if errorlevel 1 goto stopquake
type qsave\pgquake.txt >>pgqtest.txt

:end
if "%PGBAD%"=="" echo RESULT: PASS >>pgqtest.txt
if not "%PGBAD%"=="" echo RESULT: FAIL, too many pixels differ >>pgqtest.txt
goto show
:stopcheck
if exist qsave\pgcheck.txt type qsave\pgcheck.txt >>pgqtest.txt
goto stopped
:stopquake
if exist qsave\pgquake.txt type qsave\pgquake.txt >>pgqtest.txt
:stopped
echo RESULT: FAIL, the last step above stopped >>pgqtest.txt
goto show
:noquake
echo RESULT: FAIL, no QUAKE\ID1\PAK0.PAK here. Run copy_to_stick.bat in Windows. >>pgqtest.txt
goto show
:loaded
echo RESULT: NOT RUN, pg8888 or gus8888 is loaded. Restart the PC, then type pgqtest first. >>pgqtest.txt
goto show
:nosetup
echo RESULT: FAIL, it8dos setup did not work >>pgqtest.txt
:show
echo.
type pgqtest.txt
echo.
echo The report is PGQTEST.TXT.
set PGARG=
set PGBAD=
