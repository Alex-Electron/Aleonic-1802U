"""Jobs for the installer: lists of steps for flash/installer.c, made from the contents of the chip as they are now.
jobs.py <flash dump>: builds all of them and prints their sizes. A job is (sectors, steps, chip afterwards, slot, kind); a sector whose old and new contents are the same is only looked at."""
import os,sys,struct,zlib
sys.dont_write_bytecode=True; me=os.path.dirname(os.path.abspath(__file__)); OUT=me+'/../out/'; sys.path.insert(0,me); import pack; import re
def layout():
    with open(me+'/../boot/map.h') as f:
        return {k:int(v,16) for k,v in re.findall(r'#define (\w+)\s+(0x[0-9a-f]+)u',f.read())}
MODULE,PAIR,UNPAIR,RESTORE,START=1,2,3,4,5; M32=0xffffffff; RES_AT,SA,SB=0x3f000,0x300000,0x320000; RES_SUM=0xff4; HEAD=0x1000; OLD=0x88040010; NEW=0x88000000+RES_AT; ROOM=48128; CODE=0x1400; LOAD=layout()['MODULE_AT']
VERSION=36  # legacy resident ABI
AREA=(0x40000,0x254000)                                # program of the old firmware, up to its switch-on picture, which we exchange: sampled at every start
FULL=(0x40000,0x2b2000)                                # everything of the old firmware, with the picture as it is now and the radio core's program: every word is summed before anything is written
FF=b'\xff'*4096
pages=lambda at,d:[(at+i,d[i:i+256]) for i in range(0,len(d),256) if any(b!=255 for b in d[i:i+256])]
def rot(b,c=0):
    for w in struct.unpack('<%dI'%(len(b)//4),b): c=((c<<1|c>>31)+w)&M32
    return c
from functools import lru_cache
@lru_cache(maxsize=3)
def mix(b,c=0):                                        # tells zeros from ones, which rot does not
    for w in struct.unpack('<%dI'%(len(b)//4),b): c=(c^w)*0x9e3779b1&M32; c^=c>>16
    return c
def sample(chip,a=AREA[0],e=AREA[1]):
    c=0
    for i in range(a,e,256): c=((c<<1|c>>31)+struct.unpack_from('<I',chip,i+(i>>6&252))[0])&M32
    return c
def resident(code): assert len(code)<=RES_SUM; s=code.ljust(RES_SUM,b'\xff'); return s+struct.pack('<I',rot(s,1))      # everything up to the pair
def head(img,seq,chip,version=VERSION,good=0x600dc0de,load=LOAD,night=None): h=struct.pack('<9I',0x53484c32,seq,seq^M32,len(img),load,version,0x88000000+AREA[0],0x88000000+AREA[1],sample(chip) if night is None else night); return h+struct.pack('<2I',zlib.crc32(img,zlib.crc32(h)),good)
def sect(before,after,l): return [(k,bytes(before[k:k+4096]),bytes(after[k:k+4096])) for k in l]
def module(chip,img,slot=SA,seq=1,parts=None):
    """the module, and at last its head with the word that makes it valid. `parts`: sectors of the module in each job; None = as many as fit"""
    n=(len(img)+4095)//4096; body=img.ljust(n*4096,b'\xff'); h=head(img,seq,chip); assert n*4096+HEAD<=0x20000
    if parts is None:
        for k in range(2 if n>=30 else 1,9):
            q=[(n*(i+1)+k-1)//k-(n*i+k-1)//k for i in range(k)]; r=module(chip,img,slot,seq,q)
            if all(len(pack.image(image(j,1,1)))<=ROOM for j in r): return r      # exactly as a repeat is sent, or it could be too big when it is needed
        raise SystemExit('the module does not fit')
    r=[]; now=bytes(chip); at=0
    for i,k in enumerate(parts):
        a=bytearray(now); own=[slot+HEAD+4096*j for j in range(at,at+k)]; last=i==len(parts)-1; look=[slot+HEAD+4096*j for j in range(at)]; st=[]
        if not i: own=[slot]*(now[slot:slot+4096]!=FF)+own          # an old head goes first: from then on this place counts as empty
        used=[s for s in own if now[s:s+4096]!=FF]; st=[(s,b'') for s in used]
        for s in used: a[s:s+4096]=FF
        d=body[at*4096:(at+k)*4096]; a[slot+HEAD+at*4096:slot+HEAD+(at+k)*4096]=d; st+=pages(slot+HEAD+at*4096,d); at+=k
        if last: a[slot:slot+44]=h; st+=[(slot,h[:40]),(slot+40,h[40:])]; own=[slot]*(slot not in own)+own
        same=[s for s in own if now[s:s+4096]==a[s:s+4096]]; st=[x for x in st if x[0]&~4095 not in same]      # a sector that keeps its contents is not touched
        r.append((sect(now,a,own)+sect(a,a,look),st,bytes(a),slot,MODULE)); now=bytes(a)
    return r
def pair(chip,kind,slot=SA,code=None):
    """START: one erase, then the start part; the pair stays blank, which means Night. PAIR: the address, its inverse last; no erase. UNPAIR: eight zero bytes over the pair; no erase. RESTORE: the old sector again.
    Before every erase the writer itself puts zeros over the pair, in a way that can be broken off anywhere (unpair() in installer.c): at no moment may it be valid with half a start part in front of it"""
    a=bytearray(chip); at=RES_AT; k=at+0xff8; st=[]
    if kind==UNPAIR: a[k:k+8]=bytes(8); st=[(k,bytes(8))]
    elif kind==PAIR: a[k:k+8]=struct.pack('<2I',NEW,NEW^M32); st=[(k,a[k:k+4]),(k+4,a[k+4:k+8])]
    elif kind==START: r=resident(code); a[at:at+4096]=r+b'\xff'*8; st+=[(at,b'')]+pages(at,r)
    else: a[at:at+4096]=bytes(0xff8)+struct.pack('<2I',OLD,OLD^M32); st+=[(at,b'')]+[(at+i*256,bytes(256 if i<15 else 0xf8)) for i in range(16)]+[(k,a[k:k+4]),(k+4,a[k+4:k+8])]
    s=sect(chip,a,[at])
    if kind in(PAIR,START): n=(struct.unpack_from('<I',chip,slot+12)[0]+4095)//4096; s+=sect(chip,chip,[slot]+[slot+HEAD+4096*i for i in range(n if n<32 else 14)])
    return s,[(x,bytes(y)) for x,y in st],bytes(a),slot,kind
def image(job,again=0,stay=0):
    """what the stub loads in place of the module. After an interruption (again) the sectors of this job are erased first. stay: no firmware starts afterwards, the program waits for a reset over the cable"""
    s,st,after,slot,kind=job; code=open(OUT+'installer.img','rb').read(); assert len(code)<=CODE
    if again and kind==MODULE: own=[k for k,a,b in s if a!=b]; st=[(k,b'') for k in own]+[x for x in st if x[1]]
    n=36+480+12*len(st); body=b''; tab=b''
    for a,b in st: tab+=struct.pack('<3I',a,len(b),n+len(body) if b else 0); body+=b+bytes(-len(b)%4)
    lo,hi=FULL if kind in(MODULE,PAIR,START) else (0,0); assert len(s)<=40
    j=struct.pack('<9I',0x33424f4a,kind,0x88000000+slot,(1 if again else 0)|(2 if stay else 0),len(s),len(st),lo,hi,mix(after[lo:hi]) if hi else 0)+b''.join(struct.pack('<3I',k,zlib.crc32(a),zlib.crc32(b)) for k,a,b in s).ljust(480,b'\0')+tab+body
    m=bytearray(code.ljust(CODE,b'\0')+j+bytes(-len(j)%4)); struct.pack_into('<2I',m,8,len(m),LOAD+len(m)); assert len(m)<=0x30000,'job too big for the module area'; return bytes(m)
