#pragma once
#include "hakios-metal/pm4.hpp"
#include <cstdint>
#include <vector>

namespace hakios::metal {
constexpr uint32_t kDipperMaxIbWords = 0x000fffff;

struct DipperIbRange {
    uint32_t first, words;
};

/* A6xx CP_INDIRECT_BUFFER.IB_SIZE has 20 bits. Only split between
 * complete PM4 packets after an explicit idle barrier. The kernel
 * queues every range together and signals one fence after all of them. */
inline bool dipperSplitIb(const uint32_t* stream, uint32_t count,
                          std::vector<DipperIbRange>& ranges)
{
    ranges.clear();
    if (!stream || !count) return false;
    if (count <= kDipperMaxIbWords) {
        ranges.push_back({0, count});
        return true;
    }
    uint32_t first = 0, safe = 0, pos = 0;
    while (pos < count) {
        const auto packet = pm4::decode(stream[pos]);
        if (packet.kind == pm4::Header::kBad || packet.count > count - pos - 1)
            return false;
        // A conditional packet can skip a span of later words; its span
        // must not be interrupted by a different indirect buffer.
        if (packet.kind == pm4::Header::kCommand &&
            (packet.opcode == 0x44 || packet.opcode == 0x47))
            return false;
        const uint32_t next = pos + packet.count + 1;
        if (next - first > kDipperMaxIbWords) {
            if (safe == first || next - safe > kDipperMaxIbWords) return false;
            ranges.push_back({first, safe - first});
            first = safe;
        }
        if (packet.kind == pm4::Header::kCommand &&
            packet.opcode == pm4::kWaitForIdle && packet.count == 0)
            safe = next;
        pos = next;
    }
    if (pos > first) ranges.push_back({first, pos - first});
    return true;
}
} // namespace hakios::metal
