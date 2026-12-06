#include "Integration.h"
#include "InvariantChecker.h"
#include "Fuzzer.h"
#include "AllocTracker.h"
#include <cassert>
#include <sstream>

class RejectingGraph : public GraphIntegration {
public:
    bool reject = false;
    int saves = 0;
    bool validateSave(const Document&, const DocText&, const RingQueue<Operation>&,
        std::string& cycle) override {
        cycle = "a.txt -> a.txt"; return !reject;
    }
    void saved(const Document&, const RingQueue<Operation>&) override { ++saves; }
    int linksOut(const Document&) const override { return 0; }
    int backlinks(const Document&) const override { return 0; }
    void printLines(const Document&, const DocText& doc, std::ostream& out) const override { out << doc.linesText(); }
    bool checkInvariants(std::string&) const override { return true; }
    void created(const Document&) override {}
    void forked(const Document&) override {}
    void binned(const Document&) override {}
    void restored(const Document&) override {}
};

static void integrationTest() {
    CommitStore history;
    Blocklist blocks;
    BPlusSearchIndex<3> index;
    RejectingGraph graphs;
    Integration hooks(blocks, index, &graphs);
    DynArray<Document*> docs;
    std::ostringstream out;
    std::string problem;
    Document a("a.txt", 1, history, 17, &hooks);
    docs.push(&a);
    assert(a.getHead()->tick == 17 && a.getLastModified() == 17);
    blocks.block("spam");
    assert(a.add("alice", "maple SPAM", out));
    assert(out.str().find("contains blocked word \"spam\"") != std::string::npos);
    assert(!index.lookup("maple"));
    assert(checkPaperTrailCore(docs, history, index, blocks, problem));
    graphs.reject = true;
    assert(!a.save(out) && a.stagedCount() == 1 && !index.lookup("maple"));
    graphs.reject = false;
    assert(a.save(out) && graphs.saves == 1 && index.lookup("maple"));
    assert(checkPaperTrailCore(docs, history, index, blocks, problem));
    Document* b = a.fork("b.txt", 2, out);
    assert(b);
    docs.push(b);
    assert(!checkPaperTrailCore(docs, history, index, blocks, problem));
    hooks.indexFork(*b);
    assert(index.lookup("maple")->getSize() == 2);
    assert(b->edit("bob", 1, "mint", out) && b->save(out));
    assert(index.lookup("maple")->getSize() == 1 && index.lookup("mint"));
    std::istringstream answers("take\n");
    assert(a.merge(*b, answers, out));
    assert(!index.lookup("maple") && index.lookup("mint")->getSize() == 2);
    assert(checkPaperTrailCore(docs, history, index, blocks, problem));
    assert(a.edit("alice", 1, "target text", out) && a.save(out));
    assert(b->edit("bob", 1, "incoming text", out) && b->save(out));
    FuzzRandom conflictRandom(42);
    std::ostringstream conflictLog;
    FuzzAnswers conflictBuffer(conflictRandom, conflictLog);
    std::istream conflictAnswers(&conflictBuffer);
    graphs.reject = true;
    Commit* oldHead = a.getHead();
    assert(!a.merge(*b, conflictAnswers, out) && a.getHead() == oldHead);
    assert(conflictLog.str() == "keep\n" || conflictLog.str() == "take\n");
    assert(checkPaperTrailCore(docs, history, index, blocks, problem));
    graphs.reject = false;
    std::istringstream take("take\n");
    assert(a.merge(*b, take, out));
    assert(a.getText().select(1)->text == "incoming text");
    assert(checkPaperTrailCore(docs, history, index, blocks, problem));
    b->setBinned(true);
    hooks.documentBinned(*b);
    assert(checkPaperTrailCore(docs, history, index, blocks, problem));
    b->setBinned(false);
    hooks.documentRestored(*b);
    assert(checkPaperTrailCore(docs, history, index, blocks, problem));
    hooks.purgeFile(b->getFileId());
    docs.removeAt(1);
    delete b;
    assert(checkPaperTrailCore(docs, history, index, blocks, problem));
    index.add("fake", SearchPosting{ 999, 888 });
    assert(!checkPaperTrailCore(docs, history, index, blocks, problem));
    index.purgeFile(999);
    assert(checkPaperTrailCore(docs, history, index, blocks, problem));
    assert(hooks.checkGraphs(problem));
    InvariantChecker checker;
    checker.start();
    assert(checker.afterCommand([&](std::string& p) { return checkPaperTrailCore(docs, history, index, blocks, p); }, out));
    assert(!checker.afterCommand([](std::string& p) { p = "test: forced failure"; return false; }, out));
    assert(out.str().find("INVARIANT FAILED: test: forced failure") != std::string::npos);
    assert(!checker.isEnabled());
}

