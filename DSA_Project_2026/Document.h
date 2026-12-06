#pragma once
#include <iostream>
#include <string>
#include "Commit.h"
#include "Clock.h"

class Document; // basic structure of the document

struct ProjectedDocument {
    unsigned long long fileId;
    std::string finalPath;
    const Document* savedTextSource;
};

class DocumentHooks { // a kind of version of the document
public:
    virtual ~DocumentHooks() {}

    virtual bool validateSave(const Document&, const DocText&,
        const RingQueue<Operation>&, std::string&) {
        return true;
    }

    virtual bool validateFork(const ProjectedDocument&, std::string& cycle) {
        cycle.clear();
        return true;
    }

    virtual bool validateRestore(const DynArray<ProjectedDocument>&, std::string& cycle) {
        cycle.clear();
        return true;
    }

    virtual void documentCreated(const Document&) {}
    virtual void indexFork(const Document&) {}
    virtual void documentBinned(const Document&) {}
    virtual void documentRestored(const Document&) {}
    virtual void purgeFile(unsigned long long) {}

    virtual bool canEmbed(const Document&, const std::string&,
        std::string& cycle) const {
        cycle.clear();
        return false;
    }

    virtual void saved(const Document&, const RingQueue<Operation>&) {}
    virtual void warnLine(const Document&, int, const std::string&, std::ostream&) {}
    virtual int linksOut(const Document&) const { return 0; }
    virtual int backlinks(const Document&) const { return 0; }
    virtual int blockedLines(const Document&) const { return 0; }

    virtual void printLines(const Document&, const DocText& text, std::ostream& out) const {
        out << text.linesText();
    }
};

class Document { // represents the overall document
private:
    std::string name;
    unsigned long long fileId;
    CommitStore& store;
    Commit* head;
    DocText* text;
    RingQueue<Operation> stagingQueue; // a circular queue
    int lastModified;
    bool binned;
    DocumentHooks* hooks;

    Document(const Document&) = delete;
    Document& operator=(const Document&) = delete;

    Document(const std::string& n, unsigned long long id, const Document& source)
        : name(n), fileId(id), store(source.store), head(source.head), // different kinds of constructors
        text(new DocText(*source.text)), lastModified(now()), binned(false),
        hooks(source.hooks) {
        store.retain(head);
    }

    static unsigned long long idOf(const AVLNode* line) { // for identifying the id
        return line == nullptr ? 0 : line->lineId;
    }

    static unsigned long long previousId(const DocText& doc, const AVLNode* line) { // for identifying the previous id
        return idOf(doc.select(doc.getTree().rank(line) - 1));
    }

    static bool fail(std::ostream& out, const std::string& reason) { // also help in debugging
        out << "error: " << reason << '\n';
        return false;
    }

    static bool validEmbedTarget(const std::string& target) {
        if (target.empty()) return false;
        bool absolute = target[0] == '/';
        std::string part;
        for (std::size_t i = absolute ? 1 : 0; i <= target.size(); ++i) {
            if (i == target.size() || target[i] == '/') {
                if (!absolute && i != target.size()) return false;
                if (part.empty() || part.size() > 32 || part == "..")
                    return false;
                part.clear();
            }
            else {
                char c = target[i];
                bool letter = (c >= 'A' && c <= 'Z') ||
                    (c >= 'a' && c <= 'z');
                bool digit = c >= '0' && c <= '9';
                if (!letter && !digit && c != '.' && c != '_' && c != '-')
                    return false;
                part += c;
            }
        }
        return true;
    }

    bool validateAuthor(const std::string& author, std::ostream& out) const { // validationg the authro
        if (!isValidAuthor(author)) return fail(out, "invalid author \"" + author + "\"");
        return true;
    }

    bool validateText(const std::string& value, std::ostream& out) const { // validating the the text
        if (value.size() > MAX_TEXT_LENGTH) return fail(out, "line text is longer than 200 characters");
        return true;
    }

    bool checkLineNumber(int n, std::ostream& out) const { // validating the line number
        if (n >= 1 && n <= getLineCount()) return true;
        return fail(out, "line " + std::to_string(n) + " does not exist (the document has " +
            std::to_string(getLineCount()) + " lines)");
    }

    bool stage(const Operation& op, int number, std::ostream& out) { // like the github stage
        if (!text->applyOp(op)) return fail(out, "operation could not be applied");
        stagingQueue.push(op);
        out << "staged " << describeOp(op) << '\n';
        if (hooks != nullptr && op.type != OP_DELETE)
            hooks->warnLine(*this, number, op.newText, out);
        return true;
    }

    bool validateSavedChange(const DocText& candidate, const RingQueue<Operation>& ops,
        const std::string& action, std::ostream& out) const {
        if (hooks == nullptr) return true;
        std::string cycle;
        if (hooks->validateSave(*this, candidate, ops, cycle)) return true;
        out << "error: " << action << " rejected, it would create an embed cycle\n";
        out << "  " << cycle << '\n';
        return false;
    }

