"""Literal SHD1 frames with round-trip verification."""
import struct
def pack(d):
    # At most eight sectors per job. A literal-only SHD1 stream has
    # a predictable bound and needs no search while the monitor waits.
    return b''.join(b'\x00'+d[i:i+8] for i in range(0,len(d),8))
def unpack(s,n,d=b''):
    d=bytearray(d); p=[0,0,0]; o=0                      # d: what the pieces before have left
    def byte(): p[0]+=1; return s[p[0]-1]
    def bit():
        if not p[2]: p[1]=byte(); p[2]=8
        p[2]-=1; return p[1]>>p[2]&1
    def gamma():
        v=1
        while bit(): v=v*2+bit()
        return v
    while len(d)<n:
        if not bit(): d.append(byte()); continue
        if bit(): k=gamma()
        else: o=(gamma()-1)*256+byte()+1; k=gamma()+1
        for _ in range(k): d.append(d[-o])
    assert p[0]==len(s); return bytes(d)
def total(d):
    c=0
    for w in struct.unpack('<%dI'%(len(d)//4),d): c=((c<<1|c>>31)+w)&0xffffffff
    return c
def image(d):
    assert len(d)%4==0
    d=bytes(d)
    s=pack(d)
    assert unpack(s,len(d))==d
    p=struct.pack('<III',0x53484431,len(d),total(d))+s
    return p+bytes(-len(p)%4)
