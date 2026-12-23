"""Bound the Mi8 GPU timeout dump to the active IB1 command window."""
from pathlib import Path
import sys

target = Path(sys.argv[1])
source = target.read_text()
start = source.index("\n\t\t\t\t(void)from;", source.index("\nmi8_gpu_report("))
end = source.index("\n\t\t\t\tbreak;", start)
old = source[start:end]
if "w < keep_history[at].words" not in old or "IB2 words follow" not in old:
    raise ValueError("Unexpected Mi8 GPU timeout dump")

source = source[:start] + """
\t\t\t\t/* Keep the fault path bounded and never read past IB1's declared length. */
\t\t\t\tuint32_t end = pos + (rem1 < 24 ? rem1 : 24);

\t\t\t\tfor (uint32_t w = from; w < end; w++) {
\t\t\t\t\tprintf("mi8gpu: gpu:  [%u] %08x\\n", w, keep_peek(ib1 + 4ull * w));
\t\t\t\t}""" + source[end:]
target.write_text(source)
