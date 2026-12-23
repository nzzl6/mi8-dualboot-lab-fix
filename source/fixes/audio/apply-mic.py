from pathlib import Path
import sys
root = Path(sys.argv[1])
def get(name):
    path=root/name
    return path,path.read_text()
def replace(text,old,new,count=1):
    assert text.count(old)==count,(old,text.count(old),count)
    return text.replace(old,new)
file, text = get('bsd/dev/mi8_rproc.c')
text = replace(text, 'strlcpy(id, name, sizeof(id));',
    'memcpy(id, name, strnlen(name, sizeof(id)));')
probe = (Path(sys.argv[2]) / 'probe.c.inc').read_text()
symbol = 'static bool __attribute__((noinline))\nadsp_audio_handshake('
assert text.count(symbol) == 1
text = text.replace(symbol, probe + symbol, 1)
anchor = '\tif (last >= 13) {\n\t\t/* Old diagnostic modes'
new = (
    '\tuint32_t slim_probe = 0;\n'
    '\tif (last == 9 && PE_parse_boot_argn("mi8_mic_probe", &slim_probe, sizeof(slim_probe)) && slim_probe == 1) {\n'
    '\t\treturn adsp_slimbus_probe(&cfg);\n'
    '\t}\n'
)
assert text.count(anchor) == 1
file.write_text(text.replace(anchor, new + anchor, 1))

