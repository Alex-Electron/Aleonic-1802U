import struct, jobs, pack
BODY,BODY2,AT,END,AT2,END2=6,7,0x2b2000,0x2f0000,0x340000,0x357000
img=open(jobs.OUT+'loader.img','rb').read(); body=open(jobs.OUT+'body.bin','rb').read()
body1,body2=body[:0x3e000],body[0x3e000:]
AREA1=[AT+4096*k for k in range((len(body1)+4095)//4096)]
AREA2=[AT2+4096*k for k in range((len(body2)+4095)//4096)] if body2 else []
AREA=AREA1+AREA2
assert len(body1)<=END-AT and len(body2)<=END2-AT2 and (not AREA1 or AREA1[-1]<END) and (not AREA2 or AREA2[-1]<END2)
def _split_chunk(chip,area,base,chunk,kind,size=None):
    d=chunk.ljust(4096*len(area),b'\xff'); r=[]; now=bytes(chip); k=0
    while k<len(area):
        n=min(size or 14,len(area)-k)
        while True:
            own=area[k:k+n]; a=bytearray(now); st=[]
            for s in own:
                new=d[s-base:s-base+4096]
                if now[s:s+4096]==new: continue
                if now[s:s+4096]!=jobs.FF: st.append((s,b''))
                st+=jobs.pages(s,new); a[s:s+4096]=new
            j=(jobs.sect(now,a,own),st,bytes(a),jobs.SB,kind)
            if n==1 or len(pack.image(jobs.image(j,1,1)))<=jobs.ROOM: break
            n-=1
        r.append(j); now=bytes(a); k+=n
    return r,now
def split(chip,size=None):
    """the big part in jobs that fit into the loading place; writes only what differs"""
    r1,now=_split_chunk(chip,AREA1,AT,body1,BODY,size)
    if not body2: return r1
    r2,_=_split_chunk(now,AREA2,AT2,body2,BODY2,size)
    return r1+r2
image0=jobs.image
def image(job,again=0,stay=0):
    """jobs.image with the sum of the old firmware for BODY / BODY2 too"""
    if job[4] not in(BODY,BODY2): return image0(job,again,stay)
    s,st,after,slot,kind=job; st=[(k,b'') for k,a,b in s if a!=b]+[x for x in st if x[1]] if again else st; m=bytearray(image0((s,st,after,slot,jobs.MODULE),0,stay)); at=jobs.CODE; assert struct.unpack_from('<2I',m,at)==(0x33424f4a,jobs.MODULE)
    struct.pack_into('<I',m,at+4,kind); struct.pack_into('<I',m,at+12,(1 if again else 0)|(2 if stay else 0)); return bytes(m)
jobs.image=image
