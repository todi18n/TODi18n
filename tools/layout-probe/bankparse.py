import struct,sys
def parse(path):
    b=open(path,'rb').read(); p=[8]
    def word():
        v=struct.unpack_from('<I',b,p[0])[0]; p[0]+=4; return v
    def blob():
        n=word(); d=b[p[0]:p[0]+n]; p[0]+=n; return d
    r={}
    ver=word(); complete=word(); nissues=word(); nstages=word(); ncams=word(); nmot=word(); nextra=word(); nres=word(); npal=word()
    r['hdr']=(ver,complete,nissues,nstages,ncams,nmot,nextra,nres,npal)
    for _ in range(nissues): blob()
    r['common']=blob()
    r['stages']=[]
    for _ in range(nstages):
        mode=word(); sc=blob(); d=blob(); routes=blob(); r['stages'].append((mode,sc,d,routes))
    r['cams']=[]
    for _ in range(ncams):
        n=word(); ids=[word() for _ in range(n)]; data=blob(); r['cams'].append((ids,data))
    r['motions']=[(word(),word()) for _ in range(nmot)]
    r['extra_motions']=[]
    for _ in range(nextra):
        m=word(); t=word(); r['extra_motions'].append((m,t,blob()))
    r['resources']=[]
    for _ in range(nres):
        kind=word(); fid=word(); name=blob(); data=blob(); nm=word(); models=[word() for _ in range(nm)]
        tex=blob(); pal=blob(); canon=blob(); r['resources'].append((kind,fid,name.decode(),len(data),models,tex,pal,canon))
    r['palettes']=[b[p[0]+32*i:p[0]+32*i+32] for i in range(npal)]; p[0]+=32*npal
    assert word()==0x02000000
    r['civ']=blob(); n=word(); r['civscripts']=[word() for _ in range(n)]
    n=word(); r['sprites']=[(word(),word()) for _ in range(n)]
    n=word(); assert n==3
    r['rewards']=[]
    for _ in range(3):
        item=word(); model=word(); spr=word(); raw=b[p[0]:p[0]+12]; p[0]+=12; r['rewards'].append((item,model,spr,raw))
    n=word(); r['models']=[(word(),word()) for _ in range(n)]
    n=word(); r['audio']=[(word(),word(),blob()) for _ in range(n)]
    n=word(); r['native_audio']=[(word(),word()) for _ in range(n)]
    n=word(); r['audio_files']=[(blob(),blob()) for _ in range(n)]
    r['dialogue']=[blob() for _ in range(5)]
    n=word(); r['bindings']=[(word(),word(),word(),word()) for _ in range(n)]
    r['end']=p[0]; r['size']=len(b)
    return r
if __name__=='__main__':
    r=parse('/home/user/dl/hotd2re-1.9-data/hotd2re/game/typing_reference.bank')
    print(r['hdr'],r['end'],r['size'])
    print([ (m,len(sc),len(d),len(rt)) for m,sc,d,rt in r['stages']])
    print(len(r['palettes']),len(r['sprites']),len(r['models']),len(r['audio']),[len(x) for x in r['dialogue']],len(r['bindings']),len(r['civ']))
