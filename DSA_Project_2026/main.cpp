#include <iostream>
#include <string>
#include <sstream>
#include <fstream>
#include <limits>
#include "AllocTracker.h"
#include "Clock.h"
#include "CombinedGraph.h"
#include "Search.h"
#include "Similarity.h"
#include "FalsePositiveTest.h"
#include "InvariantChecker.h"
#include "Fuzzer.h"

static bool endOfCommand(std::istringstream& in) {
    in >> std::ws;
    return in.eof();
}

static bool readText(std::istringstream& in, std::string& text) {
    in >> std::ws;
    if (in.get() != '"') return false;
    text.clear();

    char character;
    while (in.get(character)) {
        if (character == '"') return true;
        if (character == '\\' && in.peek() == '"')
            in.get(character);
        text += character;
    }
    return false;
}

static bool readScriptName(std::istringstream& in, std::string& filename) {
    in >> std::ws;
    if (in.peek() != '"') return static_cast<bool>(in >> filename);
    in.get();
    return static_cast<bool>(std::getline(in, filename, '"')) && !in.eof();
}

static bool parseNumber(const std::string& token, unsigned long long limit,
                        unsigned long long& number) {
    if (token.empty()) return false;
    number = 0;
    for (char digit : token) {
        if (digit < '0' || digit > '9') return false;
        unsigned long long value = digit - '0';
        if (number > limit / 10 || (number == limit / 10 && value > limit % 10))
            return false;
        number = number * 10 + value;
    }
    return true;
}

static bool readInt(std::istringstream& in, int minimum, int& value) {
    std::string token;
    unsigned long long number;
    if (!(in >> token) || !parseNumber(token, std::numeric_limits<int>::max(), number))
        return false;
    value = static_cast<int>(number);
    return value >= minimum;
}

static void usage(const std::string& syntax) {
    std::cout << "error: usage: " << syntax << '\n';
}

enum class CommandResult { Continue, Exit, InvariantFailure, InputFailure };

class ConsoleFuzzEngine;

class Console {
private:
    friend class ConsoleFuzzEngine;
    Explorer explorer;
    Blocklist blocklist;
    SearchIndex index;
    CombinedGraph graphs;
    Integration hooks;
    InvariantChecker checker;
    DynArray<std::string> activeScripts;
    bool fuzzing = false;
    bool usedBlocklist = false;

    struct CheckState {
        Console& console;
        bool operator()(std::string& problem) const { return console.checkState(problem); }
    };

    bool checkState(std::string& problem) const {
        DynArray<Document*> documents;
        explorer.getAllDocuments(documents);
        return explorer.checkInvariants(problem) &&
            checkPaperTrailCore(documents, explorer.getCommitStore(), index, blocklist, problem) &&
            hooks.checkGraphs(problem);
    }

    CommandResult fuzzCommand(std::istringstream& in);

    Document* currentDocument() const {
        ExplorerNode* file = explorer.getCurrentFile();
        if (file != nullptr) return file->document;
        std::cout << "error: no document is open\n";
        return nullptr;
    }

    Document* findDocument(const std::string& path) const {
        ExplorerNode* file = explorer.resolvePath(path);
        if (file == nullptr) std::cout << "error: " << path << " does not exist\n";
        else if (file->isFolder) std::cout << "error: " << path << " is a folder, not a document\n";
        else return file->document;
        return nullptr;
    }

    void editDocument(std::istringstream& in) {
        std::string author, action, text, target;
        if (!(in >> author >> action)) {
            usage("as <author> <add|insert|edit|delete|embed> ...");
            return;
        }

        int number = 0;
        std::string syntax = "as <author> " + action;
        if (action == "embed") {
            if (!(in >> target) || !endOfCommand(in)) {
                usage(syntax + " <name>");
                return;
            }
        } else if (action == "delete") {
            if (!readInt(in, 1, number) || !endOfCommand(in)) {
                usage(syntax + " <n>");
                return;
            }
        } else if (action == "add" || action == "insert" || action == "edit") {
            if (action != "add") {
                syntax += " <n>";
                if (!readInt(in, 1, number)) {
                    usage(syntax + " \"text\"");
                    return;
                }
            }
            if (!readText(in, text)) {
                std::cout << "error: text must be inside double quotes\n";
                return;
            }
            if (!endOfCommand(in)) {
                usage(syntax + " \"text\"");
                return;
            }
        } else {
            usage("as <author> <add|insert|edit|delete|embed> ...");
            return;
        }

        Document* doc = currentDocument();
        if (doc == nullptr) return;
        if (action == "add") doc->add(author, text);
        else if (action == "insert") doc->insert(author, number, text);
        else if (action == "edit") doc->edit(author, number, text);
        else if (action == "delete") doc->deleteLine(author, number);
        else doc->embed(author, target);
    }

