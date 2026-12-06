#pragma once
#include <iostream>
#include "Document.h"
#include "Blocklist.h"
#include "SearchIndex.h"

template <int Order>
bool checkPaperTrailCore(const DynArray<Document*>& documents,
    const CommitStore& history, const BPlusSearchIndex<Order>& index,
    const Blocklist& blocklist, std::string& problem) {
    DynArray<Commit*> heads;
    HashMap<unsigned long long, int> slots(hashId);
    if (documents.getSize() > 50) {
        problem = "document-limit: more than 50 documents";
        return false;
    }
    DocText saved[50];
    for (int i = 0; i < documents.getSize(); ++i) {
        const Document* doc = documents.get(i);
        if (!doc || doc->getFileId() == 0 || slots.contains(doc->getFileId())) {
            problem = "file-id: null document or duplicate/invalid FileID";
            return false;
        }
        slots.insert(doc->getFileId(), i);
        heads.push(doc->getHead());
    }
    if (!history.checkInvariants(heads, problem) ||
        !index.checkInvariants(problem) || !blocklist.checkInvariants(problem)) return false;
    for (int i = 0; i < documents.getSize(); ++i) {
        const Document& doc = *documents.get(i);
        if (!doc.checkInvariants(problem)) return false;
        doc.savedText(saved[i]);
        if (doc.isBinned()) continue;
        for (AVLNode* line = saved[i].getTree().first(); line; line = AVLTree::next(line)) {
            DynArray<std::string> words = tokenize(line->text);
            for (int j = 0; j < words.getSize(); ++j) {
                const auto* postings = index.lookup(words.get(j));
                SearchPosting wanted{ doc.getFileId(), line->lineId };
                int low = 0, high = postings ? postings->getSize() : 0;
                while (low < high) {
                    int mid = low + (high - low) / 2;
                    if (postingBefore(postings->get(mid), wanted)) low = mid + 1;
                    else high = mid;
                }
                if (!postings || low == postings->getSize() ||
                    postingBefore(wanted, postings->get(low))) {
                    problem = "bplus-posting: missing " + words.get(j) + " in " + doc.getName();
                    return false;
                }
            }
        }
    }
    return index.visitPostings([&](const std::string& word, const SearchPosting& posting) {
        const int* slot = slots.find(posting.fileId);
        if (slot) {
            const Document& doc = *documents.get(*slot);
            const AVLNode* line = saved[*slot].findLine(posting.lineId);
            if (line && doc.getHead()->bloom.mightContain(word)) {
                DynArray<std::string> words = tokenize(line->text);
                for (int i = 0; i < words.getSize(); ++i)
                    if (words.get(i) == word) return true;
            }
        }
        problem = "bplus-posting: stale " + word + " in F" + std::to_string(posting.fileId);
        return false;
        });
}

class InvariantChecker {
    bool enabled = false;
    unsigned long long count = 0;
public:
    void start() { enabled = true; count = 0; }
    bool isEnabled() const { return enabled; }
    unsigned long long checkedCount() const { return count; }

    template <typename Check>
    bool afterCommand(Check check, std::ostream& out = std::cout) {
        if (!enabled) return true;
        ++count;
        std::string problem;
        if (check(problem)) return true;
        enabled = false;
        out << "INVARIANT FAILED: " << problem << '\n';
        return false;
    }

    void stop(std::ostream& out = std::cout) {
        if (!enabled) return;
        enabled = false;
        out << "invariants: all ok (checked after " << count << " commands)\n";
    }
};

template <int Order, typename ExplorerCheck, typename GraphCheck>
bool checkPaperTrail(const DynArray<Document*>& documents,
    const CommitStore& history, const BPlusSearchIndex<Order>& index,
    const Blocklist& blocklist, ExplorerCheck explorerCheck, GraphCheck graphCheck,
    std::string& problem) {
    return checkPaperTrailCore(documents, history, index, blocklist, problem) &&
        explorerCheck(problem) && graphCheck(problem);
}
