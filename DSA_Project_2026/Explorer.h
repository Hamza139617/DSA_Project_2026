#pragma once
#include <iostream>
#include <string>
#include "Foundations.h"
#include "Document.h"

class Document;

struct ExplorerNode {
    std::string name;
    bool isFolder;
    ExplorerNode* parent;
    DynArray<ExplorerNode*> children;

    unsigned long long fileId;
    Document* document;
    bool starred;

    ExplorerNode(const std::string& n, bool folder,
                 ExplorerNode* p = nullptr) {
        name = n;
        isFolder = folder;
        parent = p;
        fileId = 0;
        document = nullptr;
        starred = false;
    }
};

class Explorer {
private:
    ExplorerNode* root;
    ExplorerNode* currentDir;
    ExplorerNode* currentFile;
    ExplorerNode* binRoot;

    struct BinEntry {
    int binId;
    ExplorerNode* node;
    ExplorerNode* originalParent;
    std::string originalName;
    std::string originalParentPath;
};
    DynArray<BinEntry> binEntries;
    int nextBinId;

    HashMap<std::string, ExplorerNode*> pathTable;
    HashMap<unsigned long long, ExplorerNode*> fileTable;

    unsigned long long nextFileId;
    int documentCount;
    CommitStore commitStore;
    DocumentHooks* documentHooks = nullptr;

    Document* createDocument(const std::string& name, unsigned long long fileId, int tick) {
        return new Document(name, fileId, commitStore, tick, documentHooks);
    }

    void deleteTree(ExplorerNode* node) {
    if (node == nullptr)
        return;

    for (int i = 0; i < node->children.getSize(); i++) {
        deleteTree(node->children.get(i));
    }

    if (!node->isFolder)
        fileTable.remove(node->fileId);
    delete node->document;
    delete node;
}
Explorer(const Explorer& other);

Explorer& operator=(const Explorer& other);

bool isValidName(const std::string& name) {
    if (name.size() < 1 || name.size() > 32)
        return false;

    for (int i = 0; i < static_cast<int>(name.size()); i++) {
        char c = name[i];

        bool letter = (c >= 'A' && c <= 'Z') ||
                      (c >= 'a' && c <= 'z');

        bool digit = (c >= '0' && c <= '9');

        if (!letter && !digit && c != '.' &&
            c != '_' && c != '-') {
            return false;
        }
    }

    return true;
}

static bool byFileId(ExplorerNode* const& left,
                     ExplorerNode* const& right) {
    return left->fileId < right->fileId;
}

std::string getExtension(const std::string& name) const {
    for (int i = static_cast<int>(name.size()) - 1; i >= 0; i--) {
        if (name[i] == '.') {
            return name.substr(i);
        }
    }

    return "";
}

struct ListingEntry {
    ExplorerNode* node;
    int group;

    std::string textKey;
    int numberKey;

