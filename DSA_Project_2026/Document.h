#pragma once
#include <iostream>
#include "AllocTracker.h"
#include "AVLTree.h"
#include "Foundations.h"
#include <string>



// this is the basic operation structure
struct Operation {
	int Type; // 1 for insert, 2 for delete , 3 for edit
	int lineId;
	AVLNode* anchor;
	std::string oldText;
	std::string newText;
	std::string oldAuthor;
	std::string newAuthor;
};


Operation* makeInsertOp(int id, AVLNode* a, std::string text, std::string author) {
	Operation* op = new Operation();
	op->Type = 1;
	op->lineId = id;
	op->anchor = a;
	op->newText = text;
	op->newAuthor = author;

	return op;
}


Operation* makeDeleteOp(int id, AVLNode* a, std::string text, std::string author) {
	Operation* op = new Operation();
	op->Type = 2;
	op->lineId = id;
	op->anchor = a;
	op->oldText = text;
	op->oldAuthor = author;

	return op;
}


Operation* makeEditOp(int id, AVLNode* a, std::string oldT, std::string newT
, std::string oldA, std::string newA) {

	Operation* op = new Operation();
	op->Type = 3;
	op->lineId = id;
	op->anchor = a;
	op->oldText = oldT;
	op->oldAuthor = oldA;
	op->newText = newT;
	op->newAuthor = newA;

	return op;


}



class Document {
private:
	std::string name;
	int fileId;
	int headCommit;
	AVLTree* root;
	HashMap<int, AVLNode>* linedIdMap;
	RingQueue<Operation>* stagingQueue;

public:


};