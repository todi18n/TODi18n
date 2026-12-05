@echo off
call C:\Users\winuser\dev\msvc\setup_x86.bat
cmake -S C:\Users\winuser\dev\hotd2-re -B C:\Users\winuser\dev\build-x86 > C:\Users\winuser\dev\cfg.log 2>&1
cmake --build C:\Users\winuser\dev\build-x86 -- -k 0 > C:\Users\winuser\dev\bldall.log 2>&1
findstr /c:"error" /c:"FAILED:" C:\Users\winuser\dev\bldall.log > C:\Users\winuser\dev\errs.log
