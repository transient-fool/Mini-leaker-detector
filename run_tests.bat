@echo off
REM Mini Leak Detector - Windows Test Script

echo =========================================
echo Mini Leak Detector - Test Suite
echo =========================================
echo.

REM Note: This detector is designed for Linux
echo WARNING: This leak detector is designed for Linux systems.
echo It requires:
echo   - GCC/G++ compiler
echo   - GNU libc (glibc)
echo   - ELF binary format
echo   - LD_PRELOAD support
echo.
echo To use this on Windows, you need:
echo   1. WSL (Windows Subsystem for Linux)
echo   2. MinGW/Cygwin environment
echo   3. Or use a Linux VM
echo.
echo For WSL, run: wsl bash run_tests.sh
echo.
pause
