#pragma once
#include "Document.h"
#include "Blocklist.h"
#include "SearchIndex.h"

class Integration : public DocumentHooks {
private:
    Blocklist& blocklist;
    BPlusSearchIndex<3>& searchIndex;

public:
    Integration(Blocklist& list, BPlusSearchIndex<3>& index)
        : blocklist(list), searchIndex(index) {
    }

    void warnLine(const Document&, int number,
        const std::string& text, std::ostream& out) override {
        out << blocklist.warningsForLine(number, text);
    }

    int blockedLines(const Document& doc) const override {
        return blocklist.countBlockedLines(doc.getText());
    }

    void saved(const Document& doc,
        const RingQueue<Operation>& ops) override {
        for (int i = 0; i < ops.getSize(); i++) {
            searchIndex.applySavedOp(doc.getFileId(), ops.get(i));
        }
    }

    void indexFork(const Document& doc) {
        DocText savedText;
        doc.savedText(savedText);
        searchIndex.addSavedDocument(doc.getFileId(), savedText);
    }

    void purgeFile(unsigned long long fileId) {
        searchIndex.purgeFile(fileId);
    }
};
