"""Pack only LCD drawing code, word aligned. Static bounded input, no on-air data."""
import struct,sys
def pack(raw):
    a=struct.unpack('<%dI'%(len(raw)//4),raw)
    prior={}
    buf=bytearray()
    i=0
    while i<len(a):
        mask=len(buf)
        buf.append(0)
        for bit in range(8):
            if i>=len(a): break
            best=0
            for j in reversed(prior.get(a[i],())):
                if i-j>4096: break
                n=1
                while n<16 and n+i<len(a) and a[j+n]==a[i+n]: n+=1
                if n>best: best,delta=n,i-j
                if n==16:break
            if best:
                buf[mask]|=1<<bit
                buf.extend(struct.pack('<H',(best-1)*4096+delta-1))
            else:buf.extend(struct.pack('<I',a[i]))
            for k in range(i,i+max(1,best)):prior.setdefault(a[k],[]).append(k)
            i+=max(1,best)
    return bytes(buf)
def unpack(b,n):
    out=bytearray()
    j=0
    while len(out)<n:
        m=b[j];j+=1
        for bit in range(8):
            if len(out)==n:break
            if m>>bit&1:
                z=struct.unpack_from('<H',b,j)[0];j+=2
                off=4*((z&4095)+1)
                assert off<=len(out)
                for _ in range((z>>12)+1):
                    i=len(out)-off;out.extend(out[i:i+4])
            else:
                assert j+4<=len(b)
                out.extend(b[j:j+4]);j+=4
        assert len(out)<=n
    return bytes(out),j
if __name__=='__main__':
    raw=open('draw.raw','rb').read()
    b=pack(raw)
    assert unpack(b,len(raw))==(raw,len(b))
    room=int(sys.argv[1]) or ((len(b)+255)//64)*64
    assert len(b)<=room
    print('LCD bytes',len(raw),len(b),room,file=sys.stderr)
    print(room)
    open('draw.bin','wb').write(b.ljust(room,bytes(1)))
