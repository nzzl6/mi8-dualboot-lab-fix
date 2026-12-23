#include "hakios-metal/split-ib.hpp"
#include <cassert>
#include <iostream>

using namespace hakios::metal;

int main()
{
    pm4::Stream stream;
    for (unsigned i = 0; i < 140; ++i) {
        stream.nop(10000);
        stream.waitForIdle();
    }
    auto& words = stream.words();
    assert(words.size() > kDipperMaxIbWords);
    std::vector<DipperIbRange> ranges;
    assert(dipperSplitIb(words.data(), words.size(), ranges));
    assert(ranges.size() == 2);
    unsigned seen = 0;
    for (auto range : ranges) {
        assert(range.first == seen && range.words <= kDipperMaxIbWords);
        seen += range.words;
        assert(words[seen-1] == pm4::type7(pm4::kWaitForIdle, 0));
    }
    assert(seen == words.size());

    pm4::Stream unsafe;
    for (unsigned i = 0; i < 140; ++i) unsafe.nop(10000);
    assert(!dipperSplitIb(unsafe.words().data(), unsafe.words().size(), ranges));
    assert(dipperSplitIb(words.data(), kDipperMaxIbWords, ranges));
    assert(ranges.size() == 1 && ranges[0].words == kDipperMaxIbWords);
    assert(!dipperSplitIb(words.data(), 0, ranges));
    std::cout << "A630 20-bit IB limit and safe packet-boundary splitting passed\n";
}
