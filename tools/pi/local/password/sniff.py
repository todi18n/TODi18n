import mem,time,subprocess,sys
key=sys.argv[1]
p=subprocess.Popen(['./k.sh',key])
seen=set(); t=time.time()
with open(f'/proc/{mem.pid()}/mem','rb',buffering=0) as m:
    while time.time()-t<1.2:
        m.seek(0x814ef8); b=m.read(16)
        seen.add(b.hex(' '))
        time.sleep(0.002)
print(key,sorted(seen)[:8])