    void listFiles(std::istringstream& in) const {
        std::string field = "name";
        std::string order = "asc";
        if (!endOfCommand(in)) {
            in >> field;
            if (field == "asc" || field == "desc") {
                order = field;
                field = "name";
            } else if (!endOfCommand(in)) {
                in >> order;
            }
        }
        if ((field != "name" && field != "modified" && field != "size" && field != "ext") ||
            (order != "asc" && order != "desc") || !endOfCommand(in)) {
            usage("ls [name|modified|size|ext] [asc|desc]");
            return;
        }
        explorer.ls(field, order);
    }

    void historyCommand(const std::string& command, std::istringstream& in,
                        std::istream& answers, bool echoAnswers) {
        std::string first, second, into;
        if (command == "fork") {
            if (in >> first >> second && endOfCommand(in)) explorer.fork(first, second);
            else usage("fork <doc> <new-name>");
        } else if (command == "common") {
            if (!(in >> first >> second) || !endOfCommand(in)) {
                usage("common <doc1> <doc2>");
                return;
            }
            Document* doc = findDocument(first);
            if (doc == nullptr) return;
            Document* other = findDocument(second);
            if (other != nullptr) doc->common(*other);
        } else {
            if (!(in >> first >> into >> second) || into != "into" || !endOfCommand(in)) {
                usage("merge <incoming> into <current>");
                return;
            }
            Document* incoming = findDocument(first);
            if (incoming == nullptr) return;
            Document* target = findDocument(second);
            if (target != nullptr) target->merge(*incoming, answers, std::cout, echoAnswers);
        }
    }

    void documentCommand(const std::string& command, std::istringstream& in) {
        int distance = 0;
        unsigned long long commitId = 0;
        if (command == "related") {
            if (!readInt(in, 0, distance) || !endOfCommand(in)) {
                usage("related <h>");
                return;
            }
        } else if (command == "view") {
            std::string token;
            if (!(in >> token) || !endOfCommand(in)) {
                usage("view <commit>");
                return;
            }
            if (token[0] == 'c') token.erase(0, 1);
            if (!parseNumber(token, std::numeric_limits<unsigned long long>::max(), commitId) ||
                commitId == 0) {
                usage("view <commit>");
                return;
            }
        } else if (!endOfCommand(in)) {
            usage(command);
            return;
        }

        Document* doc = currentDocument();
        if (doc == nullptr) return;
        if (command == "save") doc->save();
        else if (command == "discard") doc->discard();
        else if (command == "show") doc->show();
        else if (command == "authors") doc->authors();
        else if (command == "log") doc->log();
        else if (command == "view") doc->view(commitId);
        else if (command == "backlinks") graphs.printBacklinks(*doc);
        else graphs.related(*doc, distance);
    }

    void similarityCommand(std::istringstream& in) {
        int count, threshold = 80;
        if (!readInt(in, 1, count) ||
            (!endOfCommand(in) && !readInt(in, 0, threshold)) ||
            threshold > 100 || !endOfCommand(in)) {
            usage("similar <k> [percent]");
            return;
        }
        similarDocuments(explorer, explorer.getCommitStore(), count, threshold);
    }

    void falsePositiveCommand(std::istringstream& in) {
        std::string mode;
        int slots, hashes, words;
        if (!(in >> mode) || (mode != "bloom" && mode != "counting") ||
            !readInt(in, 1, slots) || !readInt(in, 1, hashes) ||
            !readInt(in, 0, words) || !endOfCommand(in)) {
            usage("fptest <bloom|counting> <m> <k> <n>");
            return;
        }
        std::cout << falsePositiveTest(mode, slots, hashes, words);
    }

