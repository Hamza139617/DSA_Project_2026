#pragma once
#include <string>
#include "Foundations.h"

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

    void deleteTree(ExplorerNode* node) {
    if (node == nullptr)
        return;

    for (int i = 0; i < node->children.getSize(); i++) {
        deleteTree(node->children.get(i));
    }

    delete node;
}

public:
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
};