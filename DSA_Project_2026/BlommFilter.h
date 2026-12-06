#pragma once

#include <cstdint>
#include <string>
#include "Foundations.h"

class BloomHashes
{
private:
    std::uint32_t first;
    std::uint32_t second;

public:
    explicit BloomHashes(const std::string& token)
        : first(hashString(token)), second(5381)
    {
        for (unsigned char byte : token)
        {
            second = second * 33u + byte;
        }
        second |= 1u;
    }

    int position(int index, int slots) const
    {
        std::uint64_t value = first + static_cast<std::uint64_t>(index) * second;
        return static_cast<int>(value % slots);
    }
};

class BloomFilter
{
private:
    int bitCount;
    int hashCount;
    int byteCount;
    unsigned char* bytes;

    static int bytesNeeded(int bits, int hashes)
    {
        if (bits <= 0 || hashes <= 0)
        {
            throw "Bloom filter sizes must be positive";
        }
        return (bits - 1) / 8 + 1;
    }

    static unsigned char maskFor(int bit)
    {
        return static_cast<unsigned char>(1u << (bit % 8));
    }

public:
    explicit BloomFilter(int bits = 32768, int hashes = 3)
        : bitCount(bits), hashCount(hashes), byteCount(bytesNeeded(bits, hashes)),
          bytes(new unsigned char[byteCount]())
    {
    }

    BloomFilter(const BloomFilter& other)
        : BloomFilter(other.bitCount, other.hashCount)
    {
        for (int i = 0; i < byteCount; ++i)
        {
            bytes[i] = other.bytes[i];
        }
    }

    BloomFilter& operator=(const BloomFilter& other)
    {
        if (this != &other)
        {
            BloomFilter copy(other);
            swapValues(bitCount, copy.bitCount);
            swapValues(hashCount, copy.hashCount);
            swapValues(byteCount, copy.byteCount);
            swapValues(bytes, copy.bytes);
        }
        return *this;
    }

    ~BloomFilter()
    {
        delete[] bytes;
    }

    void add(const std::string& token)
    {
        BloomHashes hashes(token);
        for (int i = 0; i < hashCount; ++i)
        {
            int bit = hashes.position(i, bitCount);
            bytes[bit / 8] |= maskFor(bit);
        }
    }

    bool mightContain(const std::string& token) const
    {
        BloomHashes hashes(token);
        for (int i = 0; i < hashCount; ++i)
        {
            int bit = hashes.position(i, bitCount);
            if ((bytes[bit / 8] & maskFor(bit)) == 0)
            {
                return false;
            }
        }
        return true;
    }

    bool unionWith(const BloomFilter& other)
    {
        if (bitCount != other.bitCount || hashCount != other.hashCount)
        {
            return false;
        }

        for (int i = 0; i < byteCount; ++i)
        {
            bytes[i] |= other.bytes[i];
        }
        return true;
    }
};
