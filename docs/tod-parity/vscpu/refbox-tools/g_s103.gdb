# s103: ghost word = prompt object (arg of 0x4B2C80) with len [+0x98] > 0 whose owner's int16 [+0x11C] < 0.
# Stop at the first one, then watch its length byte: who clears it, and after how many frames.
handle SIGSEGV nostop noprint pass
handle SIGUSR1 nostop noprint pass
handle SIGUSR2 nostop noprint pass
handle SIGALRM nostop noprint pass
set pagination off
set confirm off
hbreak *0x4B2C80 if (*(unsigned char*)(*(unsigned int*)($esp+4)+0x98)) != 0 && (*(short*)(*(unsigned int*)(*(unsigned int*)($esp+4)+0x20)+0x11C)) < 0
continue
set $a = *(unsigned int*)($esp+4)
set $o = *(unsigned int*)($a+0x20)
printf "GHOST fr=%d prompt=%x owner=%x len=%d own34=%08x own194=%08x hp=%d\n", *(int*)0xA0FDC8, $a, $o, *(unsigned char*)($a+0x98), *(unsigned int*)($o+0x34), *(unsigned int*)($o+0x194), *(short*)($o+0x11C)
delete 1
watch *(unsigned char*)($a+0x98)
commands
silent
printf "WRITE len fr=%d newlen=%d eip=%x\n", *(int*)0xA0FDC8, *(unsigned char*)($a+0x98), $eip
printf "owner now own34=%08x own194=%08x hp=%d\n", *(unsigned int*)($o+0x34), *(unsigned int*)($o+0x194), *(short*)($o+0x11C)
x/16wx $esp
detach
quit
end
continue
