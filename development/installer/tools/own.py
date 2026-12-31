"""Takes the build of firmware (own.bin, big.bin, own.sym) for the slot: flash/own.bin, flash/body.h, out/body.bin. Then tools/build.sh"""
import os,struct,zlib
from symbols import address
H=os.path.dirname(os.path.abspath(__file__))+'/../'; S=H+'../firmware/'; own=open(S+'own.bin','rb').read(); big=open(S+'big.bin','rb').read(); own+=bytes(-len(own)%4); big+=bytes(-len(big)%4)
sym={l.split()[-1]:address(l.split()[0]) for l in open(S+'own.sym')}; c=0
for w in struct.unpack('<%dI'%(len(big)//4),big): c=((c<<1|c>>31)+w)&0xffffffff
assert len(big)<=0x55000 and len(own)<=0x6c00 and sym['_start']==0x81c08000 and sym['big_begin']==0x82140000
b1=big[:0x3e000]; b2=big[0x3e000:]
open(H+'flash/own.bin','wb').write(own); open(H+'out/body.bin','wb').write(big)
open(H+'flash/body.h','w').write(
    '#define BODY1_AT 0x2b2000u\n'
    '#define BODY1_WORDS %du\n'
    '#define BODY2_AT 0x340000u\n'
    '#define BODY2_WORDS %du\n'
    '#define BODY_CRC 0x%08xu\n'
    '#define BODY_SUM 0x%08xu\n'
    '#define OWN_WORDS %du\n'
    '#define LOADED_AT 0x%08xu\n'%(len(b1)//4,len(b2)//4,zlib.crc32(big),c,len(own)//4,sym['loaded']|0xa0000000)
)