    CommandResult dispatch(const std::string& command, std::istringstream& in,
                           std::istream& answers, bool echoAnswers) {
        std::string arg;
        if (command == "exit" || command == "pwd" || command == "bin" ||
            command == "emptybin" || command == "blocked" || command == "broken" ||
            command == "orphans") {
            if (!endOfCommand(in)) usage(command);
            else if (command == "exit") return CommandResult::Exit;
            else if (command == "pwd") explorer.pwd();
            else if (command == "bin") explorer.bin();
            else if (command == "emptybin") explorer.emptybin();
            else if (command == "blocked") std::cout << blocklist.blockedText();
            else if (command == "broken") graphs.broken();
            else graphs.orphans();
        } else if (command == "new" || command == "mkdir" || command == "cd" ||
                   command == "open" || command == "star" || command == "unstar" ||
                   command == "props" || command == "rm" || command == "tac") {
            if (!(in >> arg) || !endOfCommand(in)) usage(command + (command == "cd" ? " <path>" : " <name>"));
            else if (command == "new") explorer.newDocument(arg, now());
            else if (command == "mkdir") explorer.mkdir(arg);
            else if (command == "cd") explorer.cd(arg);
            else if (command == "open") explorer.open(arg);
            else if (command == "star") explorer.star(arg);
            else if (command == "unstar") explorer.unstar(arg);
            else if (command == "props") explorer.props(arg);
            else if (command == "rm") explorer.rm(arg);
            else {
                Document* doc = findDocument(arg);
                if (doc != nullptr) doc->tac();
            }
        } else if (command == "restore") {
            int id;
            if (readInt(in, 1, id) && endOfCommand(in)) explorer.restore(id);
            else usage("restore <n>");
        } else if (command == "ls") listFiles(in);
        else if (command == "as") editDocument(in);
        else if (command == "fork" || command == "common" || command == "merge")
            historyCommand(command, in, answers, echoAnswers);
        else if (command == "save" || command == "discard" || command == "show" ||
                 command == "authors" || command == "log" || command == "view" ||
                 command == "backlinks" || command == "related")
            documentCommand(command, in);
        else if (command == "search") {
            if (in >> arg && endOfCommand(in)) searchDocuments(index, explorer, arg);
            else usage("search <word> or search <prefix>*");
        } else if (command == "block" || command == "unblock") {
            if (!(in >> arg) || !endOfCommand(in)) usage(command + " <word>");
            else {
                std::string result = command == "block" ? blocklist.block(arg) : blocklist.unblock(arg);
                if (result.compare(0, 7, "error: ") != 0) usedBlocklist = true;
                std::cout << result << '\n';
            }
        } else if (command == "similar") similarityCommand(in);
        else if (command == "fptest") falsePositiveCommand(in);
        else if (command == "run") {
            if (!readScriptName(in, arg) || arg.empty() || !endOfCommand(in)) usage("run <file>");
            else {
                CommandResult result = runFile(arg);
                if (result != CommandResult::InputFailure) return result;
            }
        } else {
            std::cout << "error: unknown command \"" << command << "\"\n";
        }
        return CommandResult::Continue;
    }

public:
    Console() : graphs(explorer), hooks(blocklist, &index, &graphs) {
        explorer.setDocumentHooks(&hooks);
    }

    ~Console() { explorer.setDocumentHooks(nullptr); }

    // Scripts and the fuzzer use the same command entry point.
    CommandResult execute(const std::string& line, std::istream& answers, bool echoAnswers = false) {
        std::istringstream in(line);
        std::string command;
        if (!(in >> command) || command[0] == '#') return CommandResult::Continue;
        if (now() == std::numeric_limits<int>::max()) {
            std::cout << "error: command tick limit reached\n";
            return CommandResult::InputFailure;
        }
        advanceCommandTick();
        CommandResult result = CommandResult::Continue;
        if (command == "fuzz") {
            result = fuzzCommand(in);
        } else if (command == "check") {
            std::string mode;
            if (in >> mode && endOfCommand(in)) {
                if (mode == "on") {
                    checker.start();
                    return result;
                }
                if (mode == "off") {
                    checker.stop();
                    return result;
                }
            }
            usage("check on|off");
        } else {
            result = dispatch(command, in, answers, echoAnswers);
        }
        if (result == CommandResult::InvariantFailure) return result;
        if (!fuzzing && !checker.afterCommand(CheckState{*this}))
            return CommandResult::InvariantFailure;
        return result;
    }