    bool numeric;
    bool descending;
};

static bool compareListing(const ListingEntry& a,
                           const ListingEntry& b) {
    if (a.group != b.group)
        return a.group < b.group;

    if (a.numeric) {
        if (a.descending)
            return a.numberKey > b.numberKey;

        return a.numberKey < b.numberKey;
    }

    int result = compareIgnoreCase(a.textKey, b.textKey);

    if (a.descending)
        return result > 0;

    return result < 0;
}

void detachChild(ExplorerNode* parent, ExplorerNode* child) {
    for (int i = 0; i < parent->children.getSize(); i++) {
        if (parent->children.get(i) == child) {
            parent->children.removeAt(i);
            return;
        }
    }
}
void removePaths(ExplorerNode* node) {
    pathTable.remove(getAbsolutePath(node));
    if (!node->isFolder)
        fileTable.remove(node->fileId);

    for (int i = 0; i < node->children.getSize(); i++) {
        removePaths(node->children.get(i));
    }
}
int countDocuments(ExplorerNode* node) const {
    if (!node->isFolder)
        return 1;

    int count = 0;

    for (int i = 0; i < node->children.getSize(); i++) {
        count += countDocuments(node->children.get(i));
    }

    return count;
}

ExplorerNode* findStagedDocument(ExplorerNode* node) {
    if (!node->isFolder) {
        if (node->document->hasStagedChanges())
            return node;

        return nullptr;
    }

    for (int i = 0; i < node->children.getSize(); i++) {
        ExplorerNode* found =
            findStagedDocument(node->children.get(i));

        if (found != nullptr)
            return found;
    }

    return nullptr;
}

void markBinned(ExplorerNode* node, bool status) {
    if (!node->isFolder) {
        node->document->setBinned(status);
        return;
    }

    for (int i = 0; i < node->children.getSize(); i++) {
        markBinned(node->children.get(i), status);
    }
}
void notifyBinChange(ExplorerNode* node, bool status) {
    if (documentHooks == nullptr)
        return;

    if (!node->isFolder) {
        if (status)
            documentHooks->documentBinned(*node->document);
        else
            documentHooks->documentRestored(*node->document);

        return;
    }

    for (int i = 0; i < node->children.getSize(); i++) {
        notifyBinChange(node->children.get(i), status);
    }
}

void addPaths(ExplorerNode* node) {
    pathTable.insert(getAbsolutePath(node), node);
    if (!node->isFolder)
        fileTable.insert(node->fileId, node);

    for (int i = 0; i < node->children.getSize(); i++) {
        addPaths(node->children.get(i));
    }
}

void collectRestorePaths(const ExplorerNode* node, const std::string& path,
                         DynArray<ProjectedDocument>& files) const {
    if (!node->isFolder) {
        files.push(ProjectedDocument{node->fileId, path, node->document});
        return;
    }
    for (int i = 0; i < node->children.getSize(); i++) {
        const ExplorerNode* child = node->children.get(i);
        collectRestorePaths(child, path + "/" + child->name, files);
    }
}

bool isLive(ExplorerNode* node) const {
    while (node != nullptr) {
        if (node == root)
            return true;

        node = node->parent;
    }

    return false;
}
void collectDocuments(ExplorerNode* node,
                      DynArray<Document*>& out) const {
    if (node == nullptr)
        return;

    if (!node->isFolder) {
        if (node->document != nullptr)
            out.push(node->document);

        return;
    }

    for (int i = 0; i < node->children.getSize(); i++) {
        collectDocuments(node->children.get(i), out);
    }
}

bool checkSubtree(
    ExplorerNode* node,
    ExplorerNode* parent,
    bool binned,
    DynArray<ExplorerNode*>& visited,
    HashMap<unsigned long long, bool>& ids,
    std::string& problem) const {

    if (node == nullptr || node->parent != parent) {
        problem = "explorer: invalid parent pointer";
        return false;
    }

    for (int i = 0; i < visited.getSize(); i++) {
        if (visited.get(i) == node) {
            problem = "explorer: repeated node or cycle";
            return false;
        }
    }

    visited.push(node);

    if (!binned) {
        if (findByPath(getAbsolutePath(node)) != node) {
            problem = "explorer: incorrect path entry";
            return false;
        }
    }

    if (node->isFolder) {
        if (node->document != nullptr) {
            problem = "explorer: folder contains document pointer";
            return false;
        }
    }
    else {
        if (node->document == nullptr ||
            node->children.getSize() != 0) {
            problem = "explorer: invalid file node";
            return false;
        }

        if (node->fileId == 0 ||
            ids.contains(node->fileId) ||
            node->fileId != node->document->getFileId()) {

            problem = "explorer: invalid or duplicate FileID";
            return false;
        }

        ids.insert(node->fileId, true);

        ExplorerNode* const* file = fileTable.find(node->fileId);
        if ((!binned && (file == nullptr || *file != node)) ||
            (binned && file != nullptr)) {
            problem = "explorer: incorrect FileID table entry";
            return false;
        }

        if (node->document->isBinned() != binned) {
            problem = "explorer: incorrect bin status";
            return false;
        }
    }

    for (int i = 0; i < node->children.getSize(); i++) {
        if (!checkSubtree(node->children.get(i), node,
                          binned, visited, ids, problem)) {
            return false;
        }
    }

    return true;
}

void purgeSubtree(ExplorerNode* node) {
    if (documentHooks == nullptr)
        return;

    if (!node->isFolder) {
        documentHooks->purgeFile(node->fileId);
        return;
    }

    for (int i = 0; i < node->children.getSize(); i++) {
        purgeSubtree(node->children.get(i));
    }
}

public:
    void setDocumentHooks(DocumentHooks* hooks) {
        documentHooks = hooks;
    }

    CommitStore& getCommitStore() { return commitStore; }
    const CommitStore& getCommitStore() const { return commitStore; }

    ExplorerNode* findLiveFile(unsigned long long fileId) const {
        ExplorerNode* const* file = fileTable.find(fileId);
        return file == nullptr ? nullptr : *file;
    }

