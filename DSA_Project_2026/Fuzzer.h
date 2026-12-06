#pragma once
#include <fstream>
#include <iostream>
#include <streambuf>
#include "Foundations.h"
#include "InvariantChecker.h"

class FuzzRandom {
    unsigned long long state;
public:
    explicit FuzzRandom(unsigned long long seed) : state(seed & 0x7fffffffULL) {}
    // initializes the random generator with a given seed
    unsigned int next() {
        state = (state * 1103515245ULL + 12345ULL) & 0x7fffffffULL;
        return static_cast<unsigned int>(state);
    }
    // selects a random number within the given range
    int choose(int n) { return static_cast<int>((next() >> 8) % static_cast<unsigned int>(n)); }
};

struct FuzzFile {
    std::string name;
    std::string path;
    int lines = 0;
    bool staged = false;
    bool starred = false;
    unsigned long long rootCommit = 0;
};

struct FuzzState {
    DynArray<FuzzFile> files;
    DynArray<std::string> folders;
    DynArray<int> restorable;
    int totalDocuments = 0;
    int currentFile = -1;
    int binCount = 0;
    bool atRoot = true;
    bool spamBlocked = false;
    bool saveAllowed = true;
};

class FuzzEngine {
public:
    virtual ~FuzzEngine() {}
    virtual bool fresh() const = 0;
    virtual void snapshot(FuzzState& state) const = 0;
    virtual bool canEmbed(const std::string& target) const = 0;
    virtual bool canMerge(const FuzzFile& incoming, const FuzzFile& target) const = 0;
    virtual bool canFork(const FuzzFile&, const std::string&) const { return true; }
    virtual bool execute(const std::string& command, std::istream& answers) = 0;
    virtual bool check(std::string& problem) const = 0;
};

class FuzzAnswers : public std::streambuf {
    FuzzRandom& random;
    std::ostream& script;
    char buffer[5];
protected:
    int_type underflow() override {// generates keep or take answer for merge conflicts
        if (gptr() && gptr() < egptr()) return traits_type::to_int_type(*gptr());
        const char* answer = random.choose(2) == 0 ? "keep\n" : "take\n";
        for (int i = 0; i < 5; ++i) buffer[i] = answer[i];
        script.write(buffer, 5);
        script.flush();
        setg(buffer, buffer, buffer + 5);
        return traits_type::to_int_type(*gptr());
    }
public:
    FuzzAnswers(FuzzRandom& rng, std::ostream& file) : random(rng), script(file) {}
};

struct FuzzChoice {
    std::string command;
    int forkIndex;

    FuzzChoice(const std::string& text = "", int file = -1) : command(text), forkIndex(file) {}
};

inline std::string fuzzCommand(FuzzEngine& engine, const FuzzState& state,
    FuzzRandom& rng, int step) {
    DynArray<FuzzChoice> choices;
    const std::string suffix = std::to_string(step);
    const std::string forkName = "fork" + suffix + ".txt";
    const std::string text = "\"word" + std::to_string(rng.choose(100)) +
        " maple spam\"";
    if (state.totalDocuments < 50)
        for (int i = 0; i < 4; ++i) choices.push("new fuzz" + suffix + ".txt");
    if (state.folders.getSize() < 8 && state.atRoot) choices.push("mkdir dir" + suffix);
    if (!state.atRoot) choices.push(std::string("cd /"));
    if (state.atRoot && state.folders.getSize() > 0)
        choices.push("cd " + state.folders.get(rng.choose(state.folders.getSize())));
    choices.push(std::string(state.spamBlocked ? "unblock spam" : "block spam"));
    if (state.binCount > 0) choices.push(std::string("emptybin"));
    for (int i = 0; i < state.restorable.getSize(); ++i)
        choices.push("restore " + std::to_string(state.restorable.get(i)));
    for (int i = 0; i < state.files.getSize(); ++i) {
        const FuzzFile& file = state.files.get(i);
        if (state.currentFile < 0) {
            for (int j = 0; j < 3; ++j) choices.push("open " + file.path);
        }
        else if (i != state.currentFile) choices.push("open " + file.path);
        choices.push(std::string(file.starred ? "unstar " : "star ") + file.path);
        if (!file.staged) {
            choices.push("rm " + file.path);
            if (state.totalDocuments < 50)
                choices.push(FuzzChoice("fork " + file.path + " " + forkName, i));
        }
    }
    if (state.currentFile >= 0 && state.currentFile < state.files.getSize()) {
        const FuzzFile& current = state.files.get(state.currentFile);
        if (current.lines < 30) {
            for (int i = 0; i < 5; ++i) choices.push("as alice add " + text);
            choices.push("as bob insert " + std::to_string(1 + rng.choose(current.lines + 1)) + " " + text);
        }
        if (current.lines > 0) {
            const std::string line = std::to_string(1 + rng.choose(current.lines));
            choices.push("as bob edit " + line + " " + text);
            choices.push("as carol delete " + line);
        }
        if (current.staged) {
            if (state.saveAllowed)
                for (int i = 0; i < 5; ++i) choices.push(std::string("save"));
            choices.push(std::string("discard"));
        }
        for (int i = 0; i < state.files.getSize(); ++i) {
            if (i == state.currentFile) continue;
            const FuzzFile& other = state.files.get(i);
            if (current.lines < 30 && state.saveAllowed && engine.canEmbed(other.path))
                choices.push("as carol embed " + other.path);
            if (!current.staged && !other.staged && current.rootCommit == other.rootCommit &&
                engine.canMerge(other, current))
                choices.push("merge " + other.path + " into " + current.path);
        }
    }
    while (true) {
        int index = rng.choose(choices.getSize());
        const FuzzChoice& choice = choices.get(index);
        if (choice.forkIndex == -1 || engine.canFork(state.files.get(choice.forkIndex), forkName))
            return choice.command;
        choices.removeAt(index);
    }
}

struct FuzzInvariantCheck {
    const FuzzEngine& engine;
    bool operator()(std::string& problem) const { return engine.check(problem); }
};

inline bool runSeededFuzzer(FuzzEngine& engine, unsigned long long seed,
    int count, std::ostream& out = std::cout) {// runs random commands and checks for any inconsistancy
    if (count < 0 || !engine.fresh()) {
        out << "error: fuzz requires an empty engine and a non-negative count\n";
        return false;
    }
    const std::string filename = "fuzz_" + std::to_string(seed) + ".txt";
    std::ofstream script(filename.c_str());
    if (!script) { out << "error: cannot write " << filename << '\n'; return false; }
    FuzzRandom rng(seed);
    InvariantChecker checker;
    checker.start();
    for (int step = 0; step < count; ++step) {
        FuzzState state;
        engine.snapshot(state);// gets the current state of the system
        const std::string command = fuzzCommand(engine, state, rng, step);
        script << command << '\n';
        script.flush();
        if (!script) { out << "error: cannot write " << filename << '\n'; return false; }
        
        FuzzAnswers buffer(rng, script);
        std::istream answers(&buffer);
        bool accepted = engine.execute(command, answers);
        if (!script) { out << "error: cannot write " << filename << '\n'; return false; }
        if (!checker.afterCommand(FuzzInvariantCheck{engine}, out)) return false;
        if (!accepted) {
            out << "error: fuzz generated a rejected command at step " << step + 1
                << ": " << command << '\n';
            return false;
        }
    }
    out << "fuzz " << seed << ": " << count << " commands run, written to " << filename << '\n';
    checker.stop(out);
    return true;
}
