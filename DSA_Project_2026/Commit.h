#pragma once
#include <string>
#include "Foundations.h"
#include "Operation.h"
#include "DocText.h"

struct Commit {
	unsigned long long id;
	Commit* parent1;
	Commit* parent2;
	int tick;
	int depth;
	RingQueue<Operation> ops;
	int refCount;
	int stampOne;
	int stampTwo;

	Commit() {
		id = 0;
		parent1 = nullptr;
		parent2 = nullptr;
		tick = 0;
		depth = 0;
		refCount = 0;
		stampOne = 0;
		stampTwo = 0;
	}
};

bool newestFirst(Commit* const& a, Commit* const& b) {
	if (a->depth != b->depth) return a->depth > b->depth;
	return a->id < b->id;
}

std::string authorsOfCommit(const Commit* commit) {
	DynArray<std::string> names;
	for (int i = 0; i < commit->ops.getSize(); i++) {
		const Operation& op = commit->ops.get(i);
		if (op.type == OP_DELETE) continue; // a DeleteLine does not record who deleted the line
		bool known = false;
		for (int j = 0; j < names.getSize(); j++) {
			if (names.get(j) == op.newAuthor) known = true;
		}
		if (!known) names.push(op.newAuthor);
	}

	std::string out = "";
	for (int i = 0; i < names.getSize(); i++) {
		if (i > 0) out += ", ";
		out += names.get(i);
	}
	return out;
}

std::string commitLine(const Commit* commit) {
	std::string line = "c" + std::to_string(commit->id) + " t=" + std::to_string(commit->tick) + " depth " + std::to_string(commit->depth);
	if (commit->parent1 == nullptr) return line + " root";

	line += " ops " + std::to_string(commit->ops.getSize());
	if (commit->parent2 != nullptr) line += " merges c" + std::to_string(commit->parent2->id);

	std::string who = authorsOfCommit(commit);
	if (who != "") line += " authors " + who;
	return line;
}

std::string commitLogText(const Commit* head) {
	std::string out = "";
	for (const Commit* cur = head; cur != nullptr; cur = cur->parent1) out += commitLine(cur) + "\n";
	return out;
}

bool isOnFirstParentChain(const Commit* head, const Commit* target) {
	for (const Commit* cur = head; cur != nullptr; cur = cur->parent1) {
		if (cur == target) return true;
	}
	return false;
}

void replayChain(const Commit* target, DocText& result) {
	Stack<const Commit*> pending;
	for (const Commit* cur = target; cur != nullptr; cur = cur->parent1) pending.push(cur);

	while (!pending.empty()) { // the root is on top, so the oldest commit is replayed first
		const Commit* cur = pending.pop();
		for (int i = 0; i < cur->ops.getSize(); i++) result.applyOp(cur->ops.get(i));
	}
}

class CommitStore {
private:
	HashMap<unsigned long long, Commit*> commits;
	unsigned long long nextId;
	int stampCounter;

	CommitStore(const CommitStore&); // copying a store is not allowed, so these are private and never defined
	CommitStore& operator=(const CommitStore&);

	static int& stampField(Commit* commit, bool first) {
		if (first) return commit->stampOne;
		return commit->stampTwo;
	}

	void collectAncestors(Commit* start, int stamp, bool first, DynArray<Commit*>& visited) {
		Stack<Commit*> pending;
		stampField(start, first) = stamp;
		visited.push(start);
		pending.push(start);

		while (!pending.empty()) {
			Commit* cur = pending.pop();
			Commit* parents[2] = { cur->parent1, cur->parent2 };
			for (int i = 0; i < 2; i++) {
				Commit* parent = parents[i];
				if (parent != nullptr && stampField(parent, first) != stamp) {
					stampField(parent, first) = stamp;
					visited.push(parent);
					pending.push(parent);
				}
			}
		}
	}

public:
	CommitStore() : commits(hashId) {
		nextId = 1;
		stampCounter = 0;
	}

	~CommitStore() {
		DynArray<Commit*> left;
		commits.collectValues(left);
		for (int i = 0; i < left.getSize(); i++) delete left.get(i);
	}

	Commit* createRoot(int tick) {
		Commit* commit = new Commit();
		commit->id = nextId++;
		commit->tick = tick;
		commit->depth = 0;
		commits.insert(commit->id, commit);
		return commit;
	}

