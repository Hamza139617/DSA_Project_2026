#pragma once
#include <string>
#include "Foundations.h"
#include "Operation.h"
#include "DocText.h"
#include "BloomFilter.h"
#include "Tokenizer.h"

struct Commit { // basically represents the basic structure of a commit
    unsigned long long id;
    Commit* parent1;
    Commit* parent2;
    int tick, depth;
    RingQueue<Operation> ops;
    BloomFilter bloom;
    int refCount;
    unsigned long long stampOne, stampTwo;

    Commit() : id(0), parent1(nullptr), parent2(nullptr), tick(0), depth(0),
        refCount(0), stampOne(0), stampTwo(0) {
    }
};

inline bool newestFirst(Commit* const& a, Commit* const& b) {// refers to the first commit
    if (a->depth != b->depth) return a->depth > b->depth;
    return a->id < b->id;
}

inline std::string authorsOfCommit(const Commit* commit) {
    HashMap<std::string, bool> seen(hashString);// for getig the author of a specific commit
    std::string out;
    for (int i = 0; i < commit->ops.getSize(); i++) {
        const Operation& op = commit->ops.get(i);
        if (op.type == OP_DELETE || seen.contains(op.newAuthor)) continue;
        seen.insert(op.newAuthor, true);
        if (!out.empty()) out += ", ";
        out += op.newAuthor;
    }
    return out;
}

inline std::string commitLine(const Commit* commit) { // shares data of a specific commit
    std::string line = "c" + std::to_string(commit->id) + " t=" + std::to_string(commit->tick) + " depth " + std::to_string(commit->depth);
    if (commit->parent1 == nullptr) return line + " root";
    line += " ops " + std::to_string(commit->ops.getSize());
    if (commit->parent2 != nullptr) line += " merges c" + std::to_string(commit->parent2->id);
    std::string who = authorsOfCommit(commit);
    if (!who.empty()) line += " authors " + who;
    return line;
}

inline std::string commitLogText(const Commit* head) { // presents the commit log text
    std::string out;
    for (const Commit* cur = head; cur != nullptr; cur = cur->parent1) out += commitLine(cur) + "\n";
    return out;
}

inline bool isOnFirstParentChain(const Commit* head, const Commit* target) { // checks if a specific commit is on the parent chain or on another chain
    for (const Commit* cur = head; cur != nullptr; cur = cur->parent1)
        if (cur == target) return true;
    return false;
}

inline void replayChain(const Commit* target, DocText& result) {
    Stack<const Commit*> pending;
    for (const Commit* cur = target; cur != nullptr; cur = cur->parent1) pending.push(cur);
    while (!pending.empty()) {
        const Commit* cur = pending.pop();
        for (int i = 0; i < cur->ops.getSize(); i++)
            if (!result.applyOp(cur->ops.get(i))) throw "Invalid commit replay";
    }
}

class CommitStore { // represents a hashmaps of commits
private:
    HashMap<unsigned long long, Commit*> commits;
    unsigned long long nextId, stampCounter;
    CommitStore(const CommitStore&) = delete;
    CommitStore& operator=(const CommitStore&) = delete;