    void advanceHead(Commit* fresh) {
        store.retain(fresh);
        store.release(head);
        head = fresh;
        lastModified = now();
    }

    static void printAhead(const std::string& n, DynArray<Commit*>& commits, std::ostream& out) { // for showing the head commit
        stableSort(commits, newestFirst);
        int count = commits.getSize();
        out << n << " is " << count << (count == 1 ? " commit ahead" : " commits ahead");
        if (count > 0) {
            out << " (";
            for (int i = 0; i < count; i++) {
                if (i > 0) out << ", ";
                out << 'c' << commits.get(i)->id;
            }
            out << ')';
        }
        out << '\n';
    }

public:
    Document(const std::string& n, unsigned long long id,
        CommitStore& history, int tick,
        DocumentHooks* integration = nullptr)
        : name(n), fileId(id), store(history), head(nullptr),
        text(new DocText()), lastModified(tick),
        binned(false), hooks(integration) {
        head = store.createRoot(tick);
        store.retain(head);
    }

    Document(const std::string& n, unsigned long long id,
        CommitStore& history, DocumentHooks* integration = nullptr)
        : Document(n, id, history, now(), integration) {
    }

    ~Document() {
        store.release(head);
        delete text;
    }

    const std::string& getName() const { return name; }
    unsigned long long getFileId() const { return fileId; }
    Commit* getHead() const { return head; }
    int getLastModified() const { return lastModified; }
    int getLineCount() const { return text->getLineCount(); } // for getting the line count
    int sizeInBytes() const { return text->sizeInBytes(); }
    int stagedCount() const { return stagingQueue.getSize(); }
    bool hasStagedChanges() const { return !stagingQueue.empty(); }
    bool isBinned() const { return binned; }
    const DocText& getText() const { return *text; }
    const RingQueue<Operation>& getStaging() const { return stagingQueue; }

    void setName(const std::string& n) { name = n; }
    void setBinned(bool value) { binned = value; }
    void setHooks(DocumentHooks* integration) { hooks = integration; } // for seting the hooks

    bool add(const std::string& author, const std::string& value, std::ostream& out = std::cout) {
        return insert(author, getLineCount() + 1, value, out);
    }

    bool embed(const std::string& author, const std::string& target,
        std::ostream& out = std::cout) {
        if (!validateAuthor(author, out)) return false;
        if (binned) return fail(out, name + " is in the recycle bin");
        if (!validEmbedTarget(target))
            return fail(out, "invalid name \"" + target + "\"");

        std::string value = "{{embed:" + target + "}}";
        if (!validateText(value, out)) return false;
        if (getLineCount() >= MAX_LINES)
            return fail(out, "limit of 5000 lines per document reached");

        std::string cycle;
        if (target == name) {
            cycle = name + " -> " + name;
        }
        else if (hooks != nullptr && hooks->canEmbed(*this, target, cycle)) {
            return add(author, value, out);
        }

        if (cycle.empty()) return fail(out, "embed validation is not connected");
        out << "error: embed rejected, it would create a cycle\n";
        out << "  " << cycle << '\n';
        return false;
    }

    bool insert(const std::string& author, int n, const std::string& value,
        std::ostream& out = std::cout) {
        if (!validateAuthor(author, out) || !validateText(value, out)) return false;
        int count = getLineCount();
        if (n < 1 || n > count + 1)
            return fail(out, "cannot insert at line " + std::to_string(n) + " (the document has " +
                std::to_string(count) + " lines; use 1 to " + std::to_string(count + 1) + ")");
        if (count >= MAX_LINES) return fail(out, "limit of 5000 lines per document reached");
        unsigned long long anchor = idOf(text->select(n - 1));
        return stage(makeInsertOp(makeLineId(), anchor, value, author), n, out);
    }

    bool edit(const std::string& author, int n, const std::string& value,
        std::ostream& out = std::cout) {
        if (!validateAuthor(author, out) || !validateText(value, out) || !checkLineNumber(n, out)) return false;
        AVLNode* line = text->select(n);
        return stage(makeEditOp(line->lineId, line->text, value, line->author, author), n, out);
    }

    bool deleteLine(const std::string& author, int n, std::ostream& out = std::cout) {
        if (!validateAuthor(author, out) || !checkLineNumber(n, out)) return false;
        AVLNode* line = text->select(n);
        return stage(makeDeleteOp(line->lineId, idOf(text->select(n - 1)), line->text, line->author), n, out);
    }

