#pragma once

#include <iostream>
#include <string>
#include "Explorer.h"
#include "Integration.h"

struct EmbedEdge {
    unsigned long long fileId;
    int count;
};

struct UnresolvedEmbed {
    std::string target;
    int count;
};

struct EmbedVertex {
    DynArray<EmbedEdge> outgoing;
    DynArray<EmbedEdge> incoming;
    DynArray<UnresolvedEmbed> unresolved;
};

class EmbedGraph : public GraphIntegration {
private:
    typedef HashMap<unsigned long long, EmbedVertex> VertexMap;
    typedef HashMap<unsigned long long, ExplorerNode*> FileMap;

    struct DfsFrame {
        unsigned long long fileId;
        int nextEdge;
    };

    Explorer& explorer;
    VertexMap vertices;

    int findEdgeIndex(const DynArray<EmbedEdge>& edges, unsigned long long id) const {
        for (int i = 0; i < edges.getSize(); i++)
            if (edges.get(i).fileId == id) return i;
        return -1;
    }

    int findUnresolvedIndex(const DynArray<UnresolvedEmbed>& entries,
                            const std::string& target) const {
        for (int i = 0; i < entries.getSize(); i++)
            if (entries.get(i).target == target) return i;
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

    void extractEmbeds(const std::string& text, DynArray<std::string>& targets) const {
        std::string::size_type start = std::string::npos;
        bool mayCloseLink = true;
        for (std::string::size_type i = 0; i + 1 < text.size(); i++) {
            if (mayCloseLink && text.compare(i, 2, "[[") == 0) {
                std::string::size_type end = text.find("]]", i + 2);
                if (end != std::string::npos) {
                    start = std::string::npos;
                    i = end + 1;
                } else mayCloseLink = false;
            } else if (text.compare(i, 8, "{{embed:") == 0) {
                start = i + 8;
                if (i > 0 && text[i - 1] == '{') start = std::string::npos;
                i += 7;
            } else if (start != std::string::npos && text.compare(i, 2, "}}") == 0) {
                std::string target = text.substr(start, i - start);
                if ((i + 2 == text.size() || text[i + 2] != '}') && validTarget(target))
                    targets.push(target);
                start = std::string::npos;
                i++;
            }
        }
    }

    ExplorerNode* resolveTarget(ExplorerNode* source, const std::string& target) const {
        if (target.empty()) return nullptr;
        std::string path = target;
        if (target[0] != '/') {
            path = explorer.getAbsolutePath(source->parent);
            if (path != "/") path += '/';
            path += target;
        }
        ExplorerNode* file = explorer.findByPath(path);
        if (file == nullptr || file->isFolder || file->document == nullptr ||
            file->document->isBinned()) return nullptr;
        return file;
    }

    void collectFiles(DynArray<ExplorerNode*>& ordered, FileMap& files) const {
        explorer.getLiveFiles(ordered);
        for (int i = 0; i < ordered.getSize(); i++)
            files.insert(ordered.get(i)->fileId, ordered.get(i));
    }

    std::string displayName(unsigned long long id, const FileMap& files) const {
        ExplorerNode* const* file = files.find(id);
        if (file == nullptr) return "F" + std::to_string(id);
        ExplorerNode* openFile = explorer.getCurrentFile();
        ExplorerNode* folder = explorer.getCurrentDir();
        if (openFile != nullptr) folder = openFile->parent;
        if ((*file)->parent == folder) return (*file)->name;
        return explorer.getAbsolutePath(*file);
    }

    bool wouldCreateCycle(const VertexMap& graph, unsigned long long sourceId,
                          unsigned long long targetId, const FileMap& files,
                          std::string& cycle) const {
        cycle.clear();
        HashMap<unsigned long long, unsigned long long> predecessor(hashId);
        Stack<DfsFrame> pending;
        predecessor.insert(targetId, targetId);
        pending.push(DfsFrame{targetId, 0});
        while (!pending.empty()) {
            DfsFrame& frame = pending.top();
            if (frame.fileId == sourceId) {
                Stack<unsigned long long> path;
                unsigned long long id = sourceId;
                path.push(id);
                while (id != targetId) {
                    id = *predecessor.find(id);
                    path.push(id);
                }
                std::string targetName = displayName(path.pop(), files);
                cycle = targetName;
                while (!path.empty()) cycle += " -> " + displayName(path.pop(), files);
                cycle += " -> " + targetName;
                return true;
            }
            const EmbedVertex* vertex = graph.find(frame.fileId);
            if (vertex == nullptr || frame.nextEdge == vertex->outgoing.getSize()) {
                pending.pop();
                continue;
            }
            unsigned long long nextId = vertex->outgoing.get(frame.nextEdge++).fileId;
            if (!predecessor.contains(nextId)) {
                predecessor.insert(nextId, frame.fileId);
                pending.push(DfsFrame{nextId, 0});
            }
        }
        return false;
    }

    void changeEdgeCount(DynArray<EmbedEdge>& edges, unsigned long long id, int delta) const {
        int index = findEdgeIndex(edges, id);
        if (index == -1) {
            if (delta > 0) edges.push(EmbedEdge{id, delta});
        } else {
            edges.get(index).count += delta;
            if (edges.get(index).count == 0) edges.removeAt(index);
        }
    }

    void changeEdge(VertexMap& graph, unsigned long long sourceId,
                    unsigned long long targetId, int delta) const {
        EmbedVertex* source = graph.find(sourceId);
        EmbedVertex* target = graph.find(targetId);
        if (source == nullptr || target == nullptr) return;
        changeEdgeCount(source->outgoing, targetId, delta);
        try {
            changeEdgeCount(target->incoming, sourceId, delta);
        } catch (...) {
            changeEdgeCount(source->outgoing, targetId, -delta);
            throw;
        }
    }

    void changeUnresolved(DynArray<UnresolvedEmbed>& entries, const std::string& target,
                          int delta) const {
        int index = findUnresolvedIndex(entries, target);
        if (index == -1) {
            if (delta > 0) entries.push(UnresolvedEmbed{target, delta});
        } else {
            entries.get(index).count += delta;
            if (entries.get(index).count == 0) entries.removeAt(index);
        }
    }

    void countLine(ExplorerNode* source, const std::string& text, EmbedVertex& counts,
                   const EmbedVertex* current) const {
        DynArray<std::string> targets;
        extractEmbeds(text, targets);
        for (int i = 0; i < targets.getSize(); i++) {
            const std::string& name = targets.get(i);
            ExplorerNode* target = resolveTarget(source, name);
            if (target == nullptr ||
                (current != nullptr && findUnresolvedIndex(current->unresolved, name) != -1))
                changeUnresolved(counts.unresolved, name, 1);
            else
                changeEdgeCount(counts.outgoing, target->fileId, 1);
        }
    }

    bool applyOperations(VertexMap& graph, ExplorerNode* source,
                         const RingQueue<Operation>& ops, const FileMap& files,
                         std::string& cycle) const {
        unsigned long long id = source->fileId;
        EmbedVertex* vertex = graph.find(id);
        if (vertex == nullptr) return false;
        for (int i = 0; i < ops.getSize(); i++) {
            const Operation& op = ops.get(i);
            EmbedVertex before;
            EmbedVertex after;
            if (op.type == OP_DELETE || op.type == OP_EDIT)
                countLine(source, op.oldText, before, vertex);
            if (op.type == OP_INSERT || op.type == OP_EDIT)
                countLine(source, op.newText, after, vertex);

            for (int j = 0; j < before.outgoing.getSize(); j++) {
                const EmbedEdge& edge = before.outgoing.get(j);
                int index = findEdgeIndex(after.outgoing, edge.fileId);
                int remaining = index == -1 ? 0 : after.outgoing.get(index).count;
                if (edge.count > remaining) changeEdge(graph, id, edge.fileId, remaining - edge.count);
            }
            for (int j = 0; j < before.unresolved.getSize(); j++) {
                const UnresolvedEmbed& entry = before.unresolved.get(j);
                int index = findUnresolvedIndex(after.unresolved, entry.target);
                int remaining = index == -1 ? 0 : after.unresolved.get(index).count;
                if (entry.count > remaining)
                    changeUnresolved(vertex->unresolved, entry.target, remaining - entry.count);
            }
            for (int j = 0; j < after.outgoing.getSize(); j++) {
                const EmbedEdge& edge = after.outgoing.get(j);
                int index = findEdgeIndex(before.outgoing, edge.fileId);
                int previous = index == -1 ? 0 : before.outgoing.get(index).count;
                if (edge.count <= previous) continue;
                if (findEdgeIndex(vertex->outgoing, edge.fileId) == -1 &&
                    wouldCreateCycle(graph, id, edge.fileId, files, cycle)) return false;
                changeEdge(graph, id, edge.fileId, edge.count - previous);
            }
            for (int j = 0; j < after.unresolved.getSize(); j++) {
                const UnresolvedEmbed& entry = after.unresolved.get(j);
                int index = findUnresolvedIndex(before.unresolved, entry.target);
                int previous = index == -1 ? 0 : before.unresolved.get(index).count;
                if (entry.count <= previous) continue;
                ExplorerNode* target = resolveTarget(source, entry.target);
                if (target != nullptr) {
                    if (wouldCreateCycle(graph, id, target->fileId, files, cycle)) return false;
                    if (findUnresolvedIndex(vertex->unresolved, entry.target) == -1) {
                        changeEdge(graph, id, target->fileId, entry.count - previous);
                        continue;
                    }
                }
                changeUnresolved(vertex->unresolved, entry.target, entry.count - previous);
            }
        }
        return true;
    }

    void heal(const DynArray<ExplorerNode*>& ordered, const FileMap& files) {
        std::string cycle;
        for (int i = 0; i < ordered.getSize(); i++) {
            ExplorerNode* source = ordered.get(i);
            EmbedVertex* vertex = vertices.find(source->fileId);
            if (vertex == nullptr) continue;
            int j = 0;
            while (j < vertex->unresolved.getSize()) {
                const UnresolvedEmbed& entry = vertex->unresolved.get(j);
                ExplorerNode* target = resolveTarget(source, entry.target);
                // Keep the original reference if healing would break the DAG.
                if (target == nullptr ||
                    (findEdgeIndex(vertex->outgoing, target->fileId) == -1 &&
                     wouldCreateCycle(vertices, source->fileId, target->fileId, files, cycle))) {
                    j++;
                    continue;
                }
                changeEdge(vertices, source->fileId, target->fileId, entry.count);
                vertex->unresolved.removeAt(j);
            }
        }
    }

    void collectSavedTargets(const Document& source, DynArray<std::string>& targets) const {
        DocText text;
        source.savedText(text);
        for (AVLNode* line = text.getTree().first(); line != nullptr; line = AVLTree::next(line))
            extractEmbeds(line->text, targets);
    }

    static bool byProjectedFileId(const ProjectedDocument& a, const ProjectedDocument& b) {
        return a.fileId < b.fileId;
    }

    bool validateProjected(const DynArray<ProjectedDocument>& additions, std::string& cycle) const {
        cycle.clear();
        if (additions.getSize() == 0) return true;

        DynArray<ExplorerNode*> live;
        explorer.getLiveFiles(live);
        DynArray<ProjectedDocument> files(additions);
        for (int i = 0; i < live.getSize(); i++) {
            ExplorerNode* file = live.get(i);
            files.push(ProjectedDocument{file->fileId, explorer.getAbsolutePath(file), file->document});
        }
        stableSort(files, byProjectedFileId);

        HashMap<std::string, unsigned long long> paths(hashString);
        HashMap<unsigned long long, std::string> names(hashId);
        VertexMap future(hashId);
        ExplorerNode* openFile = explorer.getCurrentFile();
        ExplorerNode* folder = openFile == nullptr ? explorer.getCurrentDir() : openFile->parent;
        std::string context = explorer.getAbsolutePath(folder);
        if (context != "/") context += '/';

        // Index the whole proposed namespace before resolving any references.
        for (int i = 0; i < files.getSize(); i++) {
            const ProjectedDocument& file = files.get(i);
            paths.insert(file.finalPath, file.fileId);
            std::string::size_type nameStart = file.finalPath.rfind('/') + 1;
            std::string name = file.finalPath;
            if (file.finalPath.substr(0, nameStart) == context)
                name = file.finalPath.substr(nameStart);
            names.insert(file.fileId, name);
            future.insert(file.fileId, EmbedVertex());
        }
        for (int i = 0; i < files.getSize(); i++) {
            const ProjectedDocument& file = files.get(i);
            EmbedVertex* vertex = future.find(file.fileId);
            DynArray<std::string> targets;
            collectSavedTargets(*file.savedTextSource, targets);
            std::string parent = file.finalPath.substr(0, file.finalPath.rfind('/') + 1);
            for (int j = 0; j < targets.getSize(); j++) {
                const std::string& target = targets.get(j);
                const unsigned long long* id = paths.find(target[0] == '/' ? target : parent + target);
                if (id != nullptr) changeEdgeCount(vertex->outgoing, *id, 1);
            }
        }
        return checkProjectedCycles(files, future, names, cycle);
    }

    bool checkProjectedCycles(const DynArray<ProjectedDocument>& files, const VertexMap& future,
                              const HashMap<unsigned long long, std::string>& names,
                              std::string& cycle) const {
        HashMap<unsigned long long, bool> active(hashId);
        Stack<DfsFrame> pending;
        DynArray<unsigned long long> path;
        for (int i = 0; i < files.getSize(); i++) {
            unsigned long long id = files.get(i).fileId;
            if (active.contains(id)) continue;
            pending.push(DfsFrame{id, 0});
            path.push(id);
            active.insert(id, true);

            while (!pending.empty()) {
                DfsFrame& frame = pending.top();
                const EmbedVertex* vertex = future.find(frame.fileId);
                if (frame.nextEdge == vertex->outgoing.getSize()) {
                    *active.find(frame.fileId) = false;
                    pending.pop();
                    path.removeAt(path.getSize() - 1);
                    continue;
                }
                unsigned long long target = vertex->outgoing.get(frame.nextEdge++).fileId;
                const bool* onPath = active.find(target);
                if (onPath == nullptr) {
                    active.insert(target, true);
                    pending.push(DfsFrame{target, 0});
                    path.push(target);
                } else if (*onPath) {
                    int start = 0;
                    while (path.get(start) != target) start++;
                    for (int j = start; j < path.getSize(); j++)
                        cycle += *names.find(path.get(j)) + " -> ";
                    cycle += *names.find(target);
                    return false;
                }
            }
        }
        return true;
    }

    void registerLiveFiles() {
        DynArray<ExplorerNode*> ordered;
        FileMap files(hashId);
        collectFiles(ordered, files);
        for (int i = 0; i < ordered.getSize(); i++) {
            ExplorerNode* file = ordered.get(i);
            if (vertices.contains(file->fileId)) continue;
            EmbedVertex vertex;
            DynArray<std::string> targets;
            collectSavedTargets(*file->document, targets);
            for (int j = 0; j < targets.getSize(); j++)
                changeUnresolved(vertex.unresolved, targets.get(j), 1);
            vertices.insert(file->fileId, vertex);
        }
        heal(ordered, files);
    }

    void refreshUnresolved(ExplorerNode* source, EmbedVertex& vertex) {
        DynArray<std::string> targets;
        collectSavedTargets(*source->document, targets);
        DynArray<UnresolvedEmbed> expected;
        for (int i = 0; i < targets.getSize(); i++) {
            const std::string& name = targets.get(i);
            ExplorerNode* target = resolveTarget(source, name);
            if (target == nullptr || findEdgeIndex(vertex.outgoing, target->fileId) == -1)
                changeUnresolved(expected, name, 1);
        }
        vertex.unresolved = expected;
    }

    void printExpanded(ExplorerNode* source, const DocText& text, int depth,
                       HashMap<unsigned long long, bool>& path, std::ostream& out) const {
        int number = 1;
        std::string indent(depth * 4, ' ');
        for (AVLNode* line = text.getTree().first(); line != nullptr; line = AVLTree::next(line)) {
            out << indent;
            if (depth == 0) out << number++ << ' ';
            out << '[' << line->author << "] " << line->text << '\n';
            if (source == nullptr || depth == 8) continue;

            DynArray<std::string> targets;
            extractEmbeds(line->text, targets);
            for (int i = 0; i < targets.getSize(); i++) {
                ExplorerNode* target = resolveTarget(source, targets.get(i));
                if (target == nullptr) continue;
                if (path.contains(target->fileId)) {
                    out << indent << "    [embed cycle skipped]\n";
                    continue;
                }
                DocText savedText;
                target->document->savedText(savedText);
                path.insert(target->fileId, true);
                printExpanded(target, savedText, depth + 1, path, out);
                path.remove(target->fileId);
            }
        }
    }

    bool matchingEdge(const DynArray<EmbedEdge>& edges, unsigned long long id, int count) const {
        int index = findEdgeIndex(edges, id);
        return index != -1 && edges.get(index).count == count;
    }

public:
    EmbedGraph(Explorer& exp) : explorer(exp), vertices(hashId) { registerLiveFiles(); }

    EmbedGraph(const EmbedGraph&) = delete;
    EmbedGraph& operator=(const EmbedGraph&) = delete;

    const EmbedVertex* getVertex(unsigned long long id) const { return vertices.find(id); }

    bool wouldCreateCycle(unsigned long long sourceId, unsigned long long targetId,
                          std::string& cycle) const {
        DynArray<ExplorerNode*> ordered;
        FileMap files(hashId);
        collectFiles(ordered, files);
        return wouldCreateCycle(vertices, sourceId, targetId, files, cycle);
    }

    bool canEmbed(const Document& doc, const std::string& name, std::string& cycle) const override {
        cycle.clear();
        if (!validTarget(name) || doc.isBinned()) return false;
        DynArray<ExplorerNode*> ordered;
        FileMap files(hashId);
        collectFiles(ordered, files);
        ExplorerNode* const* source = files.find(doc.getFileId());
        if (source == nullptr) return false;
        ExplorerNode* target = resolveTarget(*source, name);
        return target == nullptr ||
            !wouldCreateCycle(vertices, doc.getFileId(), target->fileId, files, cycle);
    }

    bool validateSave(const Document& doc, const DocText&, const RingQueue<Operation>& ops,
                      std::string& cycle) override {
        cycle.clear();
        DynArray<ExplorerNode*> ordered;
        FileMap files(hashId);
        collectFiles(ordered, files);
        ExplorerNode* const* source = files.find(doc.getFileId());
        if (source == nullptr) return false;
        VertexMap tentative(vertices);
        return applyOperations(tentative, *source, ops, files, cycle);
    }

    bool validateFork(const ProjectedDocument& file, std::string& cycle) override {
        DynArray<ProjectedDocument> projected;
        projected.push(file);
        return validateProjected(projected, cycle);
    }

    bool validateRestore(const DynArray<ProjectedDocument>& files, std::string& cycle) override {
        return validateProjected(files, cycle);
    }

    void saved(const Document& doc, const RingQueue<Operation>& ops) override {
        if (!vertices.contains(doc.getFileId())) {
            registerLiveFiles();
            return;
        }
        DynArray<ExplorerNode*> ordered;
        FileMap files(hashId);
        collectFiles(ordered, files);
        ExplorerNode* const* source = files.find(doc.getFileId());
        if (source == nullptr) return;
        std::string cycle;
        // Document and merge call this only after the same operations validate.
        if (!applyOperations(vertices, *source, ops, files, cycle))
            throw "embed-graph: saved operations were not validated";
        heal(ordered, files);
    }

    void created(const Document& doc) override {
        if (!vertices.contains(doc.getFileId())) registerLiveFiles();
    }
    void forked(const Document& doc) override { created(doc); }
    void restored(const Document& doc) override { created(doc); }

    void binned(const Document& doc) override {
        unsigned long long id = doc.getFileId();
        EmbedVertex* vertex = vertices.find(id);
        if (vertex == nullptr) return;
        DynArray<ExplorerNode*> ordered;
        FileMap files(hashId);
        collectFiles(ordered, files);
        for (int i = 0; i < vertex->outgoing.getSize(); i++) {
            const EmbedEdge& edge = vertex->outgoing.get(i);
            EmbedVertex* target = vertices.find(edge.fileId);
            if (target != nullptr) changeEdgeCount(target->incoming, id, -edge.count);
        }
        for (int i = 0; i < vertex->incoming.getSize(); i++) {
            const EmbedEdge& edge = vertex->incoming.get(i);
            EmbedVertex* source = vertices.find(edge.fileId);
            if (source == nullptr) continue;
            changeEdgeCount(source->outgoing, id, -edge.count);
            ExplorerNode* const* file = files.find(edge.fileId);
            if (file != nullptr) refreshUnresolved(*file, *source);
        }
        vertices.remove(id);
        heal(ordered, files);
    }

    int linksOut(const Document&) const override { return 0; }
    int backlinks(const Document&) const override { return 0; }

    void printLines(const Document& doc, const DocText& text, std::ostream& out) const override {
        HashMap<unsigned long long, bool> path(hashId);
        path.insert(doc.getFileId(), true);
        printExpanded(explorer.findLiveFile(doc.getFileId()), text, 0, path, out);
    }

    struct BrokenEmbed {
        unsigned long long sourceId;
        std::string target;
        int count;
    };

    void collectBroken(DynArray<BrokenEmbed>& results) const {
        DynArray<ExplorerNode*> ordered;
        explorer.getLiveFiles(ordered);
        for (int i = 0; i < ordered.getSize(); i++) {
            unsigned long long id = ordered.get(i)->fileId;
            const EmbedVertex* vertex = getVertex(id);
            if (vertex == nullptr) continue;
            for (int j = 0; j < vertex->unresolved.getSize(); j++) {
                const UnresolvedEmbed& entry = vertex->unresolved.get(j);
                results.push(BrokenEmbed{id, entry.target, entry.count});
            }
        }
    }

    void broken(std::ostream& out = std::cout) const {
        DynArray<ExplorerNode*> ordered;
        FileMap files(hashId);
        collectFiles(ordered, files);
        for (int i = 0; i < ordered.getSize(); i++) {
            unsigned long long id = ordered.get(i)->fileId;
            const EmbedVertex* vertex = getVertex(id);
            if (vertex == nullptr) continue;
            for (int j = 0; j < vertex->unresolved.getSize(); j++)
                out << displayName(id, files) << " -> "
                    << vertex->unresolved.get(j).target << " (embed)\n";
        }
    }

    bool checkInvariants(std::string& problem) const override {
        problem.clear();
        DynArray<ExplorerNode*> ordered;
        FileMap files(hashId);
        collectFiles(ordered, files);
        if (vertices.getSize() != ordered.getSize()) {
            problem = "embed-graph: vertex count differs from live document count";
            return false;
        }

        HashMap<unsigned long long, int> indegrees(hashId);
        RingQueue<unsigned long long> ready;
        for (int i = 0; i < ordered.getSize(); i++) {
            ExplorerNode* file = ordered.get(i);
            unsigned long long id = file->fileId;
            const EmbedVertex* vertex = getVertex(id);
            std::string location = "embed-graph " + explorer.getAbsolutePath(file) + ": ";
            if (vertex == nullptr || file->document->isBinned()) {
                problem = location + "missing live vertex";
                return false;
            }
            int degree = vertex->incoming.getSize();
            indegrees.insert(id, degree);
            if (degree == 0) ready.push(id);

            EmbedVertex expected;
            DocText text;
            file->document->savedText(text);
            for (AVLNode* line = text.getTree().first(); line != nullptr; line = AVLTree::next(line))
                countLine(file, line->text, expected, nullptr);

            for (int j = 0; j < vertex->unresolved.getSize(); j++) {
                const UnresolvedEmbed& entry = vertex->unresolved.get(j);
                ExplorerNode* target = resolveTarget(file, entry.target);
                if (target != nullptr) {
                    std::string cycle;
                    if (wouldCreateCycle(vertices, id, target->fileId, files, cycle))
                        problem = location + "saved embed blocked after a lifecycle change: " + cycle;
                    else
                        problem = location + "available embed remains unresolved: " + entry.target;
                    return false;
                }
            }
            if (vertex->outgoing.getSize() != expected.outgoing.getSize() ||
                vertex->unresolved.getSize() != expected.unresolved.getSize()) {
                problem = location + "embed entries differ from saved text";
                return false;
            }
            for (int j = 0; j < vertex->outgoing.getSize(); j++) {
                const EmbedEdge& edge = vertex->outgoing.get(j);
                const EmbedVertex* target = getVertex(edge.fileId);
                if (edge.count <= 0 || findEdgeIndex(vertex->outgoing, edge.fileId) != j ||
                    !files.contains(edge.fileId) || !matchingEdge(expected.outgoing, edge.fileId, edge.count) ||
                    target == nullptr || !matchingEdge(target->incoming, id, edge.count)) {
                    problem = location + "invalid outgoing embed";
                    return false;
                }
            }
            for (int j = 0; j < vertex->incoming.getSize(); j++) {
                const EmbedEdge& edge = vertex->incoming.get(j);
                const EmbedVertex* source = getVertex(edge.fileId);
                if (edge.count <= 0 || findEdgeIndex(vertex->incoming, edge.fileId) != j ||
                    !files.contains(edge.fileId) || source == nullptr ||
                    !matchingEdge(source->outgoing, id, edge.count)) {
                    problem = location + "invalid incoming embed";
                    return false;
                }
            }
            for (int j = 0; j < vertex->unresolved.getSize(); j++) {
                const UnresolvedEmbed& entry = vertex->unresolved.get(j);
                int index = findUnresolvedIndex(expected.unresolved, entry.target);
                if (entry.count <= 0 || findUnresolvedIndex(vertex->unresolved, entry.target) != j ||
                    index == -1 || expected.unresolved.get(index).count != entry.count) {
                    problem = location + "invalid unresolved embed";
                    return false;
                }
            }
        }

        int processed = 0;
        while (!ready.empty()) {
            const EmbedVertex* vertex = getVertex(ready.pop());
            processed++;
            for (int i = 0; i < vertex->outgoing.getSize(); i++) {
                int* count = indegrees.find(vertex->outgoing.get(i).fileId);
                if (--(*count) == 0) ready.push(vertex->outgoing.get(i).fileId);
            }
        }
        if (processed != ordered.getSize()) {
            problem = "embed-graph: directed cycle";
            return false;
        }
        return true;
    }
};
