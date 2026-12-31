"""Generate a private sector package and a matching offline workbench."""
from pathlib import Path
import base64
import hashlib
import json
import sys
import zlib

ROOT = Path(__file__).resolve().parents[1]
NAME = 'Aleonic-0.18.7.bin'


def sha(data):
    return hashlib.sha256(data).hexdigest()


def encode(data):
    return base64.b64encode(data).decode('ascii')


def main(backup, work):
    if not __debug__:
        raise SystemExit('Python assertions must be enabled')
    chip = backup.read_bytes()
    if sha(chip) != (work/'input.sha256').read_text():
        raise SystemExit('Input changed since preparation')
    sys.path.insert(0, str(work/'installer/tools'))
    import model
    steps = model.prepare(chip)
    if not steps:
        raise SystemExit('No changes')
    target = steps[-1][0][2]
    jobs = []
    for job, dry, apply in steps:
        changes = [[i, sha(before), encode(after)]
                   for i, before, after in job[0] if before != after]
        jobs.append(dict(changes=changes, dry=encode(dry), apply=encode(apply)))
    payload = dict(model='DR-1802U', version='0.18.7',
                   stub=encode((work/'installer/out/stub.bin').read_bytes()),
                   target=sha(target[:0x2f0000]), targetSlots=sha(target[0x300000:0x357000]),
                   jobs=jobs, calibration=sha(chip[0x3ff008:0x3ff060]))
    raw = json.dumps(payload, separators=(',', ':')).encode()
    binary = b'AL18'+bytes.fromhex(sha(raw))+zlib.compress(raw, 9)
    with (work/NAME).open('xb') as f:
        f.write(binary)
    (work/'SHA256SUMS').write_text(f'{sha(binary)}  {NAME}\n')
    print(f'{len(jobs)} operations, {len(binary)} bytes. No device access.')


if __name__ == '__main__':
    main(*map(Path, sys.argv[1:]))
