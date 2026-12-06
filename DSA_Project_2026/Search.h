#pragma once

#include "Document.h"
#include "Explorer.h"
#include "SearchIndex.h"

template <int Order>
void searchDocuments(const BPlusSearchIndex<Order>& index, const Explorer& explorer,
                     const std::string& query, std::ostream& out = std::cout)
{
    bool isPrefix = !query.empty() && query.back() == '*';
    std::string token;
    if (!normalizeWord(isPrefix ? query.substr(0, query.size() - 1) : query, token))
    {
        out << "error: search takes one word or a prefix ending in *\n";
        return;
    }

    HashMap<unsigned long long, bool> passed(hashId);
    int liveCount = 0;
    int passCount = 0;
    if (!isPrefix)
    {
        DynArray<ExplorerNode*> live;
        explorer.getLiveFiles(live);
        liveCount = live.getSize();
        for (int i = 0; i < liveCount; ++i)
        {
            const Document& doc = *live.get(i)->document;
            if (doc.getHead()->bloom.mightContain(token))
            {
                passed.insert(doc.getFileId(), true);
                ++passCount;
            }
        }
        if (passCount == 0)
        {
            out << "no matches\n";
            return;
        }
    }

    DynArray<SearchPosting> prefixMatches;
    const DynArray<SearchPosting>* matches;
    if (isPrefix)
    {
        prefixMatches = index.prefix(token);
        matches = &prefixMatches;
    }
    else
    {
        matches = index.lookup(token);
    }

    int hits = 0;
    int documents = 0;
    unsigned long long lastFile = 0;
    if (matches != nullptr)
    {
        for (int i = 0; i < matches->getSize(); ++i)
        {
            const SearchPosting& posting = matches->get(i);
            ExplorerNode* file = explorer.findLiveFile(posting.fileId);
            if (file == nullptr || (!isPrefix && !passed.contains(posting.fileId)))
            {
                continue;
            }

            const DocText& working = file->document->getText();
            const AVLNode* line = working.findLine(posting.lineId);
            if (line == nullptr)
            {
                continue;
            }

            out << file->name << ':' << working.getTree().rank(line) << " ["
                << line->author << "] " << line->text << '\n';
            if (hits == 0 || lastFile != posting.fileId)
            {
                ++documents;
                lastFile = posting.fileId;
            }
            ++hits;
        }
    }

    if (hits == 0)
    {
        out << "no matches\n";
        return;
    }

    out << hits << (hits == 1 ? " match in " : " matches in ")
        << documents << (documents == 1 ? " document" : " documents");
    if (isPrefix)
    {
        out << " (bloom: skipped for prefix queries)\n";
    }
    else
    {
        out << " (bloom: " << passCount << " of " << liveCount << " documents passed)\n";
    }
}

template <int Order>
bool checkSearchIndex(const BPlusSearchIndex<Order>& index, const Explorer& explorer,
                      std::string& problem)
{
    if (!index.checkInvariants(problem))
    {
        return false;
    }

    DynArray<ExplorerNode*> live;
    explorer.getLiveFiles(live);
    DocText saved[50];
    HashMap<unsigned long long, int> documentSlots(hashId);
    for (int i = 0; i < live.getSize(); ++i)
    {
        const Document& doc = *live.get(i)->document;
        doc.savedText(saved[i]);
        documentSlots.insert(doc.getFileId(), i);
        for (AVLNode* line = saved[i].getTree().first(); line != nullptr; line = AVLTree::next(line))
        {
            DynArray<std::string> tokens = tokenize(line->text);
            for (int j = 0; j < tokens.getSize(); ++j)
            {
                const DynArray<SearchPosting>* list = index.lookup(tokens.get(j));
                SearchPosting wanted{doc.getFileId(), line->lineId};
                int low = 0;
                int high = list == nullptr ? 0 : list->getSize();
                while (low < high)
                {
                    int mid = low + (high - low) / 2;
                    if (postingBefore(list->get(mid), wanted))
                    {
                        low = mid + 1;
                    }
                    else
                    {
                        high = mid;
                    }
                }
                if (list == nullptr || low == list->getSize() || postingBefore(wanted, list->get(low)))
                {
                    problem = "bplus-posting: missing " + tokens.get(j) + " in " + doc.getName();
                    return false;
                }
            }
        }
    }

    return index.visitPostings([&](const std::string& token, const SearchPosting& posting)
    {
        const int* slot = documentSlots.find(posting.fileId);
        if (slot == nullptr)
        {
            // Binned files may retain postings until emptybin.
            return true;
        }

        const AVLNode* line = saved[*slot].findLine(posting.lineId);
        if (line != nullptr)
        {
            DynArray<std::string> tokens = tokenize(line->text);
            for (int i = 0; i < tokens.getSize(); ++i)
            {
                if (tokens.get(i) == token)
                {
                    return true;
                }
            }
        }

        problem = "bplus-posting: stale " + token + " in F" + std::to_string(posting.fileId);
        return false;
    });
}