    Explorer() : pathTable(hashString), fileTable(hashId) {
        root = new ExplorerNode("/", true);
        currentDir = root;
        currentFile = nullptr;

        nextFileId = 1;
        documentCount = 0;

        pathTable.insert("/", root);

        binRoot = new ExplorerNode("Recycle Bin", true);
        nextBinId = 1;
    }
    ~Explorer() {
    deleteTree(root);
    deleteTree(binRoot);
}

    std::string getAbsolutePath(ExplorerNode* node) const {
    if (node == nullptr)
        return "";

    if (node == root)
        return "/";

    std::string path = "";

    while (node != nullptr && node != root) {
        path = "/" + node->name + path;
        node = node->parent;
    }

    if (node == nullptr)
        return "";

    return path;
}
ExplorerNode* findByPath(const std::string& path) const {
    ExplorerNode* const* found = pathTable.find(path);

    if (found == nullptr)
        return nullptr;

    return *found;
}
ExplorerNode* resolvePath(const std::string& path) const {
    if (path.empty())
        return nullptr;

    ExplorerNode* node;

    if (path[0] == '/')
        node = root;
    else
        node = currentDir;

    std::string part = "";

    for (int i = 0; i <= static_cast<int>(path.size()); i++) {
if (i == static_cast<int>(path.size()) || path[i] == '/'){
            if (part != "") {
                if (!node->isFolder)
                    return nullptr;

                if (part == "..") {
                    if (node->parent != nullptr)
                        node = node->parent;
                }
                else {
                    std::string absolute = getAbsolutePath(node);

                    if (absolute != "/")
                        absolute += "/";

                    absolute += part;

                    node = findByPath(absolute);

                    if (node == nullptr)
                        return nullptr;
                }
            }

            part = "";
        }
        else {
            part += path[i];
        }
    }

    return node;
}

void mkdir(const std::string& name) {
    if (!isValidName(name) || name == "..") {
        std::cout << "error: invalid name \"" 
                  << name << "\"\n";
        return;
    }

    std::string path = getAbsolutePath(currentDir);

    if (path != "/")
        path += "/";

    path += name;

    if (pathTable.contains(path)) {
        std::cout << "error: " << name
                  << " already exists in "
                  << getAbsolutePath(currentDir) << "\n";
        return;
    }

    ExplorerNode* folder = new ExplorerNode(
        name, true, currentDir
    );

    currentDir->children.push(folder);

    pathTable.insert(path, folder);
}

void cd(const std::string& path) {
    if (path == ".." && currentDir == root) {
        std::cout << "error: already at the root\n";
        return;
    }

    ExplorerNode* target = resolvePath(path);

    if (target == nullptr) {
        std::cout << "error: " << path
                  << " does not exist\n";
        return;
    }

    if (!target->isFolder) {
        std::cout << "error: " << path
                  << " is not a folder\n";
        return;
    }

    currentDir = target;
    currentFile = nullptr;
}

void pwd() const {
    std::cout << getAbsolutePath(currentDir) << "\n";
}

std::string breadcrumb() const {
    Stack<std::string> segments;

    ExplorerNode* node = currentDir;

    while (node != root) {
        segments.push(node->name);
        node = node->parent;
    }

    std::string fullPath = "root";

    while (!segments.empty()) {
        fullPath += " > " + segments.pop();
    }

    if (currentFile != nullptr) {
        fullPath += " > " + currentFile->name;
    }

    if (fullPath.size() <= 40)
        return fullPath;

    std::string prefix = "root > ... > ";

    node = currentDir;
    std::string tail;

    if (currentFile != nullptr) {
        tail = currentFile->name;
    }
    else {
        tail = node->name;
        node = node->parent;
    }

    while (node != nullptr && node != root) {
        std::string candidate = node->name + " > " + tail;

        if (prefix.size() + candidate.size() > 40)
            break;

        tail = candidate;
        node = node->parent;
    }

    return prefix + tail;
}

void open(const std::string& path) {
    ExplorerNode* target = resolvePath(path);

    if (target == nullptr) {
        std::cout << "error: " << path
                  << " does not exist\n";
        return;
    }

    if (target->isFolder) {
        std::cout << "error: " << path
                  << " is a folder, not a document\n";
        return;
    }

    currentFile = target;
}

ExplorerNode* getCurrentFile() const {
    return currentFile;
}

ExplorerNode* getCurrentDir() const {
    return currentDir;
}

void newDocument(const std::string& name, int tick) {
    if (!isValidName(name) || name == "..") {
        std::cout << "error: invalid name \""
                  << name << "\"\n";
        return;
    }

    std::string path = getAbsolutePath(currentDir);

    if (path != "/")
        path += "/";

    path += name;

    if (pathTable.contains(path)) {
        std::cout << "error: " << name
                  << " already exists in "
                  << getAbsolutePath(currentDir) << "\n";
        return;
    }

    if (documentCount >= 50) {
        std::cout << "error: limit of 50 documents reached\n";
        return;
    }

    ExplorerNode* file = new ExplorerNode(
        name, false, currentDir
    );

    file->fileId = nextFileId;

    file->document = createDocument(name, nextFileId, tick);

    currentDir->children.push(file);
    pathTable.insert(path, file);
    fileTable.insert(file->fileId, file);

    nextFileId++;
    documentCount++;

    if (documentHooks != nullptr) {
    documentHooks->documentCreated(*file->document);
}

    std::cout << "created " << name
              << " (F" << file->fileId << ")\n";
}

void star(const std::string& name) {
    ExplorerNode* file = resolvePath(name);

    if (file == nullptr) {
        std::cout << "error: " << name
                  << " does not exist\n";
        return;
    }

    if (file->isFolder) {
        std::cout << "error: only files can be starred\n";
        return;
    }

    if (file->starred) {
        std::cout << "error: " << name
                  << " is already starred\n";
        return;
    }

    file->starred = true;
}

void unstar(const std::string& name) {
    ExplorerNode* file = resolvePath(name);

    if (file == nullptr) {
        std::cout << "error: " << name
                  << " does not exist\n";
        return;
    }

    if (file->isFolder) {
        std::cout << "error: only files can be starred\n";
        return;
    }

    if (!file->starred) {
        std::cout << "error: " << name
                  << " is not starred\n";
        return;
    }

    file->starred = false;
}
// code needeed by usama 
void getLiveFiles(DynArray<ExplorerNode*>& out) const {
    out = DynArray<ExplorerNode*>();
    fileTable.collectValues(out);
    stableSort(out, byFileId);
}

void props(const std::string& name) const {
    ExplorerNode* file = resolvePath(name);

    if (file == nullptr) {
        std::cout << "error: " << name
                  << " does not exist\n";
        return;
    }

    if (file->isFolder) {
        std::cout << "error: only files have properties\n";
        return;
    }

    std::cout << "name: " << file->name << "\n";
    std::cout << "extension: " << getExtension(file->name) << "\n";
    std::cout << "lines: " << file->document->getLineCount() << "\n";
    std::cout << "size: " << file->document->sizeInBytes() << " bytes\n";
    std::cout << "last modified: t=" 
              << file->document->getLastModified() << "\n";

    if (file->starred)
        std::cout << "starred: yes\n";
    else
        std::cout << "starred: no\n";
}

void ls(const std::string& sortBy = "name",
        const std::string& order = "asc") const {

    DynArray<ListingEntry> entries;

    for (int i = 0; i < currentDir->children.getSize(); i++) {

        ExplorerNode* node = currentDir->children.get(i);

        ListingEntry entry;

        entry.node = node;
        entry.numeric = false;
        entry.descending = (order == "desc");
        entry.numberKey = 0;
        entry.textKey = node->name;

        if (node->isFolder) {
            entry.group = 1;
            entry.descending = false;
        }
        else {
            if (node->starred)
                entry.group = 0;
            else
                entry.group = 2;

            if (sortBy == "size") {
                entry.numeric = true;
                entry.numberKey = node->document->sizeInBytes();
            }
            else if (sortBy == "modified") {
                entry.numeric = true;
                entry.numberKey = node->document->getLastModified();
            }
            else if (sortBy == "ext") {
                entry.textKey = getExtension(node->name);
            }
        }

        entries.push(entry);
    }

    stableSort(entries, compareListing);

    for (int i = 0; i < entries.getSize(); i++) {

        ExplorerNode* node = entries.get(i).node;

        if (node->isFolder) {
            std::cout << "  " << node->name << "/\n";
        }
        else {
            if (node->starred)
                std::cout << "* ";
            else
                std::cout << "  ";

            std::cout << node->name << "    "
                      << node->document->getLineCount() << " lines    "
                      << node->document->sizeInBytes() << " B    "
                      << "t=" << node->document->getLastModified()
                      << "\n";
        }
    }
}

void rm(const std::string& name) {
    ExplorerNode* node = resolvePath(name);

    if (node == nullptr) {
        std::cout << "error: " << name
                  << " does not exist\n";
        return;
    }

    if (node == root) {
        std::cout << "error: cannot remove root\n";
        return;
    }

    ExplorerNode* staged = findStagedDocument(node);

    if (staged != nullptr) {
        std::cout << "error: " << staged->name
                  << " has staged changes; save or discard first\n";
        return;
    }

    BinEntry entry;

    entry.binId = nextBinId++;
    entry.node = node;
    entry.originalParent = node->parent;
    entry.originalName = node->name;
    entry.originalParentPath = getAbsolutePath(node->parent);

    ExplorerNode* temp = currentDir;

    while (temp != nullptr) {
        if (temp == node) {
            currentDir = node->parent;
            currentFile = nullptr;
            break;
        }

        temp = temp->parent;
    }

    temp = currentFile;

    while (temp != nullptr) {
        if (temp == node) {
            currentFile = nullptr;
            break;
        }

        temp = temp->parent;
    }

    removePaths(node);
    detachChild(node->parent, node);

    node->parent = binRoot;
    binRoot->children.push(node);

    binEntries.push(entry);
    markBinned(node, true);

    notifyBinChange(node, true);

    std::cout << "moved " << node->name;

    if (node->isFolder)
        std::cout << "/";

    std::cout << " to the recycle bin as item "
              << entry.binId << "\n";
}

void bin() const {
    if (binEntries.getSize() == 0) {
        std::cout << "the bin is empty\n";
        return;
    }

    for (int i = 0; i < binEntries.getSize(); i++) {
        const BinEntry& entry = binEntries.get(i);

        std::cout << entry.binId << " "
                  << entry.originalName;

        if (entry.node->isFolder)
            std::cout << "/";

        std::cout << " from "
                  << entry.originalParentPath;

        if (entry.node->isFolder) {
            std::cout << " ("
                      << countDocuments(entry.node)
                      << " documents)";
        }

        std::cout << "\n";
    }
}

int findBinIndex(int binId) const {
    for (int i = 0; i < binEntries.getSize(); i++) {
        if (binEntries.get(i).binId == binId) return i;
    }
    return -1;
}

std::string restoreName(const BinEntry& entry, const std::string& path) const {
    std::string name = entry.originalName;
    std::string extension = getExtension(name);

    std::string base = name.substr(
        0, name.size() - extension.size()
    );

    while (pathTable.contains(path + name)) {
        base += "_restored";
        name = base + extension;
    }
    return name;
}

bool validateRestorePath(const BinEntry& entry, const std::string& path, std::string& cycle) const {
    if (documentHooks == nullptr) return true;
    DynArray<ProjectedDocument> projected;
    collectRestorePaths(entry.node, path, projected);
    return documentHooks->validateRestore(projected, cycle);
}

unsigned long long getNextFileId() const { return nextFileId; }
int getNextBinId() const { return nextBinId; }

int getRestorableBinIds(DynArray<int>& ids) const {
    for (int i = 0; i < binEntries.getSize(); i++) {
        const BinEntry& entry = binEntries.get(i);
        ExplorerNode* parent = isLive(entry.originalParent) ? entry.originalParent : root;
        std::string path = getAbsolutePath(parent);
        if (path != "/") path += '/';
        std::string cycle;
        if (validateRestorePath(entry, path + restoreName(entry, path), cycle))
            ids.push(entry.binId);
    }
    return binEntries.getSize();
}

void restore(int binId) {
    int index = findBinIndex(binId);
    if (index == -1) {
        std::cout << "error: the bin has no item " << binId << "\n";
        return;
    }

    BinEntry entry = binEntries.get(index);
    ExplorerNode* node = entry.node;
    bool parentMissing = !isLive(entry.originalParent);
    ExplorerNode* parent = parentMissing ? root : entry.originalParent;
    std::string path = getAbsolutePath(parent);
    if (path != "/") path += '/';
    std::string name = restoreName(entry, path);
    bool renamed = name != entry.originalName;

    std::string cycle;
    if (!validateRestorePath(entry, path + name, cycle)) {
        std::cout << "error: restore rejected, it would create an embed cycle\n"
                  << "  " << cycle << '\n';
        return;
    }

    detachChild(binRoot, node);

    node->name = name;
    node->parent = parent;

    if (!node->isFolder)
        node->document->setName(name);

    parent->children.push(node);

    addPaths(node);
    markBinned(node, false);

    notifyBinChange(node, false);

    binEntries.removeAt(index);

    std::cout << "restored " << getAbsolutePath(node);

    if (parentMissing && renamed) {
        std::cout << " (its folder is not available; "
                  << entry.originalName << " was taken)";
    }
    else if (parentMissing) {
        std::cout << " (its folder "
                  << entry.originalParentPath
                  << " is not available)";
    }
    else if (renamed) {
        std::cout << " (" << entry.originalName
                  << " was taken)";
    }

    std::cout << "\n";
}

void emptybin() {
    int items = binEntries.getSize();
    int documents = 0;

    for (int i = 0; i < items; i++) {
        ExplorerNode* node = binEntries.get(i).node;

        documents += countDocuments(node);

purgeSubtree(node);
deleteTree(node);
    }

    binRoot->children = DynArray<ExplorerNode*>();
    binEntries = DynArray<BinEntry>();

    documentCount -= documents;

    std::cout << "emptied the bin: " << items;

    if (items == 1)
        std::cout << " item";
    else
        std::cout << " items";

    std::cout << " deleted permanently, "
              << documents << " documents freed\n";
}

// fork ka concept which is used to make a copy of folder keeping the structure which we cannot edit    
Document* fork(const std::string& sourceName,
               const std::string& newName) {

    ExplorerNode* source = resolvePath(sourceName);

    if (source == nullptr) {
        std::cout << "error: " << sourceName
                  << " does not exist\n";
        return nullptr;
    }

    if (source->isFolder) {
        std::cout << "error: " << sourceName
                  << " is a folder, not a document\n";
        return nullptr;
    }

    if (!isValidName(newName) || newName == "..") {
        std::cout << "error: invalid name \""
                  << newName << "\"\n";
        return nullptr;
    }

    ExplorerNode* parent = source->parent;

    std::string path = getAbsolutePath(parent);

    if (path != "/")
        path += "/";

    path += newName;

    if (pathTable.contains(path)) {
        std::cout << "error: " << newName
                  << " already exists in "
                  << getAbsolutePath(parent) << "\n";
        return nullptr;
    }

    if (documentCount >= 50) {
        std::cout << "error: limit of 50 documents reached\n";
        return nullptr;
    }

    if (documentHooks != nullptr) {
        if (!source->document->canFork()) return nullptr;
        ProjectedDocument projected{nextFileId, path, source->document};
        std::string cycle;
        if (!documentHooks->validateFork(projected, cycle)) {
            std::cout << "error: fork rejected, it would create an embed cycle\n"
                      << "  " << cycle << '\n';
            return nullptr;
        }
    }

    Document* copied = source->document->fork(
        newName, nextFileId
    );

    if (copied == nullptr)
        return nullptr;

    ExplorerNode* file = new ExplorerNode(
        newName, false, parent
    );

    file->fileId = nextFileId;
    file->document = copied;

    parent->children.push(file);
    pathTable.insert(path, file);
    fileTable.insert(file->fileId, file);

    nextFileId++;
    documentCount++;

    if (documentHooks != nullptr) {
    documentHooks->indexFork(*copied);
}

    std::cout << "created " << newName
              << " (F" << file->fileId
              << ") as a fork of " << source->name
              << " at c" << copied->getHead()->id << "\n";

    return copied;
}

void getAllDocuments(DynArray<Document*>& out) const {
    out = DynArray<Document*>();

    collectDocuments(root, out);
    collectDocuments(binRoot, out);
}

bool checkInvariants(std::string& problem) const {
    DynArray<ExplorerNode*> visited;
    HashMap<unsigned long long, bool> ids(hashId);

    if (!checkSubtree(root, nullptr, false,
                      visited, ids, problem))
        return false;

    if (visited.getSize() != pathTable.getSize()) {
        problem = "explorer: path table size mismatch";
        return false;
    }

    // The live tree walk checks every expected entry without dereferencing table pointers.
    if (ids.getSize() != fileTable.getSize()) {
        problem = "explorer: FileID table size mismatch";
        return false;
    }

    if (!checkSubtree(binRoot, nullptr, true,
                      visited, ids, problem))
        return false;

    if (ids.getSize() != documentCount ||
        documentCount > 50) {
        problem = "explorer: incorrect document count";
        return false;
    }

    if (binEntries.getSize() != binRoot->children.getSize()) {
        problem = "explorer: incorrect bin count";
        return false;
    }

    for (int i = 0; i < binEntries.getSize(); i++) {
        if (binEntries.get(i).node !=
            binRoot->children.get(i)) {

            problem = "explorer: incorrect bin entry";
            return false;
        }
    }

    return true;
}
};
