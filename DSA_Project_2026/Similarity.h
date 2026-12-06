#pragma once

#include "BloomFilter.h"
#include "Document.h"
#include "Explorer.h"

namespace papertrail_similarity
{
    class Shingles
    {
    private:
        HashMap<std::string, bool> exact;
        DynArray<std::string> words;
        BloomFilter filter;

        DynArray<std::string> collect(const DocText& text)
        {
            DynArray<std::string> result;
            std::string first, second;
            for (AVLNode* line = text.getTree().first(); line != nullptr; line = AVLTree::next(line))
            {
                DynArray<std::string> tokens = tokenize(line->text);
                for (int i = 0; i < tokens.getSize(); ++i)
                {
                    const std::string& token = tokens.get(i);
                    if (!first.empty())
                    {
                        std::string shingle = first + " " + second + " " + token;
                        if (!exact.contains(shingle))
                        {
                            exact.insert(shingle, true);
                            result.push(shingle);
                        }
                    }
                    first = second;
                    second = token;
                }
            }
            return result;
        }

    public:
        explicit Shingles(const DocText& text)
            : exact(hashString), words(collect(text)),
              filter(words.getSize() == 0 ? 1 : 10 * words.getSize(), 7)
        {
            for (int i = 0; i < words.getSize(); ++i)
            {
                filter.add(words.get(i));
            }
        }

        int size() const
        {
            return words.getSize();
        }

        void countIn(const Shingles& other, int& estimated, int& actual) const
        {
            estimated = 0;
            actual = 0;
            for (int i = 0; i < words.getSize(); ++i)
            {
                const std::string& shingle = words.get(i);
                if (other.filter.mightContain(shingle))
                {
                    ++estimated;
                }
                if (other.exact.contains(shingle))
                {
                    ++actual;
                }
            }
        }
    };

    struct Fraction
    {
        int hits;
        int total;
    };

    inline bool less(const Fraction& a, const Fraction& b)
    {
        return static_cast<long long>(a.hits) * b.total <
               static_cast<long long>(b.hits) * a.total;
    }

    inline Fraction larger(const Fraction& a, const Fraction& b)
    {
        return less(a, b) ? b : a;
    }

    inline int percent(const Fraction& value)
    {
        return static_cast<int>((200LL * value.hits + value.total) / (2LL * value.total));
    }

    struct Pair
    {
        const Document* first;
        const Document* second;
        Fraction bloom;
        Fraction exact;
        int visit;
    };

    inline bool worse(const Pair& a, const Pair& b)
    {
        if (less(a.bloom, b.bloom))
        {
            return true;
        }
        if (less(b.bloom, a.bloom))
        {
            return false;
        }
        return a.visit > b.visit;
    }
}

inline void similarDocuments(const Explorer& explorer, CommitStore& history,
                             int k, int threshold = 80, std::ostream& out = std::cout)
{
    using namespace papertrail_similarity;
    if (k <= 0 || threshold < 0 || threshold > 100)
    {
        out << "error: usage: similar <k> [percent]\n";
        return;
    }

    DynArray<ExplorerNode*> live;
    explorer.getLiveFiles(live);
    Shingles* shingles[50] = {};
    int count = live.getSize();
    for (int i = 0; i < count; ++i)
    {
        shingles[i] = new Shingles(live.get(i)->document->getText());
    }

    MinHeap<Pair> best(k, worse);
    int visit = 0;
    for (int i = 0; i < count; ++i)
    {
        if (shingles[i]->size() == 0)
        {
            continue;
        }
        for (int j = i + 1; j < count; ++j)
        {
            if (shingles[j]->size() == 0)
            {
                continue;
            }

            int bloomAB, exactAB, bloomBA, exactBA;
            shingles[i]->countIn(*shingles[j], bloomAB, exactAB);
            shingles[j]->countIn(*shingles[i], bloomBA, exactBA);
            int sizeA = shingles[i]->size();
            int sizeB = shingles[j]->size();
            Pair pair{live.get(i)->document, live.get(j)->document,
                      larger({bloomAB, sizeA}, {bloomBA, sizeB}),
                      larger({exactAB, sizeA}, {exactBA, sizeB}), visit++};
            if (!less(pair.bloom, {threshold, 100}))
            {
                best.offer(pair);
            }
        }
    }

    for (int i = 0; i < count; ++i)
    {
        delete shingles[i];
    }

    if (best.empty())
    {
        out << "no pairs at or above " << threshold << "%\n";
        return;
    }

    Stack<Pair> descending;
    while (!best.empty())
    {
        descending.push(best.popMin());
    }
    out << "rank A B bloom exact note\n";
    int rank = 1;
    while (!descending.empty())
    {
        Pair pair = descending.pop();
        out << rank++ << ' ' << pair.first->getName() << ' ' << pair.second->getName()
            << ' ' << percent(pair.bloom) << "% " << percent(pair.exact) << '%';

        DynArray<Commit*> aheadFirst, aheadSecond;
        Commit* ancestor = history.findCommon(pair.first->getHead(), pair.second->getHead(),
                                             aheadFirst, aheadSecond);
        if (ancestor != nullptr)
        {
            out << " fork-related (LCA c" << ancestor->id << ')';
        }
        out << '\n';
    }
}