    static unsigned long long& stampField(Commit* commit, bool first) {  
        return first ? commit->stampOne : commit->stampTwo;
    }
    void collectAncestors(Commit* start, unsigned long long stamp, bool first, DynArray<Commit*>& visited) {
        if (start == nullptr) return; // for collecting the ancestor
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
    CommitStore() : commits(hashId), nextId(1), stampCounter(0) {}
    ~CommitStore() { // for initialziing the commit
        DynArray<Commit*> left;
        commits.collectValues(left);
        for (int i = 0; i < left.getSize(); i++) delete left.get(i);
    }
    Commit* createRoot(int tick) {
        Commit* commit = new Commit();
        commit->id = nextId++;
        commit->tick = tick;
        commits.insert(commit->id, commit);
        return commit;
    }
    Commit* createCommit(Commit* parent1, Commit* parent2, int tick, const RingQueue<Operation>& ops) { // for creating the commit
        Commit* commit = new Commit();
        commit->parent1 = parent1;
        commit->parent2 = parent2;
        commit->tick = tick;
        commit->ops = ops;
        commit->depth = parent1->depth + 1;
        if (parent2 != nullptr && parent2->depth >= commit->depth) commit->depth = parent2->depth + 1;
        commit->bloom = parent1->bloom;
        if (parent2 != nullptr && !commit->bloom.unionWith(parent2->bloom)) {
            delete commit;
            throw "Incompatible commit Bloom filters";
        }
        for (int i = 0; i < ops.getSize(); i++) {
            const Operation& op = ops.get(i);
            if (op.type == OP_DELETE) continue;
            DynArray<std::string> tokens = tokenize(op.newText);
            for (int j = 0; j < tokens.getSize(); j++) commit->bloom.add(tokens.get(j));
        }
        commit->id = nextId++;
        commits.insert(commit->id, commit);
        parent1->refCount++;
        if (parent2 != nullptr) parent2->refCount++;
        return commit;
    }
    void retain(Commit* commit) { if (commit != nullptr) commit->refCount++; }
    void release(Commit* commit) { // for releasing a commit
        if (commit == nullptr) return;
        Stack<Commit*> pending;
        pending.push(commit);
        while (!pending.empty()) {
            Commit* cur = pending.pop();
            if (--cur->refCount > 0) continue;
            if (cur->parent1 != nullptr) pending.push(cur->parent1);
            if (cur->parent2 != nullptr) pending.push(cur->parent2);
            commits.remove(cur->id);
            delete cur;
        }
    }
    Commit* find(unsigned long long id) const {
        Commit* const* found = commits.find(id);
        return found == nullptr ? nullptr : *found;
    }
    int getCount() const { return commits.getSize(); }
    bool isAncestor(Commit* ancestor, Commit* descendant) {
        if (ancestor == nullptr || descendant == nullptr) return false;
        DynArray<Commit*> visited;
        unsigned long long stamp = ++stampCounter;
        collectAncestors(descendant, stamp, true, visited);
        return ancestor->stampOne == stamp;
    }
    Commit* findCommon(Commit* a, Commit* b, DynArray<Commit*>& aheadOfA, DynArray<Commit*>& aheadOfB) { // for finding the similarities between commits
        aheadOfA = DynArray<Commit*>();
        aheadOfB = DynArray<Commit*>();
        DynArray<Commit*> visitedA, visitedB;
        unsigned long long stampA = ++stampCounter;
        unsigned long long stampB = ++stampCounter;
        collectAncestors(a, stampA, true, visitedA);
        collectAncestors(b, stampB, false, visitedB);
        Commit* best = nullptr;
        for (int i = 0; i < visitedA.getSize(); i++) {
            Commit* cur = visitedA.get(i);
            if (cur->stampTwo != stampB) { aheadOfA.push(cur); continue; }
            if (best == nullptr || cur->depth > best->depth || (cur->depth == best->depth && cur->id < best->id)) best = cur;
        }
        for (int i = 0; i < visitedB.getSize(); i++) {
            Commit* cur = visitedB.get(i);
            if (cur->stampOne != stampA) aheadOfB.push(cur);
        }
        return best;
    }
    bool checkInvariants(const DynArray<Commit*>& heads, std::string& problem) const { // checking if a specifc commit is ok or not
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
                if (find(parent->id) != parent || parent->id >= cur->id) {
                    problem = "dag-parent: " + name + " has an invalid parent";
                    return false;
                }
                (*expected.find(parent->id))++;
                if (parent->depth > deepest) deepest = parent->depth;
            }
            if (cur->depth != deepest + 1) {
                problem = "dag-depth: " + name + ", incorrect depth";
                return false;
            }
        }
        for (int i = 0; i < heads.getSize(); i++) {
            Commit* head = heads.get(i);
            if (head == nullptr || find(head->id) != head) {
                problem = "dag-head: a document head is not stored";
                return false;
            }
            (*expected.find(head->id))++;
        }
        for (int i = 0; i < all.getSize(); i++) {
            Commit* cur = all.get(i);
            if (cur->refCount != *expected.find(cur->id) || cur->refCount <= 0) {
                problem = "dag-refcount: c" + std::to_string(cur->id) + ", incorrect reference count";
                return false;
            }
        }
        return true;
    }
};
