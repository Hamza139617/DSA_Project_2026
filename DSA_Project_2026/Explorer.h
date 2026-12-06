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

public:
    Explorer() : pathTable(hashString) {
        root = new ExplorerNode("/", true);
        currentDir = root;
        currentFile = nullptr;

        nextFileId = 1;
        documentCount = 0;

        pathTable.insert("/", root);
    }
};