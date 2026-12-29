@echo off
rem Copies Quake for the PicoGFX and its test, pgqtest, to a DOS stick that starts by itself.
rem   copy_to_stick.bat E:
rem   copy_to_stick.bat E: D:\ISA8888      if the ISA8888 repository is not next to this one
rem It only adds files, and writes over older copies of the programs. A Quake that is there stays.
setlocal
cd /d "%~dp0"
set TO=%~1
if "%TO%"=="" (
  echo Which drive is the stick? For example: copy_to_stick.bat E:
  exit /b 1
)
set TO=%TO:~0,1%:
if /I "%TO%"=="%SystemDrive%" (
  echo %TO% is the Windows drive, not a stick.
  exit /b 1
)
if not exist %TO%\COMMAND.COM (
  echo %TO% has no COMMAND.COM: this is not a DOS stick.
  exit /b 1
)
set ISA=%~2
if "%ISA%"=="" set ISA=%~dp0..\..\..\..\ISA8888
for %%f in (PGQUAKE.EXE PGCHECK.EXE pgqtest.bat "%ISA%\software\drivers\dos\it8dos\dist\it8dos.exe") do (
  if not exist %%f (
    echo Missing: %%f
    exit /b 1
  )
  copy /y %%f %TO%\ >nul
  if errorlevel 1 goto fail
)
if exist %TO%\QUAKE\ID1\PAK0.PAK goto done
set FROM=%ISA%\software\testbed\hdd\cd\QUAKE
if not exist "%FROM%\ID1\PAK0.PAK" (
  echo No Quake on %TO%, and none in %FROM%. Copy yours to %TO%\QUAKE.
  exit /b 1
)
echo Copying Quake, about 53 MB...
xcopy /e /i /y /q "%FROM%" %TO%\QUAKE >nul
if errorlevel 1 goto fail

:done
echo Done. Eject the stick, start the PC from it and type: pgqtest
exit /b 0

:fail
echo Copying to %TO% FAILED.
exit /b 1
