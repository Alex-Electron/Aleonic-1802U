"""tables of the speech decoder, whole numbers, out of the published quantiser tables (TIA-102.BABA-1 annexes): gen_tables.py > tables.h"""
import re,os,math
from pathlib import Path
t=Path(__file__).with_name('ambe3600x2450_const.h').read_text(); t=re.sub(r'/\*.*?\*/','',t,flags=re.S)
def get(n): b=re.search(r'\b%s(?:\[\d+\])+ *= *(\{.*?\});'%n,t,re.S)[1]; return [float(x) for x in re.findall(r'-?\d+\.?\d*(?:e-?\d+)?',b)]
def out(kind,name,v,q=1): v=[round(x*q) for x in v]; assert kind!='s16' or max(map(abs,v))<32768,name; print('static const %s %s[%d]={%s};'%(kind,name,len(v),','.join(map(str,v))))
print('/* made by gen_tables.py */')
v=get('AmbeVuv'); assert len(v)==256; out('u8','t_voiced',[sum(int(v[8*r+c])<<c for c in range(8)) for r in range(32)])
v=get('AmbeLmprbl'); assert len(v)==228; out('u8','t_blocks',v)
for n,k in(('AmbeDg',32),('AmbePRBA24',1536),('AmbePRBA58',512),('AmbeHOCb5',128),('AmbeHOCb6',64),('AmbeHOCb7',64),('AmbeHOCb8',32)): v=get(n); assert len(v)==k,(n,len(v)); out('s16','t_'+n[4:].lower(),v,4096)
f=[2**(-4.322605-.0220427*b) for b in range(120)]; out('u32','t_step',f,2**32); out('u8','t_bands',[min(56,max(9,int(.9254*.5/x))) for x in f])
out('s16','t_cos',[math.cos(2*math.pi*i/2048) for i in range(513)],16384)
out('u16','t_exp',[2**(i/256)-1 for i in range(257)],65535); out('u16','t_log',[math.log2(1+i/256) for i in range(257)],65535)
ws=lambda n: 1. if abs(n)<=55 else max(0.,1-(abs(n)-55)/50)
out('u16','t_fall',[ws(n) for n in range(106)],32768); a=[ws(n) for n in range(160)]; b=[ws(n-160) for n in range(160)]
out('u16','t_share',[a[n]/math.hypot(a[n],b[n]) for n in range(106)],32768)
