#pragma once
#include "Document.h"
#include "Blocklist.h"
#include "SearchIndex.h"

// the main pur psoe of this file is to integrate the coding of the team members 
// it also helps in saving time and avoiding conflicts

class GraphIntegration {
public:
    virtual ~GraphIntegration() {}
    virtual bool canEmbed(const Document&, const std::string&,
        std::string& cycle) const {
        cycle.clear();
        return false;
    }
    virtual bool validateSave(const Document&, const DocText&,
        const RingQueue<Operation>&, std::string&) = 0;
    virtual bool validateFork(const ProjectedDocument&, std::string& cycle) {
        cycle.clear();
        return true;
    }
    virtual bool validateRestore(const DynArray<ProjectedDocument>&, std::string& cycle) {
        cycle.clear();
        return true;
    }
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

    static SearchIndex& requireIndex(SearchIndex* index) {// checks if the search index is valid or not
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
        : Integration(list, requireIndex(index), graphLayer) {
    }

    bool canEmbed(const Document& doc, const std::string& target,
        std::string& cycle) const override {// checks wether embedding is possible or not
        cycle.clear();
        return graphs != nullptr && graphs->canEmbed(doc, target, cycle);
    }

    void warnLine(const Document&, int number,
        const std::string& text, std::ostream& out) override {// gives warning if a blocked word is found
        out << blocklist.warningsForLine(number, text);
    }
    int blockedLines(const Document& doc) const override { // counts the lines containing blocked words
        return blocklist.countBlockedLines(doc.getText());
    }
    bool validateSave(const Document& doc, const DocText& candidate,
        const RingQueue<Operation>& ops, std::string& cycle) override {
        return !graphs || graphs->validateSave(doc, candidate, ops, cycle);
    }
    bool validateFork(const ProjectedDocument& file, std::string& cycle) override {
        cycle.clear();
        return !graphs || graphs->validateFork(file, cycle);
    }
    bool validateRestore(const DynArray<ProjectedDocument>& files, std::string& cycle) override {
        cycle.clear();
        return !graphs || graphs->validateRestore(files, cycle);
    }
    void saved(const Document& doc, const RingQueue<Operation>& ops) override {
        for (int i = 0; i < ops.getSize(); ++i)
            searchIndex.applySavedOp(doc.getFileId(), ops.get(i));
        if (graphs) graphs->saved(doc, ops);
    }
    int linksOut(const Document& doc) const override {	// gets the number of outgoing links
        return graphs ? graphs->linksOut(doc) : 0;
    }
    int backlinks(const Document& doc) const override {
        return graphs ? graphs->backlinks(doc) : 0;
    }
    void printLines(const Document& doc, const DocText& text, std::ostream& out) const override {
        if (graphs) graphs->printLines(doc, text, out);
        else out << text.linesText();
    }
    void indexFork(const Document& doc) override {
        // A newly accepted fork is clean, so working text equals saved text.
        searchIndex.addSavedDocument(doc.getFileId(), doc.getText());
        if (graphs) graphs->forked(doc);
    }
    void documentCreated(const Document& doc) override {
        if (graphs) graphs->created(doc);
    }
    void documentBinned(const Document& doc) override {
        if (graphs) graphs->binned(doc);
    }
    void documentRestored(const Document& doc) override {
        if (graphs) graphs->restored(doc);
    }
    void purgeFile(unsigned long long fileId) override {
        searchIndex.purgeFile(fileId);
    }
    bool checkGraphs(std::string& problem) const {
        if (!graphs) { problem = "graph-integration: not connected"; return false; }
        return graphs->checkInvariants(problem);
    }
};
