# l.ps1 MODE... : stop old tod, start tod.exe in s42run with given args
Get-Process tod -ea 0 | Stop-Process -Force
Start-Sleep 1
$r="C:\Users\winuser\dev\s42run"
$a = @("C:\Users\winuser\todwin\todi18n19\todi18n\game","--typing","--tod-front","--typing-reference","C:\Users\winuser\dev\s42run\tut.bank") + $args
Start-Process C:\Users\winuser\dev\build-x86\src\port\tod.exe -ArgumentList $a -WorkingDirectory $r -RedirectStandardOutput $r\out.log -RedirectStandardError $r\err.log
