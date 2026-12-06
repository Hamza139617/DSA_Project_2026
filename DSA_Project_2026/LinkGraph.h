#pragma once

#include <iostream>
#include <string>
#include "Foundations.h"
#include "Explorer.h"
#include "Integration.h"

struct LinkEdge {
    unsigned long long fileId;
    int count;
};

struct UnresolvedLink {
    std::string target;
    int count;
};

struct LinkVertex {
    unsigned long long fileId;
    DynArray<LinkEdge> outgoing;
    DynArray<LinkEdge> incoming;
    DynArray<UnresolvedLink> unresolved;
};

class LinkGraph : public GraphIntegration {
private:
    Explorer& explorer;
    HashMap<unsigned long long, LinkVertex*> vertices;

    int findEdgeIndex(const DynArray<LinkEdge>& edges, unsigned long long fileId) const {
        for (int i = 0; i < edges.getSize(); i++) {
            if (edges.get(i).fileId == fileId) {
                return i;
            }
        }
        return -1;
    }

    int findUnresolvedIndex(const DynArray<UnresolvedLink>& links, const std::string& target) const {
        for (int i = 0; i < links.getSize(); i++) {
            if (links.get(i).target == target) {
                return i;
            }
        }
        return -1;
    }

    bool validTarget(const std::string& target) const {
        if (target.empty()) return false;
        std::string::size_type start = target[0] == '/' ? 1 : 0;
        for (std::string::size_type i = start; i <= target.size(); i++) {
            if (i == target.size() || target[i] == '/') {
                if (i == start || (target[0] != '/' && i != target.size())) return false;
                std::string part = target.substr(start, i - start);
                if (part == "." || part == "..") return false;
                start = i + 1;
            } else {
                char c = target[i];
                bool letter = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
                bool digit = c >= '0' && c <= '9';
                if (!letter && !digit && c != '.' && c != '_' && c != '-') return false;
            }
        }
        return true;
    }

    void extractLinks(const std::string& text, DynArray<std::string>& links) const {
        links = DynArray<std::string>();

        std::string::size_type targetStart = std::string::npos;
        for (std::string::size_type i = 0; i + 1 < text.size(); i++) {
            if (text.compare(i, 8, "{{embed:") == 0) {
                std::string::size_type end = text.find("}}", i + 8);
                if (end == std::string::npos) break;
                targetStart = std::string::npos;
                i = end + 1;
            } else if (text[i] == '[' && text[i + 1] == '[') {
                targetStart = i + 2;
                if (i > 0 && text[i - 1] == '[') targetStart = std::string::npos;
                i++;
            } else if (targetStart != std::string::npos &&
                       text[i] == ']' && text[i + 1] == ']') {
                std::string target = text.substr(targetStart, i - targetStart);
                if ((i + 2 == text.size() || text[i + 2] != ']') && validTarget(target))
                    links.push(target);
                targetStart = std::string::npos;
                i++;
            }
        }
    }

    unsigned long long resolveTarget(ExplorerNode* source, const std::string& target) const {
        std::string path = target;
        if (target[0] != '/') {
            path = explorer.getAbsolutePath(source->parent);
            if (path != "/") path += '/';
            path += target;
        }
        ExplorerNode* node = explorer.findByPath(path);
        if (node == nullptr || node->isFolder || node->document == nullptr ||
            node->document->isBinned()) return 0;
        return node->fileId;
    }

    void countLine(ExplorerNode* source, const std::string& text, LinkVertex& counts) const {
        DynArray<std::string> links;
        extractLinks(text, links);
        for (int i = 0; i < links.getSize(); i++) {
            const std::string& target = links.get(i);
            unsigned long long id = resolveTarget(source, target);
            if (id != 0) {
                int index = findEdgeIndex(counts.outgoing, id);
                if (index == -1) counts.outgoing.push(LinkEdge{id, 1});
                else counts.outgoing.get(index).count++;
            } else {
                int index = findUnresolvedIndex(counts.unresolved, target);
                if (index == -1) counts.unresolved.push(UnresolvedLink{target, 1});
                else counts.unresolved.get(index).count++;
            }
        }
    }

