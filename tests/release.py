"""Only temporary simulated records. No release command or network access."""
from pathlib import Path
import tempfile, hashlib, subprocess, sys, json, os

script=Path(__file__).resolve().parents[1]/'tools/accept.py'
tag='v0.0.0'
fields='ownership independent_boot bcpu factory_preservation first_install update recovery cold_boot fm dmr p25 cps calibration listener'.split()
extra='no_night_build no_night_install no_night_runtime no_night_recovery no_legacy_payload'.split()
with tempfile.TemporaryDirectory() as tmp:
    root=Path(tmp)
    (root/'acceptance').mkdir()
    (root/'dist').mkdir()
    record=root/'acceptance'/(tag+'.json')
    report=record.with_suffix('.md')
    report.write_text('Synthetic test only')
    data={key:True for key in fields+extra}
    data.update(tag=tag,known_defects=[],reviewer='test',evidence_sha256=hashlib.sha256(report.read_bytes()).hexdigest())

    def check(error='',binary=b'test'):
        (root/'dist/Aleonic.bin').write_bytes(binary)
        record.write_text(json.dumps(dict(data,sha256=hashlib.sha256(binary).hexdigest())))
        proc=subprocess.run([sys.executable,str(script)],cwd=root,env=dict(os.environ,GITHUB_REF_NAME=tag),
                            capture_output=True,text=True)
        assert proc.returncode==bool(error) and error in proc.stderr,proc

    check()
    for key in extra:
        del data[key]
        check('Missing acceptance: '+key)
        data[key]=False
        check('Missing acceptance: '+key)
        data[key]=True
    check('Development package',b'AL18test')
    report.write_text('Changed')
    check('Missing or changed')
    report.unlink()
    check('Missing or changed')
print('PASS release requires independence, reviewed evidence and a non-AL18 image')
