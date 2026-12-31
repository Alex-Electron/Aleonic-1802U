"""Offline plan and byte-level flash simulation. No device I/O."""
from pathlib import Path
import hashlib
import jobs, parts, pack

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / 'out'
NIGHT = '82ffd4a6a9c8eeb35a261c5c261ed79bb2c0195f8673ef5f98adf102f321976e'
B31 = '53df2551c43535fcd5c3452345e9ac696fc75df4a6a92b9c760a3324e37941ba'
B32 = 'a92752c9265b0a62dc7b7b7fd46c27c393666c7cb890c42bcebf992c202ad7ce'
sha = lambda b: hashlib.sha256(b).hexdigest()


def require(ok, message):
    if not ok:
        raise ValueError(message)


def verify():
    require(__debug__, 'Run without -O')
    names = set()
    for line in (OUT / 'SHA256SUMS').read_text().splitlines():
        digest, name = line.split()
        require(sha((OUT / name).read_bytes()) == digest, 'Bad package: ' + name)
        names.add(name)
    require(names == set('big.bin body.bin dump.bin installer.img loader.img own.bin resident.bin stub.bin'.split()), 'Incomplete package')
    require(parts.body == (OUT/'big.bin').read_bytes() and
            parts.img.endswith((OUT/'own.bin').read_bytes()), 'Mismatched firmware')


def identify(b):
    require(len(b) == 0x400000, 'Expected one raw 4 MiB backup')
    key = sha(b[:0x2f0000] + b[0x300000:0x357000])
    if key == NIGHT:
        require(b[0x2f0000:0x300000] == jobs.FF*16, 'Unexpected profile data')
        return 'Night'
    if key == B31:
        return '0.18.5 B31'
    if key == '5786f8844ef88b9daa6c42f80689991abb3b1403bad8f6bbaeed6a9709b72fc2':
        return '0.18.7 B1'
    if key == B32:
        return '0.18.7 B32'
    raise ValueError('Unknown base or partial installation. Keep your backup. No write allowed.')


def plan(chip):
    verify()
    fresh = identify(chip) == 'Night'
    require(identify(chip) in ('Night','0.18.5 B31'), 'Already installed')
    require(any(chip[0x3a0000:]) and chip[0x3a0000:] != jobs.FF*96, 'Empty device data')
    steps = parts.split(chip,size=8)
    steps.extend(jobs.module(steps[-1][2], parts.img, jobs.SB, 1 if fresh else 32))
    if fresh:
        steps.append(jobs.pair(steps[-1][2], jobs.START, jobs.SB, (OUT/'resident.bin').read_bytes()))
        steps.append(jobs.pair(steps[-1][2], jobs.PAIR, jobs.SB))
    allowed = set(parts.AREA) | set(range(jobs.SB, jobs.SB+0x20000, 4096))
    if fresh:
        allowed.add(jobs.RES_AT)
    previous = chip
    for sectors, writes, after, slot, kind in steps:
        require(slot == jobs.SB and len(after) == len(chip), 'Slot or size mismatch')
        changed = {i for i in range(0,len(chip),4096) if previous[i:i+4096] != after[i:i+4096]}
        require(changed <= allowed and changed == {i for i,a,b in sectors if a!=b}, 'Illegal sector')
        for i,a,b in sectors:
            require(previous[i:i+4096] == a and after[i:i+4096] == b, 'Model mismatch')
        image = bytearray(previous)
        for i,data in writes:
            require(i & ~4095 in changed and (i%256)+len(data)<=256, 'Invalid page')
            if not data:
                require(i%4096==0, 'Unaligned erase')
                image[i:i+4096] = jobs.FF
            else:
                for k,v in enumerate(data):
                    image[i+k] &= v
        require(image == after, 'Flash simulation failed')
        previous = after
    final = steps[-1][2]
    h = final[jobs.SB:jobs.SB+44]
    require(h == jobs.head(parts.img, 1 if fresh else 32, chip), 'Loader header mismatch')
    require(final[jobs.SB+4096:jobs.SB+4096+len(parts.img)] == parts.img, 'Loader mismatch')
    require(chip[0x357000:] == final[0x357000:] and
            chip[0x2f0000:0x300000] == final[0x2f0000:0x300000], 'Protected area changed')
    return [j for j in steps if j[1]]


def encode(job, dry):
    item = (job[0], []) + job[2:] if dry else job
    data = pack.image(jobs.image(item,0,1))
    require(len(data)<=jobs.ROOM, 'Job too large')
    return data


def prepare(chip):
    return [(job, encode(job, True), encode(job, False)) for job in plan(chip)]
