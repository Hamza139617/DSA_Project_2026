#include "Document.h"
#include "AllocTracker.h"
#include <cassert>
#include <sstream>
#include <iostream>

static void reset() { resetLineIds(); resetCommandTick(); }
static bool lessInt(const int& a, const int& b) { return a < b; }

static void foundationsTest() {
    DynArray<int> a;
    for (int i = 0; i < 100; i++) a.push(i);
    assert(a.getSize() == 100 && a.getCap() == 128);
    DynArray<int> copy(a);
    copy.get(0) = 99;
    assert(a.get(0) == 0);
    RingQueue<int> q;
    for (int i = 0; i < 4; i++) q.push(i);
    assert(q.pop() == 0 && q.pop() == 1);
    for (int i = 4; i < 12; i++) q.push(i);
    for (int i = 2; i < 12; i++) assert(q.pop() == i);
    Stack<int> s;
    s.push(7); s.push(8);
    assert(s.pop() == 8 && s.pop() == 7);
    HashMap<unsigned long long, int> map(hashId);
    for (unsigned long long i = 1; i <= 7; i++) map.insert(i, static_cast<int>(i));
    assert(map.getBucketCount() == 16 && *map.find(4) == 4);
    assert(map.remove(4) && !map.contains(4));
    MinHeap<int> h(3, lessInt);
    h.offer(3); h.offer(9); h.offer(1); h.offer(10); h.offer(8);
    assert(h.popMin() == 8 && h.popMin() == 9 && h.popMin() == 10);
    int values[] = { 4, 2, 5, 1, 3 };
    stableSort(values, 5, lessInt);
    for (int i = 0; i < 5; i++) assert(values[i] == i + 1);
}

static void verify(Document& a, Document* b, CommitStore& store) {
    std::string problem;
    if (!a.checkInvariants(problem)) { std::cerr << problem << '\n'; assert(false); }
    DynArray<Commit*> heads;
    heads.push(a.getHead());
    if (b != nullptr) {
        if (!b->checkInvariants(problem)) { std::cerr << problem << '\n'; assert(false); }
        heads.push(b->getHead());
    }
    if (!store.checkInvariants(heads, problem)) { std::cerr << problem << '\n'; assert(false); }
}

static void editingTest() {
    reset(); CommitStore store; std::ostringstream out;
    advanceCommandTick(); Document doc("notes.txt", 1, store);
    assert(doc.getHead()->id == 1 && doc.getLastModified() == 1);
    assert(doc.add("alice", "A", out));
    assert(doc.add("bob", "C", out));
    assert(doc.insert("alice", 2, "B", out));
    assert(doc.getText().select(2)->lineId == 3);
    assert(doc.getText().authorsText() == "alice 2 lines\nbob 1 line\n");
    assert(doc.getText().getTree().rank(doc.getText().select(3)) == 3);
    advanceCommandTick(); assert(doc.save(out));
    assert(doc.getHead()->bloom.mightContain("a"));
    DocText before(doc.getText());
    assert(doc.edit("carol", 2, "new word", out));
    assert(doc.deleteLine("bob", 1, out));
    assert(doc.insert("alice", 1, "top", out));
    assert(doc.discard(out) && doc.getText().sameAs(before));
    assert(!doc.insert("bob", 8, "bad", out));
    assert(!doc.edit("bob-1", 1, "bad", out));
    assert(!doc.add("alice", std::string(201, 'a'), out));
    assert(doc.getText().sameAs(before));
    assert(doc.save(out));
    assert(store.getCount() == 2);
    assert(doc.view(1, out));
    verify(doc, nullptr, store);
}

static void cleanMergeTest() {
    reset(); CommitStore store; std::ostringstream out; std::istringstream input;
    Document a("recipes.txt", 1, store);
    a.add("alice", "Pancakes need eggs and flour.", out);
    a.add("bob", "Serve with honey.", out);
    a.add("alice", "Cook five minutes per side.", out);
    a.save(out);
    Document* b = a.fork("vegan.txt", 2, out);
    assert(b && b->getHead() == a.getHead());
    assert(b->getText().select(1) != a.getText().select(1));
    b->edit("carol", 2, "Serve with maple syrup.", out);
    b->add("carol", "Top with berries.", out); b->save(out);
    a.add("alice", "Best served warm.", out); a.save(out);
    assert(a.merge(*b, input, out));
    assert(a.getHead()->id == 5 && a.getHead()->depth == 3);
    assert(a.getText().select(4)->text == "Top with berries.");
    assert(a.getHead()->bloom.mightContain("honey") && a.getHead()->bloom.mightContain("maple"));
    assert(b->merge(a, input, out));
    assert(b->getText().select(4)->text == "Best served warm.");
    assert(out.str().find("1 applied, 2 skipped, 0 kept, 0 noted") != std::string::npos);
    assert(b->merge(a, input, out));
    verify(a, b, store);
    delete b;
    verify(a, nullptr, store);
}

static void historyTest() {
    reset(); CommitStore store; std::ostringstream out;
    Document* a = new Document("a", 1, store);
    a->add("alice", "A", out);
    assert(a->fork("dirty", 2, out) == nullptr);
    a->save(out);
    Document* b = a->fork("b", 2, out);
    assert(b != nullptr && a->getHead()->refCount == 2);
    a->add("alice", "A2", out); a->save(out);
    b->add("bob", "B2", out); b->save(out);
    assert(a->common(*b, out));
    assert(out.str().find("common ancestor: c2 (depth 1)\na is 1 commit ahead (c3)\nb is 1 commit ahead (c4)\n") != std::string::npos);
    assert(!a->view(b->getHead()->id, out));
    std::istringstream input;
    assert(!a->merge(*a, input, out));
    b->setBinned(true); assert(!a->merge(*b, input, out)); b->setBinned(false);
    b->add("bob", "dirty", out); assert(!a->merge(*b, input, out)); b->discard(out);
    {
        Document unrelated("other", 3, store);
        assert(!a->common(unrelated, out));
        assert(!a->merge(unrelated, input, out));
    }
    verify(*a, b, store);
    delete a; delete b;
    assert(store.getCount() == 0);
}

