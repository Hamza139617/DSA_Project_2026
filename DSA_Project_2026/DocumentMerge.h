#pragma once
#include "Document.h"

struct MergeTouch {
    bool edited;
    bool deleted;
    unsigned long long previous;
    MergeTouch() : edited(false), deleted(false), previous(0) {}
};

struct MergeWarning {
    int number;
    std::string text;
};

inline int chooseMergeAnswer(const Operation& op, const AVLNode* current,
    std::istream& in, std::ostream& out, bool echo) {// identifies the type of conflict between operations
    std::string kind = op.type == OP_DELETE ? "delete vs edit" :// asks the user wether to keep take or abort
        current == nullptr ? "edit vs delete" : "edit vs edit";
    out << "conflict on L" << op.lineId << " (" << kind << ")\n";
    out << "  current : ";
    if (current == nullptr) out << "(deleted)\n";
    else out << '"' << current->text << "\"\n";
    out << "  incoming: ";
    if (op.type == OP_DELETE) out << "(deleted)\n";
    else out << '"' << op.newText << "\"\n";
    out << "choose keep or take (or abort): ";
    while (true) {
        std::string answer;
        out.flush();
        if (!std::getline(in, answer)) {
            out << '\n';
            return 3;
        }
        if (!answer.empty() && answer.back() == '\r') answer.pop_back();
        if (echo) out << answer << '\n';
        if (answer == "keep") return 1;
        if (answer == "take") return 2;
        if (answer == "abort") return 3;
        out << "choose keep, take or abort: ";
    }
}

inline bool Document::merge(const Document& incoming, std::istream& in,
    std::ostream& out, bool echoAnswers) {// stores incoming commits in stack for correct order
    if (this == &incoming) return fail(out, "a document cannot be merged into itself");
    if (incoming.binned) return fail(out, incoming.name + " is in the recycle bin");
    if (binned) return fail(out, name + " is in the recycle bin");
    if (incoming.hasStagedChanges())
        return fail(out, incoming.name + " has staged changes; save or discard first");
    if (hasStagedChanges()) return fail(out, name + " has staged changes; save or discard first");

    DynArray<Commit*> aheadHere, aheadThere;
    Commit* lca = &store == &incoming.store
        ? store.findCommon(head, incoming.head, aheadHere, aheadThere) : nullptr;
    if (lca == nullptr) return fail(out, incoming.name + " and " + name + " share no common ancestor");
    if (aheadThere.getSize() == 0) {
        out << "already up to date\n";
        return true;
    }

    unsigned long long targetStamp = head->stampOne;
    unsigned long long incomingStamp = incoming.head->stampTwo;
    Stack<Commit*> pending;
    for (Commit* cur = incoming.head; cur != nullptr && cur->stampOne != targetStamp; cur = cur->parent1)
        pending.push(cur);

    HashMap<unsigned long long, MergeTouch> touched(hashId);
    for (Commit* cur = head; cur != nullptr && cur->stampTwo != incomingStamp; cur = cur->parent1) {
        for (int i = cur->ops.getSize() - 1; i >= 0; i--) {
            const Operation& op = cur->ops.get(i);
            if (op.type == OP_INSERT) continue;
            if (!touched.contains(op.lineId)) touched.insert(op.lineId, MergeTouch());
            MergeTouch* touch = touched.find(op.lineId);
            if (op.type == OP_EDIT) touch->edited = true;
            if (op.type == OP_DELETE && !touch->deleted) {
                touch->deleted = true;
                touch->previous = op.anchorId;
            }
        }
    }

    DocText* working = new DocText(*text);
    RingQueue<Operation> applied;
    HashMap<unsigned long long, int> answers(hashId);
    DynArray<std::string> notes;
    DynArray<MergeWarning> warnings;
    int skipped = 0, kept = 0;

    while (!pending.empty()) {
        Commit* cur = pending.pop();
        for (int i = 0; i < cur->ops.getSize(); i++) {
            const Operation& op = cur->ops.get(i);
            AVLNode* line = working->findLine(op.lineId);
            MergeTouch* touch = touched.find(op.lineId);
            int* remembered = answers.find(op.lineId);

            if (remembered != nullptr && *remembered == 1) {
                kept++;
                continue;
            }

            if ((op.type == OP_INSERT && line != nullptr) ||
                (op.type == OP_DELETE && line == nullptr) ||
                (op.type == OP_EDIT && line != nullptr && line->text == op.newText) ||
                (op.type == OP_EDIT && line == nullptr && touch == nullptr && remembered == nullptr)) {
                skipped++;
                continue;
            }

            bool conflict = false;
            if (op.type == OP_DELETE && touch != nullptr && touch->edited) conflict = true;
            if (op.type == OP_EDIT && touch != nullptr && (line == nullptr || touch->edited || touch->deleted)) conflict = true;

            if (conflict && remembered == nullptr) {
                int answer = chooseMergeAnswer(op, line, in, out, echoAnswers);
                if (answer == 3) {
                    delete working;
                    out << "merge aborted, nothing changed\n";
                    return false;
                }
                answers.insert(op.lineId, answer);
                if (answer == 1) {
                    kept++;
                    continue;
                }
            }

            Operation translated;
            if (op.type == OP_INSERT) {
                unsigned long long anchor = op.anchorId;
                if (anchor != 0 && working->findLine(anchor) == nullptr) {
                    notes.push("note: L" + std::to_string(op.lineId) + " appended at the end because its anchor L" +
                        std::to_string(anchor) + " no longer exists");
                    anchor = idOf(working->lastLine());
                }
                translated = makeInsertOp(op.lineId, anchor, op.newText, op.newAuthor);
            }
            else if (op.type == OP_DELETE) {
                translated = makeDeleteOp(op.lineId, previousId(*working, line), line->text, line->author);
            }
            else if (line != nullptr) {
                translated = makeEditOp(op.lineId, line->text, op.newText, line->author, op.newAuthor);
            }
            else {
                unsigned long long anchor = touch != nullptr && touch->deleted
                    ? touch->previous : idOf(working->lastLine());
                if (anchor != 0 && working->findLine(anchor) == nullptr)
                    anchor = idOf(working->lastLine());
                translated = makeInsertOp(op.lineId, anchor, op.newText, op.newAuthor);
            }

            if (!working->applyOp(translated)) {
                delete working;
                return fail(out, "merge replay failed; nothing changed");
            }
            applied.push(translated);
            if (translated.type != OP_DELETE) {
                MergeWarning warning;
                warning.number = working->getTree().rank(working->findLine(translated.lineId));
                warning.text = translated.newText;
                warnings.push(warning);
            }
        }
    }

    if (working->getLineCount() > MAX_LINES) {
        delete working;
        return fail(out, "merge would exceed 5000 lines; nothing changed");
    }
    if (!validateSavedChange(*working, applied, "merge", out)) {
        delete working;
        return false;
    }

    Commit* fresh = store.createCommit(head, incoming.head, now(), applied);
    swapValues(text, working);
    delete working;
    advanceHead(fresh);
    if (hooks != nullptr) hooks->saved(*this, fresh->ops);

    for (int i = 0; i < notes.getSize(); i++) out << notes.get(i) << '\n';
    if (hooks != nullptr) {
        for (int i = 0; i < warnings.getSize(); i++)
            hooks->warnLine(*this, warnings.get(i).number, warnings.get(i).text, out);
    }
    out << "merged " << incoming.name << " into " << name << " as c" << head->id << ": "
        << applied.getSize() << " applied, " << skipped << " skipped, " << kept
        << " kept, " << notes.getSize() << " noted\n";
    return true;
}
