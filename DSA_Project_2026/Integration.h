#pragma once
#include "Document.h"
#include "Blocklist.h"

class Integration : public DocumentHooks {
private:
    Blocklist& blocklist;

public:
    explicit Integration(Blocklist& list) : blocklist(list) {}

    void warnLine(const Document&, int number,
        const std::string& text, std::ostream& out) override {
        out << blocklist.warningsForLine(number, text);
    }

    int blockedLines(const Document& doc) const override {
        return blocklist.countBlockedLines(doc.getText());
    }
};