static void conflictTest(bool take) {
    reset(); CommitStore store; std::ostringstream out;
    Document a("a.txt", 1, store);
    a.add("alice", "A", out); a.add("alice", "B", out); a.add("alice", "C", out); a.save(out);
    Document* b = a.fork("b.txt", 2, out);
    b->edit("bob", 2, "B1", out); b->edit("bob", 2, "B2", out); b->insert("bob", 3, "D", out); b->save(out);
    a.deleteLine("alice", 2, out); a.save(out);
    std::istringstream input(take ? "invalid\ntake\n" : "keep\n");
    assert(a.merge(*b, input, out, true));
    if (take) {
        assert(a.getLineCount() == 4 && a.getText().select(2)->text == "B2");
        assert(a.getText().select(3)->text == "D");
    }
    else {
        assert(a.getLineCount() == 3 && a.getText().select(3)->text == "D");
        assert(out.str().find("note: L4 appended at the end because its anchor L2 no longer exists") != std::string::npos);
    }
    verify(a, b, store); delete b;
}

static void abortTest() {
    reset(); CommitStore store; std::ostringstream out;
    Document a("a", 1, store);
    a.add("a", "A", out); a.add("a", "B", out); a.save(out);
    Document* b = a.fork("b", 2, out);
    b->edit("b", 1, "incoming", out); b->deleteLine("b", 2, out); b->save(out);
    a.edit("a", 1, "current", out); a.edit("a", 2, "current B", out); a.save(out);
    DocText before(a.getText()); Commit* head = a.getHead(); int count = store.getCount();
    std::istringstream input("take\n");
    assert(!a.merge(*b, input, out));
    assert(a.getHead() == head && a.getText().sameAs(before) && store.getCount() == count);
    std::istringstream answer("take\nkeep\n");
    assert(a.merge(*b, answer, out));
    assert(a.getText().select(1)->text == "incoming" && a.getText().select(2)->text == "current B");
    verify(a, b, store); delete b;
}

class RejectHook : public DocumentHooks {
public:
    bool reject = false;
    int calls = 0;
    bool validateSave(const Document&, const DocText&, const RingQueue<Operation>&, std::string& cycle) override {
        cycle = "a -> b -> a";
        return !reject;
    }
    void saved(const Document&, const RingQueue<Operation>&) override { ++calls; }
};

static void hookTest() {
    reset(); CommitStore store; std::ostringstream out; RejectHook hooks;
    Document a("a", 1, store, &hooks);
    a.add("alice", "text", out);
    hooks.reject = true;
    assert(!a.save(out) && a.stagedCount() == 1 && a.getHead()->id == 1 && hooks.calls == 0);
    hooks.reject = false;
    assert(a.save(out) && hooks.calls == 1);
    Document* b = a.fork("b", 2, out);
    b->add("bob", "more", out); b->save(out);
    hooks.reject = true;
    std::istringstream input;
    assert(!a.merge(*b, input, out) && a.getLineCount() == 1 && hooks.calls == 2);
    verify(a, b, store); delete b;
}

static void randomizedAVLTest() {
    reset(); CommitStore store; std::ostringstream out; Document a("random", 1, store);
    unsigned int state = 42;
    DynArray<unsigned long long> expected;
    for (int i = 0; i < 5000; i++) {
        state = (state * 1103515245u + 12345u) & 0x7fffffffu;
        int n = a.getLineCount();
        if (n == 0 || (state % 3 != 0 && n < 100)) {
            int pos = static_cast<int>(state % (n + 1)) + 1;
            assert(a.insert("alice", pos, "x", out));
            expected.push(a.getText().select(pos)->lineId);
            for (int j = n; j > pos - 1; j--) swapValues(expected.get(j), expected.get(j - 1));
        }
        else {
            int pos = static_cast<int>(state % n) + 1;
            assert(a.deleteLine("alice", pos, out));
            expected.removeAt(pos - 1);
        }
        std::string problem;
        assert(a.getText().checkInvariants("random", problem));
        assert(a.getLineCount() == expected.getSize());
        for (int j = 0; j < expected.getSize(); j++) {
            AVLNode* node = a.getText().select(j + 1);
            assert(node->lineId == expected.get(j));
            assert(a.getText().getTree().rank(node) == j + 1);
        }
        if (i % 50 == 0) assert(a.save(out));
    }
    verify(a, nullptr, store);
}

static void limitTest() {
    reset(); CommitStore store; std::ostringstream out; Document a("full", 1, store);
    a.add("a", "start", out); a.save(out);
    Document* b = a.fork("branch", 2, out);
    for (int i = 1; i < MAX_LINES; i++) assert(a.add("a", "x", out));
    assert(!a.add("a", "overflow", out));
    a.save(out); b->add("b", "extra", out); b->save(out);
    assert(b->getText().select(2)->lineId == 5001);
    Commit* head = a.getHead(); std::istringstream input;
    assert(!a.merge(*b, input, out));
    assert(a.getHead() == head && a.getLineCount() == MAX_LINES);
    verify(a, b, store); delete b;
}

int main() {
    foundationsTest(); editingTest(); cleanMergeTest(); historyTest(); conflictTest(true); conflictTest(false);
    abortTest(); hookTest(); randomizedAVLTest(); limitTest();
    std::cout << "All document and history tests passed.\n";
    return printAllocReport();
}