class CoreHarness : public FuzzEngine {
    CommitStore history;
    Blocklist blocks;
    BPlusSearchIndex<3> index;
    Integration hooks;
    DynArray<Document*> docs;
    DynArray<std::string> folders;
    DynArray<std::string> locations;
    DynArray<bool> starred;
    DynArray<Document*> bin;
    std::string folder = "/";
    Document* current = nullptr;
    unsigned long long nextId = 1;
    bool spam = false;
    unsigned long long executed = 0;
    std::ostringstream sink;
    std::string path(int i) const { return locations.get(i) + (locations.get(i) == "/" ? "" : "/") + docs.get(i)->getName(); }
    int locate(const std::string& name) const {
        for (int i = 0; i < docs.getSize(); ++i)
            if (!docs.get(i)->isBinned() && (path(i) == name || (locations.get(i) == folder && docs.get(i)->getName() == name))) return i;
        return -1;
    }
    void addDoc(Document* doc, const std::string& where) { docs.push(doc); locations.push(where); starred.push(false); }
public:
    CoreHarness() : hooks(blocks, index) { resetCommandTick(); resetLineIds(); }
    ~CoreHarness() { for (int i = 0; i < docs.getSize(); ++i) delete docs.get(i); }
    bool fresh() const override { return executed == 0 && docs.getSize() == 0; }
    bool canEmbed(const std::string&) const override { return false; }
    bool canMerge(const FuzzFile&, const FuzzFile&) const override { return true; }
    void snapshot(FuzzState& state) const override {
        state.totalDocuments = docs.getSize(); state.binCount = bin.getSize();
        state.atRoot = folder == "/"; state.spamBlocked = spam;
        for (int i = 0; i < folders.getSize(); ++i) state.folders.push(folders.get(i));
        for (int i = 0; i < bin.getSize(); ++i) state.restorable.push(i + 1);
        for (int i = 0; i < docs.getSize(); ++i) {
            Document* doc = docs.get(i);
            if (doc->isBinned() || locations.get(i) != folder) continue;
            Commit* root = doc->getHead(); while (root->parent1) root = root->parent1;
            if (doc == current) state.currentFile = state.files.getSize();
            state.files.push(FuzzFile{ doc->getName(), path(i), doc->getLineCount(), doc->hasStagedChanges(), starred.get(i), root->id });
        }
    }
    bool check(std::string& problem) const override { return checkPaperTrailCore(docs, history, index, blocks, problem); }
    bool execute(const std::string& command, std::istream& answers) override {
        ++executed;
        advanceCommandTick();
        sink.str(""); sink.clear();
        std::istringstream input(command);
        std::string word, name; input >> word;
        if (word == "new") { input >> name; addDoc(new Document(name, nextId++, history, now(), &hooks), folder); }
        else if (word == "mkdir") { input >> name; folders.push("/" + name); }
        else if (word == "cd") { input >> folder; current = nullptr; }
        else if (word == "open" || word == "star" || word == "unstar" || word == "rm") {
            input >> name; int i = locate(name); if (i < 0) return false;
            if (word == "open") current = docs.get(i);
            else if (word == "star" || word == "unstar") starred.get(i) = word == "star";
            else { Document* doc = docs.get(i); if (doc->hasStagedChanges()) return false; doc->setBinned(true); if (doc == current) current = nullptr; bin.push(doc); }
        }
        else if (word == "restore") { int n; input >> n; if (n < 1 || n > bin.getSize()) return false; bin.get(n - 1)->setBinned(false); bin.removeAt(n - 1); }
        else if (word == "emptybin") {
            for (int i = docs.getSize() - 1; i >= 0; --i) if (docs.get(i)->isBinned()) {
                hooks.purgeFile(docs.get(i)->getFileId()); delete docs.get(i); docs.removeAt(i); locations.removeAt(i); starred.removeAt(i);
            }
            bin = DynArray<Document*>();
        }
        else if (word == "block" || word == "unblock") { input >> name; spam = word == "block"; if (spam) blocks.block(name); else blocks.unblock(name); }
        else if (word == "fork") { std::string newName; input >> name >> newName; int i = locate(name); if (i < 0) return false; Document* doc = docs.get(i)->fork(newName, nextId++, sink); if (!doc) return false; std::string where = locations.get(i); addDoc(doc, where); hooks.indexFork(*doc); }
        else if (word == "merge") { std::string into, target; input >> name >> into >> target; int a = locate(name), b = locate(target); if (a < 0 || b < 0) return false; if (!docs.get(b)->merge(*docs.get(a), answers, sink)) return false; }
        else if (word == "save") { if (!current || !current->save(sink)) return false; }
        else if (word == "discard") { if (!current || !current->discard(sink)) return false; }
        else if (word == "as") {
            if (!current) return false;
            std::string author, op, text; int n = 0; input >> author >> op;
            if (op != "add") input >> n;
            if (op != "delete") { input >> std::ws; std::getline(input, text); text = text.substr(1, text.size() - 2); }
            if (op == "add") return current->add(author, text, sink);
            if (op == "insert") return current->insert(author, n, text, sink);
            if (op == "edit") return current->edit(author, n, text, sink);
            if (op == "delete") return current->deleteLine(author, n, sink);
            return false;
        }
        else return false;
        return true;
    }
    std::string fingerprint() const {
        std::string result = std::to_string(now()) + ":" + std::to_string(history.getCount()) + ":" + std::to_string(nextId) + ":" + folder + ":" + std::to_string(spam);
        for (int i = 0; i < docs.getSize(); ++i) result += "\n" + path(i) + ":" + std::to_string(docs.get(i)->getFileId()) + ":" + std::to_string(docs.get(i)->getHead()->id) + ":" + std::to_string(docs.get(i)->isBinned()) + ":" + std::to_string(starred.get(i)) + ":" + std::to_string(docs.get(i)->stagedCount()) + "\n" + docs.get(i)->getText().linesText();
        return result;
    }
};

int main() {
    {
        integrationTest();
        FuzzRandom rng(42);
        assert(rng.next() == 1250496027u);
        assert(rng.next() == 1116302264u);
        std::ostringstream answerLog;
        FuzzAnswers buffer(rng, answerLog);
        std::istream answerStream(&buffer);
        std::string answer;
        std::getline(answerStream, answer);
        assert(answer == "keep" || answer == "take");
        assert(answerLog.str() == answer + "\n");
        std::string expected;
        {
            CoreHarness engine;
            assert(runSeededFuzzer(engine, 42, 5000));
            expected = engine.fingerprint();
        }
        {
            CoreHarness replay;
            std::ifstream script("fuzz_42.txt");
            std::string command, problem;
            int count = 0;
            while (std::getline(script, command)) {
                assert(replay.execute(command, script));
                assert(replay.check(problem)); ++count;
            }
            assert(count == 5000 && replay.fingerprint() == expected);
            std::cout << "Replay matches final state after " << count << " commands\n";
        }
        std::cout << "Core integration tests passed\n";
    }
    return printAllocReport();
}
