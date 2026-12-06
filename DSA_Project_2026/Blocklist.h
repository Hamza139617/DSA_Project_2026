#pragma once

#include "BloomFilter.h"
#include "DocText.h"
#include "Tokenizer.h"

class CountingBloomFilter
{
    int slotCount;
    int hashCount;
    unsigned char* counters;

    CountingBloomFilter(const CountingBloomFilter&) = delete;
    CountingBloomFilter& operator=(const CountingBloomFilter&) = delete;

    static unsigned char* makeCounters(int slots, int hashes)
    {
        if (slots <= 0 || hashes <= 0)
        {
            throw "Counting Bloom filter sizes must be positive";
        }
        return new unsigned char[slots]();
    }

public:
    explicit CountingBloomFilter(int slots = 1024, int hashes = 3)
        : slotCount(slots), hashCount(hashes), counters(makeCounters(slots, hashes))
    {
    }

    ~CountingBloomFilter()
    {
        delete[] counters;
    }

    void add(const std::string& token)
    {
        BloomHashes hashes(token);
        for (int i = 0; i < hashCount; ++i)
        {
            unsigned char& counter = counters[hashes.position(i, slotCount)];
            if (counter < 15)
            {
                ++counter;
            }
        }
    }

    // The caller must verify exact membership before removing a token.
    void remove(const std::string& token)
    {
        BloomHashes hashes(token);
        for (int i = 0; i < hashCount; ++i)
        {
            unsigned char& counter = counters[hashes.position(i, slotCount)];
            if (counter > 0 && counter < 15)
            {
                --counter;
            }
        }
    }

    bool mightContain(const std::string& token) const
    {
        BloomHashes hashes(token);
        for (int i = 0; i < hashCount; ++i)
        {
            if (counters[hashes.position(i, slotCount)] == 0)
            {
                return false;
            }
        }
        return true;
    }

    int saturatedCount() const
    {
        int count = 0;
        for (int i = 0; i < slotCount; ++i)
        {
            if (counters[i] == 15)
            {
                ++count;
            }
        }
        return count;
    }

    bool checkInvariants() const
    {
        for (int i = 0; i < slotCount; ++i)
        {
            if (counters[i] > 15)
            {
                return false;
            }
        }
        return true;
    }
};

class Blocklist
{
private:
    CountingBloomFilter filter;
    HashMap<std::string, bool> exact;
    unsigned long long avoidedLookups;

    static bool alphabetical(const std::string& left, const std::string& right)
    {
        return left < right;
    }

public:
    explicit Blocklist(int slots = 1024, int hashes = 3)
        : filter(slots, hashes), exact(hashString), avoidedLookups(0)
    {
    }

    std::string block(const std::string& word)
    {
        std::string token;
        if (!normalizeWord(word, token))
        {
            return "error: a blocked word may contain only letters and digits";
        }
        if (exact.contains(token))
        {
            return "error: " + token + " is already blocked";
        }

        exact.insert(token, true);
        filter.add(token);
        return "blocked " + token;
    }

    std::string unblock(const std::string& word)
    {
        std::string token;
        if (!normalizeWord(word, token))
        {
            return "error: a blocked word may contain only letters and digits";
        }
        if (!exact.remove(token))
        {
            return "error: " + token + " is not blocked";
        }

        filter.remove(token);
        return "unblocked " + token;
    }

    // The token is already lowercase.
    bool isBlocked(const std::string& token)
    {
        if (!filter.mightContain(token))
        {
            ++avoidedLookups;
            return false;
        }
        return exact.contains(token);
    }

    std::string warningsForLine(int lineNumber, const std::string& text)
    {
        DynArray<std::string> tokens = tokenize(text);
        std::string output;
        for (int i = 0; i < tokens.getSize(); ++i)
        {
            const std::string& token = tokens.get(i);
            if (isBlocked(token))
            {
                output += "warning: line " + std::to_string(lineNumber) +
                          " contains blocked word \"" + token + "\"\n";
            }
        }
        return output;
    }

    int countBlockedLines(const DocText& document) const
    {
        int count = 0;
        for (AVLNode* line = document.getTree().first(); line != nullptr; line = AVLTree::next(line))
        {
            DynArray<std::string> tokens = tokenize(line->text);
            for (int i = 0; i < tokens.getSize(); ++i)
            {
                if (filter.mightContain(tokens.get(i)) && exact.contains(tokens.get(i)))
                {
                    ++count;
                    break;
                }
            }
        }
        return count;
    }

    std::string blockedText() const
    {
        DynArray<std::string> words;
        exact.collectKeys(words);
        stableSort(words, alphabetical);

        std::string output;
        for (int i = 0; i < words.getSize(); ++i)
        {
            output += words.get(i) + "\n";
        }
        return output + "exact lookups avoided so far: " + std::to_string(avoidedLookups) + "\n";
    }

    bool checkInvariants(std::string& problem) const
    {
        if (!filter.checkInvariants())
        {
            problem = "blocklist: counter exceeds 15";
            return false;
        }

        DynArray<std::string> words;
        exact.collectKeys(words);
        for (int i = 0; i < words.getSize(); ++i)
        {
            if (!filter.mightContain(words.get(i)))
            {
                problem = "blocklist: false negative for " + words.get(i);
                return false;
            }
        }
        return true;
    }
};