    void countSaved(ExplorerNode* source, LinkVertex& counts) const {
        DocText text;
        source->document->savedText(text);
        for (AVLNode* line = text.getTree().first(); line != nullptr; line = AVLTree::next(line))
            countLine(source, line->text, counts);
    }

    void updateCounts(unsigned long long sourceId, const LinkVertex& current,
                      const LinkVertex& other, bool adding) {
        for (int i = 0; i < current.outgoing.getSize(); i++) {
            const LinkEdge& edge = current.outgoing.get(i);
            int index = findEdgeIndex(other.outgoing, edge.fileId);
            int common = index == -1 ? 0 : other.outgoing.get(index).count;
            for (int n = common; n < edge.count; n++) {
                if (adding) addEdge(sourceId, edge.fileId);
                else removeEdge(sourceId, edge.fileId);
            }
        }
        for (int i = 0; i < current.unresolved.getSize(); i++) {
            const UnresolvedLink& link = current.unresolved.get(i);
            int index = findUnresolvedIndex(other.unresolved, link.target);
            int common = index == -1 ? 0 : other.unresolved.get(index).count;
            for (int n = common; n < link.count; n++) {
                if (adding) addUnresolved(sourceId, link.target);
                else removeUnresolved(sourceId, link.target);
            }
        }
    }

    void resolveUnresolved(const DynArray<ExplorerNode*>& files) {
        for (int i = 0; i < files.getSize(); i++) {
            ExplorerNode* source = files.get(i);
            LinkVertex* vertex = getVertex(source->fileId);
            int index = 0;
            while (index < vertex->unresolved.getSize()) {
                const UnresolvedLink& link = vertex->unresolved.get(index);
                unsigned long long targetId = resolveTarget(source, link.target);
                if (targetId == 0) {
                    index++;
                    continue;
                }
                for (int n = 0; n < link.count; n++) addEdge(source->fileId, targetId);
                vertex->unresolved.removeAt(index);
            }
        }
    }

    void registerLiveFiles() {
        DynArray<ExplorerNode*> files;
        DynArray<ExplorerNode*> added;
        explorer.getLiveFiles(files);
        // Register the whole restored subtree before resolving its internal links.
        for (int i = 0; i < files.getSize(); i++) {
            ExplorerNode* file = files.get(i);
            if (getVertex(file->fileId) == nullptr) {
                addVertex(file->fileId);
                added.push(file);
            }
        }
        if (added.getSize() == 0) return;
        resolveUnresolved(files);
        LinkVertex empty;
        for (int i = 0; i < added.getSize(); i++) {
            ExplorerNode* file = added.get(i);
            LinkVertex counts;
            countSaved(file, counts);
            updateCounts(file->fileId, counts, empty, true);
        }
    }

    std::string displayName(ExplorerNode* file) const {
        ExplorerNode* openFile = explorer.getCurrentFile();
        ExplorerNode* folder = explorer.getCurrentDir();
        if (openFile != nullptr) folder = openFile->parent;
        if (file->parent == folder) return file->name;
        return explorer.getAbsolutePath(file);
    }

    void collectLiveFileLookup(HashMap<unsigned long long, ExplorerNode*>& liveFiles) const {
        DynArray<ExplorerNode*> files;
        explorer.getLiveFiles(files);
        for (int i = 0; i < files.getSize(); i++)
            liveFiles.insert(files.get(i)->fileId, files.get(i));
    }

    bool matchingEdge(const DynArray<LinkEdge>& edges, unsigned long long id, int count) const {
        int index = findEdgeIndex(edges, id);
        return index != -1 && edges.get(index).count == count;
    }

    struct RelatedFile {
        unsigned long long fileId;
        int distance;
    };

public:
    LinkGraph(Explorer& exp) : explorer(exp), vertices(hashId) {
        try {
            registerLiveFiles();
        } catch (...) {
            clear();
            throw;
        }
    }

    LinkGraph(const LinkGraph&) = delete;
    LinkGraph& operator=(const LinkGraph&) = delete;

    LinkVertex* getVertex(unsigned long long fileId) const {
        LinkVertex* const* vertex = vertices.find(fileId);
        if (vertex == nullptr) {
            return nullptr;
        }
        return *vertex;
    }