    bool save(std::ostream& out = std::cout) { // for saving the document status
        int count = stagedCount();
        if (count == 0) {
            out << "nothing to save\n";
            return true;
        }
        if (!validateSavedChange(*text, stagingQueue, "save", out)) return false;
        Commit* fresh = store.createCommit(head, nullptr, now(), stagingQueue);
        advanceHead(fresh);
        stagingQueue = RingQueue<Operation>();
        if (hooks != nullptr) hooks->saved(*this, fresh->ops);
        out << "saved c" << head->id << " (" << count << (count == 1 ? " op)\n" : " ops)\n");
        return true;
    }

    bool discard(std::ostream& out = std::cout) {
        int count = stagedCount();
        if (count == 0) { // for discarding a specific status
            out << "nothing to discard\n";
            return true;
        }
        for (int i = count - 1; i >= 0; i--) {
            if (!text->applyOp(inverseOf(stagingQueue.get(i))))
                return fail(out, "staging history is inconsistent");
        }
        stagingQueue = RingQueue<Operation>();
        out << "discarded " << count << (count == 1 ? " staged op\n" : " staged ops\n");
        return true;
    }

    void show(std::ostream& out = std::cout) const { // for showing the status
        if (hooks != nullptr) hooks->printLines(*this, *text, out);
        else out << text->linesText();
        out << name << " | head c" << head->id << " | " << getLineCount()
            << " lines | staged " << stagedCount() << " | links out "
            << (hooks == nullptr ? 0 : hooks->linksOut(*this)) << " | backlinks "
            << (hooks == nullptr ? 0 : hooks->backlinks(*this)) << " | blocked "
            << (hooks == nullptr ? 0 : hooks->blockedLines(*this)) << '\n';
    }

    void authors(std::ostream& out = std::cout) const { out << text->authorsText(); } // for getting the author
    void log(std::ostream& out = std::cout) const { out << commitLogText(head); }

    void tac(std::ostream& out = std::cout) const {
        int i = getLineCount();
        for (AVLNode* line = text->lastLine(); line != nullptr; line = AVLTree::previous(line), i--) {
            out << i << " [" << line->author << "] " << line->text << '\n';
        }
    }

    bool view(unsigned long long commitId, std::ostream& out = std::cout) const { // for
        Commit* target = store.find(commitId);
        if (target == nullptr || !isOnFirstParentChain(head, target))
            return fail(out, "c" + std::to_string(commitId) + " is not in the first-parent history of " + name);
        DocText past;
        replayChain(target, past);
        out << "view c" << commitId << " (read-only, " << past.getLineCount() << " lines)\n";
        out << past.linesText();
        return true;
    }

    bool canFork(std::ostream& out = std::cout) const {
        if (binned) return fail(out, name + " is in the recycle bin");
        if (hasStagedChanges()) return fail(out, name + " has staged changes; save or discard first");
        return true;
    }

    Document* fork(const std::string& newName, unsigned long long newFileId,
        std::ostream& out = std::cout) const {
        if (!canFork(out)) return nullptr;
        return new Document(newName, newFileId, *this);
    }

    bool common(const Document& other, std::ostream& out = std::cout) const {
        DynArray<Commit*> aheadHere, aheadThere;
        Commit* lca = &store == &other.store
            ? store.findCommon(head, other.head, aheadHere, aheadThere) : nullptr;
        if (lca == nullptr) return fail(out, name + " and " + other.name + " share no common ancestor");
        out << "common ancestor: c" << lca->id << " (depth " << lca->depth << ")\n";
        printAhead(name, aheadHere, out);
        printAhead(other.name, aheadThere, out);
        return true;
    }

    void savedText(DocText& result) const {
        result = DocText();
        replayChain(head, result);
    }

    bool checkInvariants(std::string& problem) const { // for checking if a specific document is a valid document or not
        if (!text->checkInvariants(name, problem)) return false;
        if (getLineCount() > MAX_LINES) {
            problem = "line-limit: " + name;
            return false;
        }
        DocText saved;
        savedText(saved);
        for (AVLNode* line = saved.getTree().first(); line != nullptr; line = AVLTree::next(line)) {
            DynArray<std::string> tokens = tokenize(line->text);
            for (int i = 0; i < tokens.getSize(); i++) {
                if (!head->bloom.mightContain(tokens.get(i))) {
                    problem = "commit-bloom: " + name + ", missing token " + tokens.get(i);
                    return false;
                }
            }
        }
        for (int i = 0; i < stagedCount(); i++) {
            if (!saved.applyOp(stagingQueue.get(i))) {
                problem = "staging-replay: " + name;
                return false;
            }
        }
        if (!saved.sameAs(*text)) {
            problem = "staging-text: " + name + ", replay differs from working text";
            return false;
        }
        return true;
    }

    bool merge(const Document& incoming, std::istream& in = std::cin,
        std::ostream& out = std::cout, bool echoAnswers = false);
};

#include "DocumentMerge.h"
