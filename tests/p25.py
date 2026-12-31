"""Generate discriminator samples from fixed test-header dibits, without audio."""
import array, random, subprocess, sys
headers = {
    0:'022103000030303231131332000013002',
    5:'022103111110132330230121103100313',
    10:'022103222320221032332300212220223',
    3:'022103030320113131302203032311232',
}
rng=random.Random(1802)
sync='111113113311333313133333'
def run(hz):
    raw=array.array('h',hz).tobytes()
    p=subprocess.run([sys.argv[1]],input=raw,capture_output=True,check=True)
    return [line.split()[1:] for line in p.stdout.decode().splitlines() if line]

def packet(k,corrupt=False):
    header=sync+headers[k]
    if corrupt:
        header=header[:-1]+str(int(header[-1])^1)
    tail=''.join(str(rng.randrange(4)) for i in range({0:396,5:864,10:864,3:72}[k]-57))
    return [(600,1800,-600,-1800)[int(d)] for d in header+tail for i in range(10)],tail

for sign in [1,-1]:
    for phase in range(10):
        data=[0]*(300+phase)
        want=[]
        for k in (0,5,10,5,3):
            block,tail=packet(k)
            data.extend(block)
            want.append(['293',str(k),tail])
        assert run([sign*x-1427 for x in data]+[0]*100)==want
bad,_=packet(5,True)
assert not run([0]*300+bad+[0]*200)
assert not run([rng.randint(-32768,32767) for _ in range(48000)])
print('PASS P25 headers and payload, 10 phases, both polarities, bad NID, noise')