    CommandResult runFile(const std::string& filename) {
        for (int i = 0; i < activeScripts.getSize(); i++) {
            if (activeScripts.get(i) == filename) {
                std::cout << "error: script is already running: \"" << filename << "\"\n";
                return CommandResult::InputFailure;
            }
        }

        std::ifstream script(filename);
        if (!script) {
            std::cout << "error: cannot open script \"" << filename << "\"\n";
            return CommandResult::InputFailure;
        }

        activeScripts.push(filename);
        std::string line;
        CommandResult result = CommandResult::Continue;
        while (std::getline(script, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            std::string::size_type start = line.find_first_not_of(" \t\r\n\f\v");
            if (start == std::string::npos || line[start] == '#') continue;
            std::cout << explorer.breadcrumb() << " $ " << line << '\n';
            result = execute(line, script, true);
            if (result != CommandResult::Continue) break;
        }
        activeScripts.removeAt(activeScripts.getSize() - 1);
        if (script.bad() || (script.fail() && !script.eof())) {
            std::cout << "error: cannot read script \"" << filename << "\"\n";
            return CommandResult::InputFailure;
        }
        return result;
    }

    CommandResult runInteractive(std::istream& input) {
        std::string line;
        while (true) {
            std::cout << explorer.breadcrumb() << " $ " << std::flush;
            if (!std::getline(input, line)) return CommandResult::Continue;
            CommandResult result = execute(line, input);
            if (result != CommandResult::Continue) return result;
        }
    }

    void finish() { checker.stop(); }
};

class ConsoleFuzzEngine : public FuzzEngine {
private:
    Console& console;
    mutable bool invariantFailure = false;

    // Existing commands report rejections on the console. Capture them without parsing commands twice.
    struct CaptureOutput {
        std::ostringstream out;
        std::streambuf* previous;
        CaptureOutput() : previous(std::cout.rdbuf(out.rdbuf())) {}
        ~CaptureOutput() { std::cout.rdbuf(previous); }
    };

    void collectAncestors(const Commit* head, HashMap<unsigned long long, bool>& ids) const {
        Stack<const Commit*> pending;
        pending.push(head);
        while (!pending.empty()) {
            const Commit* commit = pending.pop();
            if (ids.contains(commit->id)) continue;
            ids.insert(commit->id, true);
            if (commit->parent1 != nullptr) pending.push(commit->parent1);
            if (commit->parent2 != nullptr) pending.push(commit->parent2);
        }
    }

public:
    explicit ConsoleFuzzEngine(Console& app) : console(app) {}

    bool failedInvariant() const { return invariantFailure; }

    bool fresh() const override {
        const Explorer& explorer = console.explorer;
        const ExplorerNode* root = explorer.findByPath("/");
        return root != nullptr && root->children.getSize() == 0 &&
            explorer.getCurrentDir() == root && explorer.getCurrentFile() == nullptr &&
            explorer.getNextFileId() == 1 && explorer.getNextBinId() == 1 &&
            explorer.getCommitStore().getCount() == 0 && lineIdCounter() == 1 &&
            !console.usedBlocklist &&
            console.blocklist.blockedText() == "exact lookups avoided so far: 0\n";
    }

    void snapshot(FuzzState& state) const override {
        state = FuzzState();
        const Explorer& explorer = console.explorer;
        DynArray<ExplorerNode*> live;
        explorer.getLiveFiles(live);
        for (int i = 0; i < live.getSize(); i++) {
            ExplorerNode* file = live.get(i);
            const Document& doc = *file->document;
            const Commit* root = doc.getHead();
            while (root->parent1 != nullptr) root = root->parent1;
            state.files.push(FuzzFile{file->name, explorer.getAbsolutePath(file),
                doc.getLineCount(), doc.hasStagedChanges(), file->starred, root->id});
            if (file == explorer.getCurrentFile()) {
                state.currentFile = i;
                std::string cycle;
                state.saveAllowed = !doc.hasStagedChanges() ||
                    console.graphs.validateSave(doc, doc.getText(), doc.getStaging(), cycle);
            }
        }

        ExplorerNode* root = explorer.findByPath("/");
        state.atRoot = explorer.getCurrentDir() == root;
        Stack<ExplorerNode*> pending;
        pending.push(root);
        while (!pending.empty()) {
            ExplorerNode* folder = pending.pop();
            if (folder != root) state.folders.push(explorer.getAbsolutePath(folder));
            for (int i = folder->children.getSize() - 1; i >= 0; i--) {
                ExplorerNode* child = folder->children.get(i);
                if (child->isFolder) pending.push(child);
            }
        }
        DynArray<Document*> all;
        explorer.getAllDocuments(all);
        state.totalDocuments = all.getSize();
        state.binCount = explorer.getRestorableBinIds(state.restorable);
        std::string blocked = "\n" + console.blocklist.blockedText();
        state.spamBlocked = blocked.find("\nspam\n") != std::string::npos;
    }

