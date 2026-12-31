"""tables of the coder: gen_coder.py > coder_tables.h"""
import numpy as np
N=512; HALF=110; PH=140; W=np.hamming(221); P=np.hanning(283)[1:-1]; W2=P**2/(P**2).sum()
def out(k,n,v): print('static const %s %s[%d]={%s};'%(k,n,len(v),','.join(str(int(round(x))) for x in v)))
print('/* made by gen_coder.py */'); out('u16','t_look',W[HALF:]*32768)              # window of the spectrum, from its middle on
out('u16','t_hear',W2[PH:]*2**21)                                                  # window of the pitch, sum of all = 2^21
print('enum { HEAR4=%d };'%round((W2**2).sum()*2**24))                               # sum of its squares, 1/2^24
_w=np.zeros(16*N); _w[:HALF+1]=W[HALF:]; _w[-HALF:]=W[:HALF]; S=np.fft.rfft(_w).real; out('s16','t_lobe',S[:273]/S[0]*4096); print('enum { LOBE0=%d,POWER0=%d };'%(round(S[0]*256),round((W**2).sum()*256)))
f=np.arange(-20,21)+0.; h=np.sinc(f/4.)*np.hamming(41)/4.; h/=h.sum(); out('s16','t_low',h[20:]*32768)                 # low pass 1000 Hz, half of it
out('s16','t_turn',[16384*np.cos(2*np.pi*i/N) for i in range(N)])
