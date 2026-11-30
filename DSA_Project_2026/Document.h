#pragma once
#include <iostream>
#include "AllocTracker.h"
#include "AVLTree.h"
#include "Foundations.h"
#include <string>


class Document {
private:
	std::string name;
	int fileId;
	int headCommit;
	AVLTree* root;
	HashMap<int, AVLNode>* linedIdMap;

public:
};