    bool canEmbed(const std::string& target) const override {
        ExplorerNode* file = console.explorer.getCurrentFile();
        if (file == nullptr || file->document->getLineCount() >= MAX_LINES) return false;
        std::string cycle;
        // All staged operations change only this source's outgoing edges.
        return console.graphs.canEmbed(*file->document, target, cycle);
    }

    bool canFork(const FuzzFile& file, const std::string& name) const override {
        const Explorer& explorer = console.explorer;
        ExplorerNode* source = explorer.findByPath(file.path);
        if (source == nullptr || source->isFolder || source->document->hasStagedChanges()) return false;
        std::string path = file.path.substr(0, file.path.rfind('/') + 1) + name;
        if (explorer.findByPath(path) != nullptr) return false;
        std::string cycle;
        return console.graphs.validateFork(ProjectedDocument{explorer.getNextFileId(),
            path, source->document}, cycle);
    }

    bool canMerge(const FuzzFile& incoming, const FuzzFile& target) const override {
        const Explorer& explorer = console.explorer;
        ExplorerNode* from = explorer.findByPath(incoming.path);
        ExplorerNode* into = explorer.findByPath(target.path);
        if (from == nullptr || into == nullptr || from == into || from->isFolder ||
            into->isFolder || incoming.rootCommit != target.rootCommit ||
            from->document->hasStagedChanges() || into->document->hasStagedChanges()) return false;

        const Document& doc = *into->document;
        HashMap<unsigned long long, bool> ancestors(hashId);
        collectAncestors(doc.getHead(), ancestors);
        if (!ancestors.contains(incoming.rootCommit)) return false;

        // Bound all possible keep/take outcomes without changing commit traversal stamps.
        int spareLines = MAX_LINES - doc.getLineCount();
        RingQueue<Operation> possibleEmbeds;
        for (const Commit* commit = from->document->getHead();
             commit != nullptr && !ancestors.contains(commit->id); commit = commit->parent1) {
            for (int i = 0; i < commit->ops.getSize(); i++) {
                const Operation& op = commit->ops.get(i);
                if (op.type == OP_DELETE) continue;
                if (spareLines-- == 0) return false;
                if (op.newText.find("{{embed:") != std::string::npos)
                    possibleEmbeds.push(makeInsertOp(0, 0, op.newText, op.newAuthor));
            }
        }
        if (possibleEmbeds.empty()) return true;
        std::string cycle;
        return console.graphs.validateSave(doc, doc.getText(), possibleEmbeds, cycle);
    }

    bool execute(const std::string& command, std::istream& answers) override {
        CommandResult result;
        std::string output;
        {
            CaptureOutput capture;
            result = console.execute(command, answers, true);
            output = capture.out.str();
        }
        std::istringstream lines(output);
        std::string line;
        while (std::getline(lines, line)) {
            if (line.compare(0, 7, "error: ") == 0 || line == "merge aborted, nothing changed") {
                std::cout << output;
                return false;
            }
        }
        if (result != CommandResult::Continue) std::cout << output;
        return result == CommandResult::Continue;
    }

    bool check(std::string& problem) const override {
        if (console.checkState(problem)) return true;
        invariantFailure = true;
        return false;
    }
};

CommandResult Console::fuzzCommand(std::istringstream& in) {
    std::string token;
    unsigned long long seed;
    int count;
    if (!(in >> token) || !parseNumber(token, std::numeric_limits<unsigned long long>::max(), seed) ||
        !readInt(in, 0, count) || count > std::numeric_limits<int>::max() - now() ||
        !endOfCommand(in)) {
        usage("fuzz <seed> <count>");
        return CommandResult::Continue;
    }
    ConsoleFuzzEngine engine(*this);
    fuzzing = true;
    runSeededFuzzer(engine, seed, count);
    fuzzing = false;
    if (engine.failedInvariant()) return CommandResult::InvariantFailure;
    return CommandResult::Continue;
}

int main(int argc, char* argv[]) {
    int status = 0;
    {
        if (argc > 2) {
            usage("papertrail [script.txt]");
            status = 1;
        } else {
            Console console;
            CommandResult result = argc == 2 ? console.runFile(argv[1]) : console.runInteractive(std::cin);
            console.finish();
            if (result == CommandResult::InvariantFailure || result == CommandResult::InputFailure)
                status = 1;
        }
    }
    int allocationStatus = printAllocReport();
    return allocationStatus != 0 ? allocationStatus : status;
}
