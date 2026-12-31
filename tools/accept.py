"""Block release unless a matching board acceptance record exists."""
import json, os, re, hashlib
from pathlib import Path
tag=os.environ.get('GITHUB_REF_NAME','')
if not re.fullmatch(r'v[0-9]+\.[0-9]+\.[0-9]+',tag):
    raise SystemExit('No release tag')
record=Path('acceptance')/(tag+'.json')
if not record.is_file():
    raise SystemExit('No approved hardware report')
r=json.loads(record.read_text())
if r.get('tag')!=tag or r.get('known_defects')!=[] or not isinstance(r.get('reviewer'),str) or not r['reviewer'].strip():
    raise SystemExit('Incomplete acceptance')
for key in ('no_night_build','no_night_install','no_night_runtime','no_night_recovery',
            'no_legacy_payload','ownership','independent_boot','bcpu','factory_preservation','first_install',
            'update','recovery','cold_boot','fm','dmr','p25','cps','calibration','listener'):
    if r.get(key) is not True:
        raise SystemExit('Missing acceptance: '+key)
image=Path('dist/Aleonic.bin').read_bytes()
if not image or image.startswith(b'AL18'):
    raise SystemExit('Development package cannot be released')
evidence=record.with_suffix('.md')
if not evidence.is_file() or not evidence.read_text().strip() or hashlib.sha256(evidence.read_bytes()).hexdigest()!=r.get('evidence_sha256'):
    raise SystemExit('Missing or changed independence report')
if hashlib.sha256(image).hexdigest()!=r.get('sha256'):
    raise SystemExit('Binary differs from the accepted device build')
print('PASS approval record and image digest')
