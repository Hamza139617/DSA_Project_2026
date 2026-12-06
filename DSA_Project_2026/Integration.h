#pragma once
#include "Document.h"
#include "Blocklist.h"
#include "SearchIndex.h"

class GraphIntegration {
public:
    virtual ~GraphIntegration() {}
    virtual bool validateSave(const Document&, const DocText&,
        const RingQueue<Operation>&, std::string&) = 0;
    virtual void saved(const Document&, const RingQueue<Operation>&) = 0;
    virtual int linksOut(const Document&) const = 0;
    virtual int backlinks(const Document&) const = 0;
    virtual void printLines(const Document&, const DocText&, std::ostream&) const = 0;
    virtual bool checkInvariants(std::string&) const = 0;
    virtual void created(const Document&) = 0;
    virtual void forked(const Document&) = 0;
    virtual void binned(const Document&) = 0;
    virtual void restored(const Document&) = 0;
};

class Integration : public DocumentHooks {
    Blocklist& blocklist;
    BPlusSearchIndex<3>& searchIndex;
    GraphIntegration* graphs;

    static SearchIndex& requireIndex(SearchIndex* index) {
        if (index == nullptr) throw "Search index cannot be null";
        return *index;
    }

public:
    Integration(Blocklist& list, BPlusSearchIndex<3>& index,
        GraphIntegration* graphLayer = nullptr)
        : blocklist(list), searchIndex(index), graphs(graphLayer) {
    }

    Integration(Blocklist& list, SearchIndex* index,
        GraphIntegration* graphLayer = nullptr)
        : Integration(list, requireIndex(index), graphLayer) {}

    void warnLine(const Document&, int number,
        const std::string& text, std::ostream& out) override {
        out << blocklist.warningsForLine(number, text);
    }
    int blockedLines(const Document& doc) const override {
        return blocklist.countBlockedLines(doc.getText());
    }
    bool validateSave(const Document& doc, const DocText& candidate,
        const RingQueue<Operation>& ops, std::string& cycle) override {
        return !graphs || graphs->validateSave(doc, candidate, ops, cycle);
    }
    void saved(const Document& doc, const RingQueue<Operation>& ops) override {
        for (int i = 0; i < ops.getSize(); ++i)
            searchIndex.applySavedOp(doc.getFileId(), ops.get(i));
        if (graphs) graphs->saved(doc, ops);
    }
    int linksOut(const Document& doc) const override {
        return graphs ? graphs->linksOut(doc) : 0;
    }
    int backlinks(const Document& doc) const override {
        return graphs ? graphs->backlinks(doc) : 0;
    }
    void printLines(const Document& doc, const DocText& text, std::ostream& out) const override {
        if (graphs) graphs->printLines(doc, text, out);
        else out << text.linesText();
    }
    void indexFork(const Document& doc) {
        DocText savedText;
        doc.savedText(savedText);
        searchIndex.addSavedDocument(doc.getFileId(), savedText);
        if (graphs) graphs->forked(doc);
    }
    void documentCreated(const Document& doc) { if (graphs) graphs->created(doc); }
    void documentBinned(const Document& doc) { if (graphs) graphs->binned(doc); }
    void documentRestored(const Document& doc) { if (graphs) graphs->restored(doc); }
    void purgeFile(unsigned long long fileId) { searchIndex.purgeFile(fileId); }
    bool checkGraphs(std::string& problem) const {
        if (!graphs) { problem = "graph-integration: not connected"; return false; }
        return graphs->checkInvariants(problem);
    }
};