	Commit* createCommit(Commit* parent1, Commit* parent2, int tick, const RingQueue<Operation>& ops) {
		Commit* commit = new Commit();
		commit->id = nextId++;
		commit->parent1 = parent1;
		commit->parent2 = parent2;
		commit->tick = tick;
		commit->ops = ops;

		int deepest = parent1->depth;
		if (parent2 != nullptr && parent2->depth > deepest) deepest = parent2->depth;
		commit->depth = deepest + 1;

		parent1->refCount++;
		if (parent2 != nullptr) parent2->refCount++;
		commits.insert(commit->id, commit);
		return commit;
	}

	void retain(Commit* commit) {
		commit->refCount++;
	}

	void release(Commit* commit) {
		Stack<Commit*> pending;
		pending.push(commit);

		while (!pending.empty()) {
			Commit* cur = pending.pop();
			cur->refCount--;
			if (cur->refCount > 0) continue;

			if (cur->parent1 != nullptr) pending.push(cur->parent1);
			if (cur->parent2 != nullptr) pending.push(cur->parent2);
			commits.remove(cur->id);
			delete cur;
		}
	}

	Commit* find(unsigned long long id) const {
		Commit* const* found = commits.find(id);
		if (found == nullptr) return nullptr;
		return *found;
	}

	int getCount() const {
		return commits.getSize();
	}

	bool isAncestor(Commit* ancestor, Commit* descendant) {
		DynArray<Commit*> visited;
		int stamp = ++stampCounter;
		collectAncestors(descendant, stamp, true, visited);
		return ancestor->stampOne == stamp;
	}

	Commit* findCommon(Commit* a, Commit* b, DynArray<Commit*>& aheadOfA, DynArray<Commit*>& aheadOfB) {
		DynArray<Commit*> visitedA;
		DynArray<Commit*> visitedB;
		int stampA = ++stampCounter;
		int stampB = ++stampCounter;
		collectAncestors(a, stampA, true, visitedA);
		collectAncestors(b, stampB, false, visitedB);

		Commit* best = nullptr;
		for (int i = 0; i < visitedA.getSize(); i++) {
			Commit* cur = visitedA.get(i);
			if (cur->stampTwo != stampB) {
				aheadOfA.push(cur);
				continue;
			}
			if (best == nullptr || cur->depth > best->depth || (cur->depth == best->depth && cur->id < best->id)) best = cur;
		}

		for (int i = 0; i < visitedB.getSize(); i++) {
			Commit* cur = visitedB.get(i);
			if (cur->stampOne != stampA) aheadOfB.push(cur);
		}
		return best;
	}

	bool checkInvariants(const DynArray<Commit*>& heads, std::string& problem) const {
		DynArray<Commit*> all;
		commits.collectValues(all);

		HashMap<unsigned long long, int> expected(hashId);
		for (int i = 0; i < all.getSize(); i++) expected.insert(all.get(i)->id, 0);

		for (int i = 0; i < all.getSize(); i++) {
			Commit* cur = all.get(i);
			std::string name = "c" + std::to_string(cur->id);

			if (cur->parent1 == nullptr && cur->parent2 != nullptr) {
				problem = "dag-parent: " + name + " has a second parent but no first parent";
				return false;
			}

			Commit* parents[2] = { cur->parent1, cur->parent2 };
			int deepest = -1;
			for (int j = 0; j < 2; j++) {
				Commit* parent = parents[j];
				if (parent == nullptr) continue;
				if (find(parent->id) != parent) {
					problem = "dag-parent: " + name + " has a parent that is not stored";
					return false;
				}
				(*expected.find(parent->id))++;
				if (parent->depth > deepest) deepest = parent->depth;
			}

			if (cur->depth != deepest + 1) {
				problem = "dag-depth: " + name + ", depth " + std::to_string(cur->depth) + " should be " + std::to_string(deepest + 1); // also rules out cycles
				return false;
			}
		}

		for (int i = 0; i < heads.getSize(); i++) {
			Commit* head = heads.get(i);
			if (find(head->id) != head) {
				problem = "dag-head: a document head is not stored";
				return false;
			}
			(*expected.find(head->id))++;
		}

		for (int i = 0; i < all.getSize(); i++) {
			Commit* cur = all.get(i);
			int shouldBe = *expected.find(cur->id);
			if (cur->refCount != shouldBe) {
				problem = "dag-refcount: c" + std::to_string(cur->id) + ", count " + std::to_string(cur->refCount) + " but child commits plus heads is " + std::to_string(shouldBe);
				return false;
			}
		}
		return true;
	}
};