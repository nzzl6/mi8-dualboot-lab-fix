#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Extract EEPROM power settings from a private QTI V1.1.0 module; never emit blobs."""
import argparse, hashlib, json, struct
from pathlib import Path

def require(ok, message):
    if not ok:
        raise ValueError(message)

def extract(data):
    require(0xa0 <= len(data) <= 16*1024*1024, 'Invalid module size')
    require(data.startswith(b'QTI Chromatix Header') and
            b'ParameterParser V1.1.0' in data[:0x60], 'Unsupported module format')
    count = struct.unpack_from('<I', data, 0x9c)[0]
    require(2 <= count <= 64 and 0xa0 + count*12 <= len(data), 'Invalid section directory')
    entries = [struct.unpack_from('<3I', data, 0xa0+i*12) for i in range(count)]
    table, pool = entries[0][1], entries[1][1]
    require(0xa0+count*12 <= table < pool <= len(data) and
            (pool-table) % 64 == 0 and (pool-table)//64 <= 65536, 'Invalid symbol table')
    syms = {}
    for at in range(table, pool, 64):
        sid = struct.unpack_from('<I', data, at)[0]
        name = data[at+4:at+36]
        require(b'\0' in name, 'Unterminated symbol')
        name = name.split(b'\0', 1)[0].decode('ascii')
        ref, size = struct.unpack_from('<2i', data, at+56)
        require(sid not in syms and ref >= 0 and size >= 0 and
                ref <= len(data)-pool and size <= len(data)-pool-ref, 'Invalid symbol range/id')
        syms[sid] = (name, ref, size)
    def value(sid, name):
        require(sid in syms and syms[sid][0] == name, 'Wrong symbol reference: '+name)
        _, ref, size = syms[sid]
        return data[pool+ref:pool+ref+size]
    ids = [sid for sid, v in syms.items() if v[0] == 'EEPROMDriverData']
    require(len(ids) == 1, 'Expected one EEPROM driver')
    driver = value(ids[0], 'EEPROMDriverData')
    # V1.1 EEPROMDriverData is packed: slave u16 at 20, addr type u32 at 22;
    # up/down count + symbol pairs at 34/42, not sensorDriverData offsets.
    require(len(driver) == 604, 'Unsupported EEPROM driver layout')
    nname, name_id = struct.unpack_from('<2I', driver, 12)
    name = value(name_id, 'EEPROMName')
    require(nname == len(name) and 0 < nname <= 128, 'Invalid EEPROM name length')
    name = name.rstrip(b'\0').decode('ascii')
    slave = struct.unpack_from('<H', driver, 20)[0]
    addr_type = struct.unpack_from('<I', driver, 22)[0]
    require(slave <= 0xfe and not slave & 1 and addr_type in (1, 2), 'Invalid EEPROM bus parameters')
    result = dict(schema=1, module_sha256=hashlib.sha256(data).hexdigest(),
                  eeprom_name=name, slave_8bit=slave, slave_7bit=slave>>1,
                  address_bytes=addr_type)
    for field, offset in [('power_up', 34), ('power_down', 42)]:
        n, sid = struct.unpack_from('<2I', driver, offset)
        raw = value(sid, 'powerSetting')
        require(1 <= n <= 32 and len(raw) == n*12, 'Invalid EEPROM power array')
        steps = [dict(zip(('kind', 'value', 'delay_ms'), struct.unpack_from('<3I', raw, i*12)))
                 for i in range(n)]
        require(all(s['kind'] <= 16 and s['delay_ms'] <= 1000 for s in steps),
                'Unsupported power step')
        result[field] = steps
    return result

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('module', type=Path)
    p.add_argument('--sha256', required=True)
    p.add_argument('--out', type=Path, required=True)
    a = p.parse_args()
    data = a.module.read_bytes()
    require(hashlib.sha256(data).hexdigest() == a.sha256, 'Module SHA-256 mismatch')
    result = extract(data)
    with a.out.open('x') as f:
        json.dump(result, f, indent=2)
        f.write('\n')

if __name__ == '__main__':
    main()
