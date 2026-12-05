handle SIGSEGV nostop noprint pass
handle SIGUSR1 nostop noprint pass
handle SIGUSR2 nostop noprint pass
handle SIGALRM nostop noprint pass
set pagination off
set confirm off
hbreak *0x40AA90
commands 1
silent
set $o = *(unsigned int*)($esp+4)
set $e = *(unsigned int*)($o+0x34)
printf "OBJ=%x ENEMY=%x PLAYER=%x\n", $o, $e, *(unsigned int*)($e+0x20)
printf "esi44=%d\n", *(int*)($o+0x44)
echo STACK\n
x/24wx $esp
echo TASK\n
x/20wx $o
echo ENEMY\n
x/172wx $e
echo PLAYER\n
x/8wx *(unsigned int*)($e+0x20)
detach
quit
end
continue
