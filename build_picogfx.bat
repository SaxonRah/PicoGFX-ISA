@echo off
rem Additive entry point. Existing mr.bat/build targets are not modified.
call "%~dp0picogfx_isa\build_windows.bat" %*
exit /b %ERRORLEVEL%
