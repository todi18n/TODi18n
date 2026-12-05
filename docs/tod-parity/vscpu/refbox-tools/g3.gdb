handle SIGSEGV nostop noprint pass
handle SIGUSR1 nostop noprint pass
handle SIGUSR2 nostop noprint pass
handle SIGALRM nostop noprint pass
set pagination off
set confirm off
hbreak *0x4B29B0 if *(int*)($esp+4)==1
commands 1
silent
printf "SETBIT8 slot=%d ret=%x\n", *(int*)($esp+4), *(unsigned int*)$esp
echo STACK\n
x/40wx $esp
detach
quit
end
continue
