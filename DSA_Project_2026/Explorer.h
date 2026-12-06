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

    HashMap<std::string, ExplorerNode*> pathTable;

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

public:
    void setDocumentHooks(DocumentHooks* hooks) {
        documentHooks = hooks;
    }

    CommitStore& getCommitStore() { return commitStore; }

    ExplorerNode* findLiveFile(unsigned long long fileId) const {
        DynArray<ExplorerNode*> files;
        getLiveFiles(files);
        for (int i = 0; i < files.getSize(); ++i)
            if (files.get(i)->fileId == fileId) return files.get(i);
        return nullptr;
    }

    Explorer() : pathTable(hashString) {
        root = new ExplorerNode("/", true);
        currentDir = root;
        currentFile = nullptr;

        nextFileId = 1;
        documentCount = 0;

        pathTable.insert("/", root);
    }
    ~Explorer() {
    deleteTree(root);
}

    std::string getAbsolutePath(ExplorerNode* node) const {
    if (node == nullptr)
        return "";

    if (node == root)
        return "/";

    std::string path = "";

    while (node != root) {
        path = "/" + node->name + path;
        node = node->parent;
    }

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
        if (i == path.size() || path[i] == '/') {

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

    nextFileId++;
    documentCount++;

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

    if (root == nullptr)
        return;

    Stack<ExplorerNode*> pending;
    pending.push(root);

    while (!pending.empty()) {
        ExplorerNode* node = pending.pop();

        if (node->isFolder) {
            for (int i = 0; i < node->children.getSize(); i++) {
                pending.push(node->children.get(i));
            }
        }
        else if (node->document != nullptr) {
            out.push(node);
        }
    }

    stableSort(out, byFileId);
}
};