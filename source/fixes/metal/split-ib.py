"""Keep the A630 native submit stream inside the 20-bit PM4 IB size field."""
from pathlib import Path
import sys

project = Path(__file__).resolve().parent
target = Path('src/gpu.cpp')
source = target.read_text()
anchors = {
    '#include "hakios-metal/gpu.hpp"':
        '#include "hakios-metal/gpu.hpp"\n#include "hakios-metal/split-ib.hpp"',
    '''    MsmSubmitCmd cmd{};
    cmd.type = kSubmitCmdBuf;
    cmd.submit_idx = 0;
    cmd.submit_offset = offsetBytes;
    cmd.size = words * 4;''':
        '''    std::vector<DipperIbRange> ranges;
    if (words <= kDipperMaxIbWords) {
        ranges.push_back({0, words});
    } else {
        if (commands.cpu() == nullptr) return EINVAL;
        const auto* data = reinterpret_cast<const uint32_t*>(
            static_cast<const uint8_t*>(commands.cpu()) + offsetBytes);
        if (!dipperSplitIb(data, words, ranges) || ranges.size() > 64) return E2BIG;
    }
    std::vector<MsmSubmitCmd> cmds;
    for (const auto& range : ranges) {
        MsmSubmitCmd cmd{};
        cmd.type = kSubmitCmdBuf;
        cmd.submit_idx = 0;
        cmd.submit_offset = offsetBytes + range.first * 4;
        cmd.size = range.words * 4;
        cmds.push_back(cmd);
    }''',
    '    s.nr_cmds = 1;': '    s.nr_cmds = uint32_t(cmds.size());',
    '    s.cmds = uint64_t(uintptr_t(&cmd));':
        '    s.cmds = uint64_t(uintptr_t(cmds.data()));',
}
for old, new in anchors.items():
    if source.count(old) != 1:
        raise ValueError(f'Unexpected native GPU source layout: {old}')
    source = source.replace(old, new)
Path('include/hakios-metal/split-ib.hpp').write_bytes(
    (project / 'split-ib.hpp').read_bytes())
target.write_text(source)
