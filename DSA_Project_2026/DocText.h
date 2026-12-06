#pragma once
#include <string>
#include "Foundations.h"
#include "AVLTree.h"
#include "Operation.h"

class DocText { // represents the text of the document in which the text is stored throught hree
private:
    AVLTree tree;
    HashMap<unsigned long long, AVLNode*> lineMap;

    void rebuildMap() {
        lineMap = HashMap<unsigned long long, AVLNode*>(hashId);
        for (AVLNode* cur = tree.first(); cur != nullptr; cur = AVLTree::next(cur))
            lineMap.insert(cur->lineId, cur);
    }
public:
    DocText() : tree(), lineMap(hashId) {}
    DocText(const DocText& other) : tree(other.tree), lineMap(hashId) { rebuildMap(); }
    DocText& operator=(const DocText& other) {
        if (this == &other) return *this;
        tree = other.tree;
        rebuildMap();
        return *this;
    }
    int getLineCount() const { return tree.getSize(); } // getting the line cocunt
    const AVLTree& getTree() const { return tree; }
    AVLNode* select(int n) const { return tree.select(n); }
    AVLNode* lastLine() const { return tree.last(); }
    AVLNode* findLine(unsigned long long id) const {
        AVLNode* const* found = lineMap.find(id);
        return found == nullptr ? nullptr : *found;
    }
    bool applyOp(const Operation& op) { // applying th operation
        if (op.type == OP_INSERT) {
            if (op.lineId == 0 || lineMap.contains(op.lineId)) return false;
            AVLNode* anchor = nullptr;
            if (op.anchorId != 0) {
                anchor = findLine(op.anchorId);
                if (anchor == nullptr) return false;
            }
            AVLNode* made = tree.insert(anchor, op.lineId, op.newText, op.newAuthor);
            lineMap.insert(op.lineId, made);
            return true;
        }
        AVLNode* node = findLine(op.lineId);
        if (node == nullptr) return false;
        if (op.type == OP_DELETE) {
            lineMap.remove(op.lineId);
            tree.erase(node);
            return true;
        }
        if (op.type != OP_EDIT) return false;
        node->text = op.newText;
        node->author = op.newAuthor;
        return true;
    }
    std::string linesText() const {
        std::string out;
        int number = 1;
        for (AVLNode* cur = tree.first(); cur != nullptr; cur = AVLTree::next(cur)) {
            out += std::to_string(number++) + " [" + cur->author + "] " + cur->text + "\n";
        }
        return out;
    }
    std::string authorsText() const { // for getting the authors text
        DynArray<std::string> names;
        HashMap<std::string, int> counts(hashString);
        for (AVLNode* cur = tree.first(); cur != nullptr; cur = AVLTree::next(cur)) {
            int* count = counts.find(cur->author);
            if (count == nullptr) {
                names.push(cur->author);
                counts.insert(cur->author, 1);
            }
            else ++(*count);
        }
        std::string out;
        for (int i = 0; i < names.getSize(); i++) {
            const std::string& name = names.get(i);
            int count = *counts.find(name);
            out += name + " " + std::to_string(count) + (count == 1 ? " line\n" : " lines\n");
        }
        return out;
    }
    int sizeInBytes() const {
        int total = 0;
        for (AVLNode* cur = tree.first(); cur != nullptr; cur = AVLTree::next(cur))
            total += static_cast<int>(cur->text.size()) + 1;
        return total;
    }
    bool sameAs(const DocText& other) const { // for checking if a specific doctext is as sames as another one
        AVLNode* a = tree.first();
        AVLNode* b = other.tree.first();
        while (a != nullptr && b != nullptr) {
            if (a->lineId != b->lineId || a->text != b->text || a->author != b->author) return false;
            a = AVLTree::next(a);
            b = AVLTree::next(b);
        }
        return a == nullptr && b == nullptr;
    }
    bool checkInvariants(const std::string& name, std::string& problem) const { 
        if (!tree.checkInvariants(problem)) {
            std::string::size_type colon = problem.find(": ");
            if (colon != std::string::npos) problem.insert(colon + 2, name + ", ");
            return false;
        }
        if (lineMap.getSize() != tree.getSize()) {
            problem = "lineid-map: " + name + ", map size differs from line count";
            return false;
        }
        for (AVLNode* cur = tree.first(); cur != nullptr; cur = AVLTree::next(cur)) {
            if (findLine(cur->lineId) != cur) {
                problem = "lineid-map: " + name + ", line L" + std::to_string(cur->lineId) + " is missing or points at the wrong node";
                return false;
            }
        }
        return true;
    }
};
