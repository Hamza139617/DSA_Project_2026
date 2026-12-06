#pragma once

#include <cmath>
#include <iomanip>
#include <sstream>
#include "Blocklist.h"

template <typename Filter>
int measureFalsePositives(Filter& filter, int words)
{
    for (int i = 0; i < words; ++i)
    {
        filter.add("w" + std::to_string(i));
    }

    int hits = 0;
    for (int i = 0; i < 10000; ++i)
    {
        if (filter.mightContain("x" + std::to_string(i)))
        {
            ++hits;
        }
    }
    return hits;
}

inline std::string falsePositiveTest(const std::string& mode, int slots, int hashes, int words)
{
    if ((mode != "bloom" && mode != "counting") || slots <= 0 || hashes <= 0 || words < 0)
    {
        return "error: usage: fptest <bloom|counting> <m> <k> <n>\n";
    }

    int hits;
    int saturated = 0;
    if (mode == "counting")
    {
        CountingBloomFilter filter(slots, hashes);
        hits = measureFalsePositives(filter, words);
        saturated = filter.saturatedCount();
    }
    else
    {
        BloomFilter filter(slots, hashes);
        hits = measureFalsePositives(filter, words);
    }

    double load = static_cast<double>(hashes) * words / slots;
    double formula = 100.0 * std::pow(1.0 - std::exp(-load), hashes);
    std::ostringstream output;
    output << "fptest " << mode << " m=" << slots << " k=" << hashes << " n=" << words << '\n'
           << std::fixed << std::setprecision(2)
           << "formula : " << formula << "% (1 - e^(-kn/m))^k\n"
           << "measured : " << hits / 100.0 << "% (" << hits
           << " of 10000 queries answered \"probably present\")\n";
    if (mode == "counting")
    {
        output << "saturated counters: " << saturated << '\n';
    }
    return output.str();
}
