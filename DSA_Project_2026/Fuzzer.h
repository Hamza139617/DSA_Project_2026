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
};

class FuzzEngine {
public:
    virtual ~FuzzEngine() {}
    virtual bool fresh() const = 0;
    virtual void snapshot(FuzzState& state) const = 0;
    virtual bool canEmbed(const std::string& target) const = 0;
    virtual bool canMerge(const FuzzFile& incoming, const FuzzFile& target) const = 0;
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

inline std::string fuzzCommand(FuzzEngine& engine, const FuzzState& state,
    FuzzRandom& rng, int step) {
    DynArray<std::string> choices;
    const std::string suffix = std::to_string(step);
    const std::string text = "\"word" + std::to_string(rng.choose(100)) +
        " maple spam\"";
    if (state.totalDocuments < 50)
        for (int i = 0; i < 4; ++i) choices.push("new fuzz" + suffix + ".txt");
    if (state.folders.getSize() < 8 && state.atRoot) choices.push("mkdir dir" + suffix);
    if (!state.atRoot) choices.push("cd /");
    if (state.atRoot && state.folders.getSize() > 0)
        choices.push("cd " + state.folders.get(rng.choose(state.folders.getSize())));
    choices.push(state.spamBlocked ? "unblock spam" : "block spam");
    if (state.binCount > 0) choices.push("emptybin");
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
                choices.push("fork " + file.name + " fork" + suffix + ".txt");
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
            for (int i = 0; i < 5; ++i) choices.push("save");
            choices.push("discard");
        }
        for (int i = 0; i < state.files.getSize(); ++i) {
            if (i == state.currentFile) continue;
            const FuzzFile& other = state.files.get(i);
            if (current.lines < 30 && engine.canEmbed(other.path))
                choices.push("as carol embed " + other.path);
            if (!current.staged && !other.staged && current.rootCommit == other.rootCommit &&
                engine.canMerge(other, current))
                choices.push("merge " + other.name + " into " + current.name);
        }
    }
    return choices.get(rng.choose(choices.getSize()));
}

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
        FuzzAnswers buffer(rng, script);
        std::istream answers(&buffer);
        if (!script || !engine.execute(command, answers)) {
            out << "error: fuzz stopped at command " << step + 1 << '\n';
            return false;
        }
        if (!script) { out << "error: cannot write " << filename << '\n'; return false; }
        if (!checker.afterCommand([&](std::string& problem) { return engine.check(problem); }, out)) return false;
    }
    out << "fuzz " << seed << ": " << count << " commands run, written to " << filename << '\n';
    checker.stop(out);
    return true;
}
