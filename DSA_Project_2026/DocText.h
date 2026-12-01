#pragma once
#include <string>
#include "Foundations.h"
#include "AVLTree.h"
#include "Operation.h"

class DocText {	// a cls represneting the text oft the doument
private:
	AVLTree tree;
	HashMap<unsigned long long, AVLNode*> lineMap;

	void rebuildMap() {
		lineMap = HashMap<unsigned long long, AVLNode*>(hashId);
		for (AVLNode* cur = tree.first(); cur != nullptr; cur = AVLTree::next(cur)) lineMap.insert(cur->lineId, cur);
	}

public:
	DocText() : tree(), lineMap(hashId) {
	}

	DocText(const DocText& other) : tree(other.tree), lineMap(hashId) {
		rebuildMap(); // the coped nodes are new objects, so the map must point at them
	}

	DocText& operator=(const DocText& other) {
		if (this == &other) return *this;

		tree = other.tree;
		rebuildMap();
		return *this;
	}

	int getLineCount() const { return tree.getSize(); }
	const AVLTree& getTree() const { return tree; }
	AVLNode* select(int n) const { return tree.select(n); }
	AVLNode* lastLine() const { return tree.last(); }

	AVLNode* findLine(unsigned long long id) const {
		if (id == 0) return nullptr;
		AVLNode* const* found = lineMap.find(id);
		if (found == nullptr) return nullptr;
		return *found;
	}

	bool applyOp(const Operation& op) { // for applying specific operations
		if (op.type == OP_INSERT) {
			if (lineMap.contains(op.lineId)) return false;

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

		node->text = op.newText;
		node->author = op.newAuthor;
		return true;
	}

	std::string linesText() const {
		std::string out = "";
		int number = 1;
		for (AVLNode* cur = tree.first(); cur != nullptr; cur = AVLTree::next(cur)) {
			out += std::to_string(number) + " [" + cur->author + "] " + cur->text + "\n";
			number++;
		}
		return out;
	}

	std::string authorsText() const {	// for creting summary of how much the lines each other owns
		DynArray<std::string> names;
		DynArray<int> counts;

		for (AVLNode* cur = tree.first(); cur != nullptr; cur = AVLTree::next(cur)) {
			int found = -1;
			for (int i = 0; i < names.getSize(); i++) {
				if (names.get(i) == cur->author) {
					found = i;
					break;
				}
			}
			if (found == -1) {
				names.push(cur->author);
				counts.push(1);
			}
			else {
				counts.get(found)++;
			}
		}

		std::string out = "";
		for (int i = 0; i < names.getSize(); i++) {
			out += names.get(i) + " " + std::to_string(counts.get(i)) + (counts.get(i) == 1 ? " line" : " lines") + "\n";
		}
		return out;
	}

	int sizeInBytes() const {
		int total = 0;
		for (AVLNode* cur = tree.first(); cur != nullptr; cur = AVLTree::next(cur)) total += static_cast<int>(cur->text.size()) + 1;
		return total;
	}

	bool sameAs(const DocText& other) const {
		AVLNode* a = tree.first();
		AVLNode* b = other.tree.first();
		while (a != nullptr && b != nullptr) {
			if (a->lineId != b->lineId || a->text != b->text || a->author != b->author) return false;
			a = AVLTree::next(a);
			b = AVLTree::next(b);
		}
		return a == nullptr && b == nullptr;
	}

	bool checkInvariants(const std::string& name, std::string& problem) const { // for checking if the class is proper or not
		if (!tree.checkInvariants(problem)) {
			int colon = static_cast<int>(problem.find(": "));
			if (colon >= 0) problem.insert(colon + 2, name + ", ");
			return false;
		}

		if (lineMap.getSize() != tree.getSize()) {
			problem = "lineid-map: " + name + ", map has " + std::to_string(lineMap.getSize()) + " entries but the tree has " + std::to_string(tree.getSize()) + " lines";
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