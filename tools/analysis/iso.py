import sys,struct,glob,os
def main():
    d=sys.argv[1]; out=sys.argv[2]
    isos=[f for f in glob.glob(os.path.join(d,'**','*'),recursive=True) if f.lower().endswith(('.iso','.bin','.img'))]
    print(isos)
    f=open(isos[0],'rb')
    f.seek(0); raw=f.read(12)
    sec,off=(2352,24) if raw==b'\0'+b'\xff'*10+b'\0' else (2048,0)
    def rd(l,n):
        b=b''
        for i in range((n+2047)//2048):
            f.seek((l+i)*sec+off); b+=f.read(2048)
        return b[:n]
    p=rd(16,2048); print(p[:8],p[40:72]); r=p[156:190]
    files=[]
    def walk(l,n,path,depth=0):
        b=rd(l,n); i=0
        while i<n:
            L=b[i]
            if L==0:
                i=(i//2048+1)*2048; continue
            e=b[i:i+L]; i+=L
            nm=e[33:33+e[32]]
            if nm in(b'\0',b'\1'): continue
            nm=nm.decode('latin1').split(';')[0]
            a,s=struct.unpack('<I',e[2:6])[0],struct.unpack('<I',e[10:14])[0]
            if e[25]&2 and depth<12: walk(a,s,path+nm+'/',depth+1)
            else: files.append((path+nm,a,s))
    walk(struct.unpack('<I',r[2:6])[0],struct.unpack('<I',r[10:14])[0],'')
    with open(os.path.join(out,'files.txt'),'w') as o:
        for x in files:o.write('%s\t%d\t%d\n'%x)
    print(len(files),'files'); 
    from collections import Counter
    c=Counter();n=Counter()
    for x in files:
        k=(x[0].split('/')[0] if '/' in x[0] else '.',os.path.splitext(x[0])[1].lower()); c[k]+=x[2]; n[k]+=1
    for k,v in c.most_common(50): print(k,n[k],v)
    for x in files:
        if '/' not in x[0]: print(x)
        base=os.path.basename(x[0]).upper()
        if '/' not in x[0] and x[2]<20_000_000 or base.endswith(('.ELF','.IRX')):
            open(os.path.join(out,base),'wb').write(rd(x[1],x[2]))
main()
