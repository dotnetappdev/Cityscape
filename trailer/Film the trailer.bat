@echo off
rem Films the Cityscape trailer on this computer. Double-click to run.
rem Change --film-rate to 60 for a smoother film that is twice the size.
cd /d "%~dp0.."
cityscape.exe --trailer --film-rate 30
echo.
pause
