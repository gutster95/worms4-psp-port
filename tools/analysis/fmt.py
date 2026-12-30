import sys,struct,zipfile,io,os,re
from collections import Counter
f=open(sys.argv[1],'rb'); f.seek(678355*2048); z=zipfile.ZipFile(io.BytesIO(f.read(114437033)))
L=z.infolist(); ext=lambda i:os.path.splitext(i.filename)[1].lower()
def hexd(b,n=96):
    for o in range(0,min(n,len(b)),16): print('   %04x '%o+b[o:o+16].hex(' ')+'  '+''.join(chr(c) if 32<=c<127 else '.' for c in b[o:o+16]))
for e in('.csh','.xan','.hmp','.tga','.xom'):
    x=[i for i in L if ext(i)==e]
    mg=Counter(z.read(i)[:4] for i in x); print('=====',e,len(x),'magics',mg.most_common(6))
    print(' sizes',Counter(i.file_size for i in x).most_common(5))
    for i in (x[0],x[len(x)//2]): print(' ',i.filename,i.file_size); hexd(z.read(i))
# XOM: declared types and instance counts, taken from the TYPE records
tc=Counter(); fc=Counter(); bad=0
for i in L:
    if ext(i) not in('.xom','.xan','.csh'): continue
    b=z.read(i)
    if b[:4]!=b'MOIK': bad+=1; continue
    n=struct.unpack_from('<I',b,24)[0]; p=64
    for k in range(n):
        if b[p:p+4]!=b'TYPE': bad+=1; break
        nm=b[p+32:p+64].split(b'\0')[0].decode('latin1'); c=struct.unpack_from('<I',b,p+8)[0]
        tc[nm]+=c; fc[(ext(i),nm)]+=1; p+=64
print('not parsed',bad); print('types',len(tc))
for k,v in tc.most_common(70): print('  %-34s %d'%(k,v))
print([ (k[1],v) for k,v in fc.items() if k[0] in('.xan','.csh')][:60])
c=Counter()
for i in L:
    if ext(i)=='.tga': b=z.read(i); c[(b[2],struct.unpack_from('<HH',b,12),b[16])]+=1
print('tga (type,size,bpp)',c.most_common(12))
