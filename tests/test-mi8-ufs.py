"""Verify staging without modifying the original UFS driver."""
from pathlib import Path
import runpy

root = Path(__file__).resolve().parents[1]
stage = runpy.run_path(str(root / 'source/fixes/storage/prepare-sheng-ufs.py'))['stage']
source = (root / 'local/camera-port-inspect/xnu-bsd-dev/redwood_ufshc.c').read_text()
patched = stage(source)
start = patched.index('if (ocs == OCS_INVALID)')
end = patched.index('if (ocs != OCS_SUCCESS || (r[0]', start)
assert patched[start:end].count('hc_off();') == 1
assert patched[start:end].index('hc_off();') < patched[start:end].index('return EIO;')
for invalid in (patched, '', source + source):
    try:
        stage(invalid)
    except ValueError:
        continue
    raise AssertionError('ambiguous or modified input accepted')
print('PASS UFS completion guard placement and invalid inputs')
