"""Create a new RAM staging copy. Never change an existing payload or access USB."""
import hashlib
import json
from pathlib import Path
import re
import struct
import sys
import time

runs = Path(__file__).resolve().parents[1] / 'local/runs'
run = Path(sys.argv[1]).resolve()
if run.parent != runs or not __debug__:
    raise SystemExit('Expected a direct local/runs child with assertions enabled')
source = (run / 'integrated.bin').read_bytes()
manifest = json.loads((run / 'manifest.json').read_text())
assert source[:4] == b'XNUP' and struct.unpack_from('<I', source, 4)[0] == len(source)-8
pos = 8
seen = set()
result = bytearray(source)
now = str(int(time.time())).encode()
while pos < len(source):
    key, n, reserved = struct.unpack_from('<16sII', source, pos)
    pos += 24
    key = key.rstrip(b'\0').decode()
    assert reserved == 0 and pos+n <= len(source)
    if not key:
        assert n == 0 and pos == len(source)
        break
    data = source[pos:pos+n]
    assert key not in seen and hashlib.sha256(data).hexdigest() == manifest[key]
    seen.add(key)
    if key == 'cmdline':
        matches = list(re.finditer(rb'(?<!\S)epoch=(\d{10})(?=\s|\0)', data))
        assert len(matches) == 1 and len(now) == 10
        a, b = matches[0].span(1)
        result[pos+a:pos+b] = now
    pos += (n+15) & ~15
assert not key and seen == {'cmdline','kernel','ramdisk','boot','usb'} == set(manifest)
dest = run / ('stage-' + now.decode() + '.bin')
with dest.open('xb') as f:
    f.write(result)
print(dest.name, hashlib.sha256(result).hexdigest())
