from pathlib import Path
import sys

path = Path(sys.argv[1]) / 'xnu-src/xnu-8796.121.2/bsd/dev/redwood_apple80211.c'
text = path.read_text()
old = 'static const uint8_t has[] = { 2, 3, 6, 9, 10, 14, 17, 19 };'
new = 'static const uint8_t has[] = { 1, 2, 3, 6, 9, 10, 12, 14, 17, 19 };'
if text.count(old) != 1:
    raise SystemExit('capability bitmap not found exactly once')
text = text.replace(old, new)
old = "header's version word). AES, AES-CCM, power management, short slot and preamble, WPA2, WME,"
new = "header's version word). TKIP, AES, AES-CCM, power management, short slot and preamble, WPA2, WME,"
if text.count(old) != 1:
    raise SystemExit('capability comment first line not found exactly once')
text = text.replace(old, new)
old = "short guard interval at 20 MHz. Read wrong, the framework sees no WPA2 and builds no join"
new = "short guard interval at 20 MHz. Read wrong, the framework sees no WPA2 or no TKIP and builds no join"
if text.count(old) != 1:
    raise SystemExit('capability comment second line not found exactly once')
text = text.replace(old, new)
path.write_text(text)
