"""Overlay the GENI GNSS diagnostic on the existing dipper XNU source."""
import argparse
from pathlib import Path

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("xnu", type=Path)
args = parser.parse_args()
here = Path(__file__).resolve().parent
dev = args.xnu / "bsd/dev"
entry = dev / "mi8_rproc.c"
config = args.xnu / "bsd/conf/files"
source = entry.read_text(encoding="utf-8")
files = config.read_text(encoding="utf-8")
anchor = "/* Called while the system starts (bsd/dev/redwood_input.c). */"
hook = "\tRedwoodOLYHALStart();"
if source.count(anchor) != 1 or source.count(hook) != 1:
    raise SystemExit("GNSS: unrecognized mi8_rproc.c")
if "mi8_gnss_probe" in source or "mi8_gnss_geni_spi.c" in files:
    raise SystemExit("GNSS: overlay already applied")
if "bsd/dev/mi8_rproc.c" not in files:
    raise SystemExit("GNSS: no mi8_rproc.c registration")
components = ("geni_spi", "bcm_ssi", "bcm_link")
for name in (f"mi8_gnss_{component}.{extension}" for component in components for extension in ("c", "h")):
    if (dev / name).exists():
        raise SystemExit(f"GNSS: refusing to overwrite {name}")
source = source.replace(anchor, (here / "xnu_probe.c.inc").read_text(encoding="utf-8") + "\n" +
                        (here / "xnu_board.c.inc").read_text(encoding="utf-8") + "\n" + anchor)
source = source.replace(hook, hook + "\n"
    "\tuint32_t gnss_stage = 0;\n"
    "\tif (PE_parse_boot_argn(\"mi8_gnss_stage\", &gnss_stage, sizeof(gnss_stage))) {\n"
    "\t    if (gnss_stage >= 1 && gnss_stage <= 2) mi8_gnss_probe(gnss_stage);\n"
    "\t    else if (gnss_stage == 3) mi8_gnss_register_live();\n\t}", 1)
for component in components:
    for extension in ("c", "h"):
        name = f"{component}.{extension}"
        text = (here / name).read_text(encoding="utf-8")
        for header in components:
            text = text.replace(f'"{header}.h"', f'"mi8_gnss_{header}.h"')
        (dev / f"mi8_gnss_{name}").write_text(text, encoding="utf-8")
entry.write_text(source, encoding="utf-8")
config.write_text(files + "\n" + "".join(f"bsd/dev/mi8_gnss_{component}.c\tstandard\n" for component in components), encoding="utf-8")
