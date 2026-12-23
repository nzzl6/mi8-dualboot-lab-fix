"""Apply ShengUfs's completion invariant to dipper's native UFS path."""
from pathlib import Path
import sys


def stage(source):
    anchor = "\tocs = s->utrd[2] & 0xff;\n\tif (ocs != OCS_SUCCESS || (r[0]"
    if source.count(anchor) != 1:
        raise ValueError("expected one unmodified dipper hc_complete OCS check")
    guard = """\t/* A cleared doorbell alone does not establish completion. */
\tif (ocs == OCS_INVALID) {
\t\thc_say("dipper-sheng-ufs: slot %u (%s) cleared without completion\\n", s->number, what);
\t\thc_off();
\t\treturn EIO;
\t}
"""
    read, check = anchor.split("\n", 1)
    return source.replace(anchor, read + "\n" + guard + check)


if __name__ == "__main__":
    path = Path(sys.argv[1])
    path.write_text(stage(path.read_text()))