    void addVertex(unsigned long long fileId) {
        if (getVertex(fileId) != nullptr) {
            return;
        }

        LinkVertex* vertex = new LinkVertex;
        vertex->fileId = fileId;
        try {
            vertices.insert(fileId, vertex);
        } catch (...) {
            // Insertion can add the entry before rehashing fails.
            vertices.remove(fileId);
            delete vertex;
            throw;
        }
    }

    void clear() {
        if (vertices.getSize() == 0) {
            return;
        }

        DynArray<LinkVertex*> ownedVertices;
        vertices.collectValues(ownedVertices);
        vertices = HashMap<unsigned long long, LinkVertex*>(hashId);

        for (int i = 0; i < ownedVertices.getSize(); i++) {
            delete ownedVertices.get(i);
        }
    }

    ~LinkGraph() override {
        clear();
    }

    void addEdge(unsigned long long sourceId, unsigned long long targetId) {
        LinkVertex* source = getVertex(sourceId);
        LinkVertex* target = getVertex(targetId);
        if (source == nullptr || target == nullptr) {
            return;
        }

        int outgoingIndex = findEdgeIndex(source->outgoing, targetId);
        int incomingIndex = findEdgeIndex(target->incoming, sourceId);
        if (outgoingIndex != -1 && incomingIndex != -1) {
            source->outgoing.get(outgoingIndex).count++;
            target->incoming.get(incomingIndex).count++;
            return;
        }
        if (outgoingIndex != -1 || incomingIndex != -1) {
            return;
        }

        source->outgoing.push(LinkEdge{targetId, 1});
        try {
            target->incoming.push(LinkEdge{sourceId, 1});
        } catch (...) {
            // Roll back the outgoing entry if the incoming list cannot grow.
            source->outgoing.removeAt(source->outgoing.getSize() - 1);
            throw;
        }
    }

    void removeEdge(unsigned long long sourceId, unsigned long long targetId) {
        LinkVertex* source = getVertex(sourceId);
        LinkVertex* target = getVertex(targetId);
        if (source == nullptr || target == nullptr) {
            return;
        }

        int outgoingIndex = findEdgeIndex(source->outgoing, targetId);
        int incomingIndex = findEdgeIndex(target->incoming, sourceId);
        if (outgoingIndex == -1 || incomingIndex == -1) {
            return;
        }

        if (--source->outgoing.get(outgoingIndex).count == 0) {
            source->outgoing.removeAt(outgoingIndex);
        }
        if (--target->incoming.get(incomingIndex).count == 0) {
            target->incoming.removeAt(incomingIndex);
        }
    }

    void addUnresolved(unsigned long long sourceId, const std::string& target) {
        LinkVertex* source = getVertex(sourceId);
        if (source == nullptr) {
            return;
        }

        int index = findUnresolvedIndex(source->unresolved, target);
        if (index != -1) {
            source->unresolved.get(index).count++;
        } else {
            source->unresolved.push(UnresolvedLink{target, 1});
        }
    }

    void removeUnresolved(unsigned long long sourceId, const std::string& target) {
        LinkVertex* source = getVertex(sourceId);
        if (source == nullptr) {
            return;
        }

        int index = findUnresolvedIndex(source->unresolved, target);
        if (index == -1) {
            return;
        }

        if (--source->unresolved.get(index).count == 0) {
            source->unresolved.removeAt(index);
        }
    }

    void created(const Document& doc) override {
        if (getVertex(doc.getFileId()) == nullptr) registerLiveFiles();
    }
    void forked(const Document& doc) override { created(doc); }
    void restored(const Document& doc) override { created(doc); }

