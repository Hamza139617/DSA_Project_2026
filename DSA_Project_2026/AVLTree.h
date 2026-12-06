#pragma once
#include <string>
#include "AllocTracker.h"

// it is just a simple avl tree

struct AVLNode {
    unsigned long long lineId;
    std::string text, author;
    AVLNode* left;
    AVLNode* right;
    AVLNode* parent;
    int height, size;

    AVLNode(unsigned long long id, const std::string& lineText, const std::string& lineAuthor)
        : lineId(id), text(lineText), author(lineAuthor), left(nullptr), right(nullptr),
        parent(nullptr), height(1), size(1) {
    }
};

inline int getMax(int a, int b) { return a > b ? a : b; }

class AVLTree {
private:
    AVLNode* root;

    static int heightOf(const AVLNode* node) { return node == nullptr ? 0 : node->height; }
    static int sizeOf(const AVLNode* node) { return node == nullptr ? 0 : node->size; }
    static int balanceOf(const AVLNode* node) {
        return node == nullptr ? 0 : heightOf(node->left) - heightOf(node->right);
    }
    static void updateNode(AVLNode* node) {
        if (node == nullptr) return;
        node->height = getMax(heightOf(node->left), heightOf(node->right)) + 1;
        node->size = sizeOf(node->left) + sizeOf(node->right) + 1;
    }
    void replaceChild(AVLNode* parent, AVLNode* oldChild, AVLNode* newChild) {
        if (parent == nullptr) root = newChild;
        else if (parent->left == oldChild) parent->left = newChild;
        else parent->right = newChild;
        if (newChild != nullptr) newChild->parent = parent;
    }
    AVLNode* rotateLeft(AVLNode* node) { // left rotation 
        AVLNode* top = node->right;
        node->right = top->left;
        if (top->left != nullptr) top->left->parent = node;
        replaceChild(node->parent, node, top);
        top->left = node;
        node->parent = top;
        updateNode(node);
        updateNode(top);
        return top;
    }
    AVLNode* rotateRight(AVLNode* node) { // right rotation
        AVLNode* top = node->left;
        node->left = top->right;
        if (top->right != nullptr) top->right->parent = node;
        replaceChild(node->parent, node, top);
        top->right = node;
        node->parent = top;
        updateNode(node);
        updateNode(top);
        return top;
    }
    void rebalanceFrom(AVLNode* node) { // for rebalancing from
        while (node != nullptr) {
            updateNode(node);
            int balance = balanceOf(node);
            if (balance > 1) {
                if (balanceOf(node->left) < 0) rotateLeft(node->left);
                node = rotateRight(node);
            }
            else if (balance < -1) {
                if (balanceOf(node->right) > 0) rotateRight(node->right);
                node = rotateLeft(node);
            }
            node = node->parent;
        }
    }
    static AVLNode* leftmost(AVLNode* node) { // this is the one for getting the left most
        while (node != nullptr && node->left != nullptr) node = node->left;
        return node;
    }
    static AVLNode* rightmost(AVLNode* node) { // this is for getting the rightmost
        while (node != nullptr && node->right != nullptr) node = node->right;
        return node;
    }
    AVLNode* copySubtree(const AVLNode* node, AVLNode* newParent) { // for copying a subtree
        if (node == nullptr) return nullptr;
        AVLNode* copy = new AVLNode(node->lineId, node->text, node->author);
        copy->height = node->height;
        copy->size = node->size;
        copy->parent = newParent;
        copy->left = copySubtree(node->left, copy);
        copy->right = copySubtree(node->right, copy);
        return copy;
    }
    void destroySubtree(AVLNode* node) {
        if (node == nullptr) return;
        destroySubtree(node->left);
        destroySubtree(node->right);
        delete node;
    }
    bool checkSubtree(const AVLNode* node, const AVLNode* expectedParent, std::string& problem) const {
        if (node == nullptr) return true;
        std::string name = "node L" + std::to_string(node->lineId);
        if (node->parent != expectedParent) {
            problem = "avl-parent: " + name + ", wrong parent pointer";
            return false;
        }
        if (!checkSubtree(node->left, node, problem) || !checkSubtree(node->right, node, problem)) return false;
        int expectedHeight = getMax(heightOf(node->left), heightOf(node->right)) + 1;
        int expectedSize = sizeOf(node->left) + sizeOf(node->right) + 1;
        if (node->height != expectedHeight) {
            problem = "avl-height: " + name + ", height " + std::to_string(node->height) + " should be " + std::to_string(expectedHeight);
            return false;
        }
        if (node->size != expectedSize) {
            problem = "avl-size: " + name + ", size " + std::to_string(node->size) + " should be " + std::to_string(expectedSize);
            return false;
        }
        int balance = balanceOf(node);
        if (balance > 1 || balance < -1) {
            problem = "avl-balance: " + name + ", balance factor " + std::to_string(balance);
            return false;
        }
        return true;
    }
public:
    AVLTree() : root(nullptr) {}
    AVLTree(const AVLTree& other) : root(copySubtree(other.root, nullptr)) {}
    AVLTree& operator=(const AVLTree& other) {
        if (this == &other) return *this;
        AVLTree fresh(other);
        AVLNode* temp = root;
        root = fresh.root;
        fresh.root = temp;
        return *this;
    }
    ~AVLTree() { destroySubtree(root); }
    AVLNode* insert(AVLNode* anchor, unsigned long long id, const std::string& text, const std::string& author) {
        AVLNode* fresh = new AVLNode(id, text, author);
        if (root == nullptr) { root = fresh; return fresh; }
        AVLNode* attachTo;
        if (anchor == nullptr) {
            attachTo = leftmost(root);
            attachTo->left = fresh;
        }
        else if (anchor->right == nullptr) {
            attachTo = anchor;
            anchor->right = fresh;
        }
        else {
            attachTo = leftmost(anchor->right);
            attachTo->left = fresh;
        }
        fresh->parent = attachTo;
        rebalanceFrom(attachTo);
        return fresh;
    }
    void erase(AVLNode* node) { // for erasing a whole tree
        if (node == nullptr) return;
        AVLNode* start;
        if (node->left == nullptr || node->right == nullptr) {
            AVLNode* child = node->left != nullptr ? node->left : node->right;
            start = node->parent;
            replaceChild(node->parent, node, child);
        }
        else {
            AVLNode* successor = leftmost(node->right);
            if (successor->parent == node) start = successor;
            else {
                start = successor->parent;
                replaceChild(successor->parent, successor, successor->right);
                successor->right = node->right;
                successor->right->parent = successor;
            }
            successor->left = node->left;
            successor->left->parent = successor;
            replaceChild(node->parent, node, successor);
        }
        delete node;
        rebalanceFrom(start);
    }
    AVLNode* select(int k) const {
        if (k < 1 || k > sizeOf(root)) return nullptr;
        AVLNode* cur = root;
        while (cur != nullptr) {
            int leftSize = sizeOf(cur->left);
            if (k <= leftSize) cur = cur->left;
            else if (k == leftSize + 1) return cur;
            else { k -= leftSize + 1; cur = cur->right; }
        }
        return nullptr;
    }
    int rank(const AVLNode* node) const {
        if (node == nullptr) return 0;
        int result = sizeOf(node->left) + 1;
        const AVLNode* cur = node;
        while (cur->parent != nullptr) {
            if (cur->parent->right == cur) result += sizeOf(cur->parent->left) + 1;
            cur = cur->parent;
        }
        return result;
    }
    AVLNode* first() const { return leftmost(root); }
    AVLNode* last() const { return rightmost(root); }
    static AVLNode* next(AVLNode* node) {
        if (node == nullptr) return nullptr;
        if (node->right != nullptr) return leftmost(node->right);
        AVLNode* cur = node;
        while (cur->parent != nullptr && cur->parent->right == cur) cur = cur->parent;
        return cur->parent;
    }
    static AVLNode* previous(AVLNode* node) {
        if (node == nullptr) return nullptr;
        if (node->left != nullptr) return rightmost(node->left);
        AVLNode* cur = node;
        while (cur->parent != nullptr && cur->parent->left == cur) cur = cur->parent;
        return cur->parent;
    }
    AVLNode* getRoot() const { return root; }
    int getSize() const { return sizeOf(root); }
    bool empty() const { return root == nullptr; }
    void clear() { destroySubtree(root); root = nullptr; }
    bool checkInvariants(std::string& problem) const { return checkSubtree(root, nullptr, problem); }
};
