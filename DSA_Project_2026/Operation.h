#pragma once
#include <string>

const int MAX_LINES = 5000;
const int MAX_TEXT_LENGTH = 200;
const int MAX_AUTHOR_LENGTH = 16;

//this whole file represents the whole structure of a n operation and it also consists of functioins related to operation maanagement

inline unsigned long long& lineIdCounter() {
    static unsigned long long nextLineId = 1;
    return nextLineId;
}

inline unsigned long long makeLineId() { return lineIdCounter()++; }
inline void resetLineIds() { lineIdCounter() = 1; }

const int OP_INSERT = 0;
const int OP_DELETE = 1;
const int OP_EDIT = 2;

struct Operation {
    int type;
    unsigned long long lineId;
    unsigned long long anchorId;
    std::string oldText, newText, oldAuthor, newAuthor;

    Operation() : type(OP_INSERT), lineId(0), anchorId(0) {}
};

inline Operation makeInsertOp(unsigned long long newLineId, unsigned long long anchorLineId,
    const std::string& text, const std::string& author) {
    Operation op;
    op.type = OP_INSERT;
    op.lineId = newLineId;
    op.anchorId = anchorLineId;
    op.newText = text;
    op.newAuthor = author;
    return op;
}

inline Operation makeDeleteOp(unsigned long long lineId, unsigned long long prevLineId,
    const std::string& oldText, const std::string& oldAuthor) {
    Operation op;
    op.type = OP_DELETE;
    op.lineId = lineId;
    op.anchorId = prevLineId;
    op.oldText = oldText;
    op.oldAuthor = oldAuthor;
    return op;
}

inline Operation makeEditOp(unsigned long long lineId, const std::string& oldText,
    const std::string& newText, const std::string& oldAuthor,
    const std::string& author) {
    Operation op;
    op.type = OP_EDIT;
    op.lineId = lineId;
    op.oldText = oldText;
    op.newText = newText;
    op.oldAuthor = oldAuthor;
    op.newAuthor = author;
    return op;
}

inline Operation inverseOf(const Operation& op) {
    if (op.type == OP_INSERT) return makeDeleteOp(op.lineId, op.anchorId, op.newText, op.newAuthor);
    if (op.type == OP_DELETE) return makeInsertOp(op.lineId, op.anchorId, op.oldText, op.oldAuthor);
    return makeEditOp(op.lineId, op.newText, op.oldText, op.newAuthor, op.oldAuthor);
}


// the above functions is for creating of different opeations

inline std::string describeOp(const Operation& op) {
    std::string kind = "EditLine";
    if (op.type == OP_INSERT) kind = "InsertLine";
    else if (op.type == OP_DELETE) kind = "DeleteLine";
    return kind + "(L" + std::to_string(op.lineId) + ")";
}

inline bool isValidAuthor(const std::string& author) {
    int length = static_cast<int>(author.size());
    if (length < 1 || length > MAX_AUTHOR_LENGTH) return false;
    for (int i = 0; i < length; i++) {
        char c = author[i];
        bool letter = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
        bool digit = c >= '0' && c <= '9';
        if (!letter && !digit) return false;
    }
    return true;
}