    void binned(const Document& doc) override {
        unsigned long long id = doc.getFileId();
        LinkVertex* vertex = getVertex(id);
        if (vertex == nullptr) return;

        for (int i = 0; i < vertex->outgoing.getSize(); i++) {
            LinkVertex* target = getVertex(vertex->outgoing.get(i).fileId);
            if (target == nullptr || target == vertex) continue;
            int index = findEdgeIndex(target->incoming, id);
            if (index != -1) target->incoming.removeAt(index);
        }
        for (int i = 0; i < vertex->incoming.getSize(); i++) {
            unsigned long long sourceId = vertex->incoming.get(i).fileId;
            LinkVertex* source = getVertex(sourceId);
            if (source == nullptr || source == vertex) continue;
            int index = findEdgeIndex(source->outgoing, id);
            if (index != -1) source->outgoing.removeAt(index);

            ExplorerNode* file = explorer.findLiveFile(sourceId);
            if (file == nullptr || file->document->isBinned()) continue;

            // Saved text retains the original spelling of each reference.
            LinkVertex counts;
            countSaved(file, counts);
            for (int j = 0; j < counts.unresolved.getSize(); j++) {
                const UnresolvedLink& link = counts.unresolved.get(j);
                int existing = findUnresolvedIndex(source->unresolved, link.target);
                if (existing == -1) source->unresolved.push(link);
                else source->unresolved.get(existing).count = link.count;
            }
        }
        vertices.remove(id);
        delete vertex;
    }

    bool validateSave(const Document&, const DocText&, const RingQueue<Operation>&,
                      std::string& cycle) override {
        cycle.clear();
        return true;
    }

    void saved(const Document& doc, const RingQueue<Operation>& ops) override {
        ExplorerNode* source = explorer.findLiveFile(doc.getFileId());
        if (source == nullptr || doc.isBinned()) return;
        if (getVertex(doc.getFileId()) == nullptr) {
            registerLiveFiles();
            return;
        }

        for (int i = 0; i < ops.getSize(); i++) {
            const Operation& op = ops.get(i);
            LinkVertex before;
            LinkVertex after;
            if (op.type == OP_DELETE || op.type == OP_EDIT) countLine(source, op.oldText, before);
            if (op.type == OP_INSERT || op.type == OP_EDIT) countLine(source, op.newText, after);
            updateCounts(source->fileId, before, after, false);
            updateCounts(source->fileId, after, before, true);
        }
    }

    void printLines(const Document&, const DocText& text, std::ostream& out) const override {
        out << text.linesText();
    }

    int linksOut(const Document& doc) const override {
        const LinkVertex* vertex = getVertex(doc.getFileId());
        return vertex == nullptr ? 0 : vertex->outgoing.getSize();
    }

    int backlinks(const Document& doc) const override {
        const LinkVertex* vertex = getVertex(doc.getFileId());
        return vertex == nullptr ? 0 : vertex->incoming.getSize();
    }

    void printBacklinks(const Document& doc, std::ostream& out = std::cout) const {
        const LinkVertex* vertex = getVertex(doc.getFileId());
        if (vertex == nullptr || vertex->incoming.getSize() == 0) return;

        HashMap<unsigned long long, ExplorerNode*> liveFiles(hashId);
        collectLiveFileLookup(liveFiles);
        for (int i = 0; i < vertex->incoming.getSize(); i++) {
            ExplorerNode* const* file = liveFiles.find(vertex->incoming.get(i).fileId);
            if (file != nullptr) out << displayName(*file) << '\n';
        }
    }

    void related(const Document& doc, int h, std::ostream& out = std::cout) const {
        unsigned long long start = doc.getFileId();
        const LinkVertex* source = getVertex(start);
        if (h <= 0 || source == nullptr || source->outgoing.getSize() == 0) return;

        HashMap<unsigned long long, ExplorerNode*> liveFiles(hashId);
        collectLiveFileLookup(liveFiles);

        HashMap<unsigned long long, bool> visited(hashId);
        RingQueue<RelatedFile> queue;
        visited.insert(start, true);
        queue.push(RelatedFile{start, 0});
        while (!queue.empty()) {
            RelatedFile current = queue.pop();
            if (current.distance == h) continue;
            const LinkVertex* vertex = getVertex(current.fileId);
            if (vertex == nullptr) continue;
            for (int i = 0; i < vertex->outgoing.getSize(); i++) {
                unsigned long long id = vertex->outgoing.get(i).fileId;
                ExplorerNode* const* file = liveFiles.find(id);
                if (file == nullptr || visited.contains(id)) continue;
                int distance = current.distance + 1;
                visited.insert(id, true);
                queue.push(RelatedFile{id, distance});
                out << distance << ' ' << displayName(*file) << '\n';
            }
        }
    }

