#pragma once

#include <iostream>
#include <string>
#include "Integration.h"
#include "LinkGraph.h"
#include "EmbedGraph.h"

class CombinedGraph : public GraphIntegration {
private:
    Explorer& explorer;
    LinkGraph links;
    EmbedGraph embeds;

public:
    CombinedGraph(Explorer& exp) : explorer(exp), links(exp), embeds(exp) {}

    LinkGraph& getLinkGraph() { return links; }
    const LinkGraph& getLinkGraph() const { return links; }
    EmbedGraph& getEmbedGraph() { return embeds; }
    const EmbedGraph& getEmbedGraph() const { return embeds; }

    bool canEmbed(const Document& doc, const std::string& target,
                  std::string& cycle) const override {
        return embeds.canEmbed(doc, target, cycle);
    }

    bool validateSave(const Document& doc, const DocText& candidate,
                      const RingQueue<Operation>& ops, std::string& cycle) override {
        return embeds.validateSave(doc, candidate, ops, cycle);
    }

    bool validateFork(const ProjectedDocument& file, std::string& cycle) override {
        return embeds.validateFork(file, cycle);
    }

    bool validateRestore(const DynArray<ProjectedDocument>& files, std::string& cycle) override {
        return embeds.validateRestore(files, cycle);
    }

    void saved(const Document& doc, const RingQueue<Operation>& ops) override {
        links.saved(doc, ops);
        embeds.saved(doc, ops);
    }

    void created(const Document& doc) override {
        links.created(doc);
        embeds.created(doc);
    }

    void forked(const Document& doc) override {
        links.forked(doc);
        embeds.forked(doc);
    }

    void binned(const Document& doc) override {
        links.binned(doc);
        embeds.binned(doc);
    }

    void restored(const Document& doc) override {
        links.restored(doc);
        embeds.restored(doc);
    }

    int linksOut(const Document& doc) const override { return links.linksOut(doc); }
    int backlinks(const Document& doc) const override { return links.backlinks(doc); }

    void printLines(const Document& doc, const DocText& text, std::ostream& out) const override {
        embeds.printLines(doc, text, out);
    }

    bool checkInvariants(std::string& problem) const override {
        if (!links.checkInvariants(problem)) return false;
        return embeds.checkInvariants(problem);
    }

    void printBacklinks(const Document& doc, std::ostream& out = std::cout) const {
        links.printBacklinks(doc, out);
    }

    void related(const Document& doc, int h, std::ostream& out = std::cout) const {
        links.related(doc, h, out);
    }

    void orphans(std::ostream& out = std::cout) const {
        links.orphans(out);
    }

    void broken(std::ostream& out = std::cout) const {
        DynArray<LinkGraph::BrokenLink> brokenLinks;
        DynArray<EmbedGraph::BrokenEmbed> brokenEmbeds;
        links.collectBroken(brokenLinks);
        embeds.collectBroken(brokenEmbeds);
        if (brokenLinks.getSize() == 0 && brokenEmbeds.getSize() == 0) return;

        DynArray<ExplorerNode*> files;
        explorer.getLiveFiles(files);
        ExplorerNode* openFile = explorer.getCurrentFile();
        ExplorerNode* folder = explorer.getCurrentDir();
        if (openFile != nullptr) folder = openFile->parent;

        // All three lists are in FileID order. Keep each source's records together.
        int linkIndex = 0;
        int embedIndex = 0;
        for (int i = 0; i < files.getSize(); i++) {
            ExplorerNode* file = files.get(i);
            bool hasLinks = linkIndex < brokenLinks.getSize() &&
                brokenLinks.get(linkIndex).sourceId == file->fileId;
            bool hasEmbeds = embedIndex < brokenEmbeds.getSize() &&
                brokenEmbeds.get(embedIndex).sourceId == file->fileId;
            if (!hasLinks && !hasEmbeds) continue;

            std::string name = file->name;
            if (file->parent != folder) name = explorer.getAbsolutePath(file);
            while (linkIndex < brokenLinks.getSize() &&
                   brokenLinks.get(linkIndex).sourceId == file->fileId) {
                out << name << " -> " << brokenLinks.get(linkIndex).target << " (link)\n";
                linkIndex++;
            }
            while (embedIndex < brokenEmbeds.getSize() &&
                   brokenEmbeds.get(embedIndex).sourceId == file->fileId) {
                out << name << " -> " << brokenEmbeds.get(embedIndex).target << " (embed)\n";
                embedIndex++;
            }
        }
    }
};
