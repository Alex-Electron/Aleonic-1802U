"""Public-tree hygiene. Ownership and machine-code provenance require human review."""
from pathlib import Path
import subprocess, re
files=subprocess.check_output(['git','ls-files','-z']).decode().split('\0')
for name in filter(None,files):
    path=Path(name)
    if name.startswith('development/') and path.name in {
        'input.sha256','core.h','ramp.h','body.h','bcpu_am_code.h','tables.h','releases.js'}:
        raise SystemExit('Generated build input: '+name)
    if name=='development/firmware/radio.h':
        raise SystemExit('Generated unit parameters')
    if path.is_symlink() or 'private' in path.parts:
        raise SystemExit('Private path or symlink: '+name)
    if name=='web/boot.png' or re.fullmatch(r'docs/screens/((en|ru)-(start|backup|channels|calibration)|radio-(home|spectrum|menu|audio))\.png',name):
        data=path.read_bytes()
        if len(data)>1000000 or not data.startswith(b'\x89PNG\r\n\x1a\n') or not data.endswith(b'IEND\xaeB`\x82'):
            raise SystemExit('Invalid screenshot: '+name)
        continue
    if path.suffix.lower() not in {'.c','.h','.py','.sh','.js','.cjs','.css','.html','.md','.yml','.json','.svg','.s','.ld'} and name not in {'development/speech/LICENSE','.gitignore','.gitattributes','LICENSE','VERSION','Makefile'}:
        raise SystemExit('Unreviewed file type: '+name)
    data=path.read_bytes()
    if b'\x00' in data or re.search(rb'/(Users|home)/[a-zA-Z0-9_-]+/',data):
        raise SystemExit('Binary or local path: '+name)
    if name.startswith('firmware/') and re.search(rb'(?i)night|from_flash|level_offsets|core_flash|taps_flash|squelch_flash',data):
        raise SystemExit('Review dependency: '+name)
print('PASS public tree guard')