    struct BrokenLink {
        unsigned long long sourceId;
        std::string target;
        int count;
    };

    // Append records so the caller can combine ordinary links and embeds.
    void collectBroken(DynArray<BrokenLink>& results) const {
        DynArray<ExplorerNode*> files;
        explorer.getLiveFiles(files);
        for (int i = 0; i < files.getSize(); i++) {
            unsigned long long id = files.get(i)->fileId;
            const LinkVertex* vertex = getVertex(id);
            if (vertex == nullptr) continue;
            for (int j = 0; j < vertex->unresolved.getSize(); j++) {
                const UnresolvedLink& link = vertex->unresolved.get(j);
                results.push(BrokenLink{id, link.target, link.count});
            }
        }
    }

    void broken(std::ostream& out = std::cout) const {
        DynArray<BrokenLink> results;
        collectBroken(results);
        unsigned long long previousId = 0;
        std::string name;
        for (int i = 0; i < results.getSize(); i++) {
            const BrokenLink& link = results.get(i);
            if (link.sourceId != previousId) {
                name = displayName(explorer.findLiveFile(link.sourceId));
                previousId = link.sourceId;
            }
            out << name << " -> " << link.target << " (link)\n";
        }
    }

    void orphans(std::ostream& out = std::cout) const {
        DynArray<ExplorerNode*> files;
        explorer.getLiveFiles(files);
        for (int i = 0; i < files.getSize(); i++) {
            ExplorerNode* file = files.get(i);
            if (backlinks(*file->document) == 0) out << displayName(file) << '\n';
        }
    }

    bool checkInvariants(std::string& problem) const override {
        problem.clear();
        DynArray<ExplorerNode*> files;
        explorer.getLiveFiles(files);
        if (vertices.getSize() != files.getSize()) {
            problem = "link-graph: vertex count differs from live document count";
            return false;
        }

        for (int i = 0; i < files.getSize(); i++) {
            ExplorerNode* file = files.get(i);
            const LinkVertex* vertex = getVertex(file->fileId);
            std::string location = "link-graph " + explorer.getAbsolutePath(file) + ": ";
            if (vertex == nullptr || vertex->fileId != file->fileId || file->document->isBinned()) {
                problem = location + "invalid live vertex";
                return false;
            }

            LinkVertex expected;
            countSaved(file, expected);
            if (vertex->outgoing.getSize() != expected.outgoing.getSize() ||
                vertex->unresolved.getSize() != expected.unresolved.getSize()) {
                problem = location + "link entries differ from saved text";
                return false;
            }
            for (int j = 0; j < vertex->outgoing.getSize(); j++) {
                const LinkEdge& edge = vertex->outgoing.get(j);
                const LinkVertex* target = getVertex(edge.fileId);
                if (edge.count <= 0 || findEdgeIndex(vertex->outgoing, edge.fileId) != j ||
                    !matchingEdge(expected.outgoing, edge.fileId, edge.count) ||
                    target == nullptr || !matchingEdge(target->incoming, file->fileId, edge.count)) {
                    problem = location + "invalid outgoing edge";
                    return false;
                }
            }
            for (int j = 0; j < vertex->incoming.getSize(); j++) {
                const LinkEdge& edge = vertex->incoming.get(j);
                const LinkVertex* source = getVertex(edge.fileId);
                if (edge.count <= 0 || findEdgeIndex(vertex->incoming, edge.fileId) != j ||
                    source == nullptr || !matchingEdge(source->outgoing, file->fileId, edge.count)) {
                    problem = location + "invalid incoming edge";
                    return false;
                }
            }
            for (int j = 0; j < vertex->unresolved.getSize(); j++) {
                const UnresolvedLink& link = vertex->unresolved.get(j);
                int index = findUnresolvedIndex(expected.unresolved, link.target);
                if (link.count <= 0 || findUnresolvedIndex(vertex->unresolved, link.target) != j ||
                    index == -1 || expected.unresolved.get(index).count != link.count) {
                    problem = location + "invalid unresolved link";
                    return false;
                }
            }
        }
        return true;
    }
};
