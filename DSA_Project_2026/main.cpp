#include <iostream>
#include <string>
#include <sstream>
#include <iomanip>
#include "AllocTracker.h"
#include "Integration.h"
#include "Search.h"
#include "Clock.h"

static bool endOfCommand(std::istringstream& in) {
    in >> std::ws;
    return in.eof();
}

static bool readText(std::istringstream& in, std::string& text) {
    in >> std::ws;
    if (in.peek() != '"') return false;
    return static_cast<bool>(in >> std::quoted(text)) && endOfCommand(in);
}

static void usage(const std::string& syntax) {
    std::cout << "error: usage: " << syntax << '\n';
}

static void editDocument(Document& doc, std::istringstream& in) {
    std::string author, action, text;
    int number;
    if (!(in >> author >> action)) {
        usage("as <author> <add|insert|edit|delete> ...");
        return;
    }
    if (action == "add") {
        if (readText(in, text)) doc.add(author, text);
        else usage("as <author> add \"text\"");
    } else if (action == "insert" || action == "edit") {
        if (!(in >> number) || !readText(in, text)) {
            usage("as <author> " + action + " <n> \"text\"");
        } else if (action == "insert") doc.insert(author, number, text);
        else doc.edit(author, number, text);
    } else if (action == "delete") {
        if (in >> number && endOfCommand(in)) doc.deleteLine(author, number);
        else usage("as <author> delete <n>");
    } else usage("as <author> <add|insert|edit|delete> ...");
}

int main() {
    {
        Blocklist blocklist;
        SearchIndex index;
        Integration hooks(blocklist, &index);
        Explorer explorer;
        explorer.setDocumentHooks(&hooks);

        std::string line;
        while (true) {
            std::cout << explorer.breadcrumb() << " $ " << std::flush;
            if (!std::getline(std::cin, line)) break;
            std::istringstream in(line);
            std::string command, arg;
            if (!(in >> command) || command[0] == '#') continue;
            advanceCommandTick();

            if (command == "exit") {
                if (endOfCommand(in)) break;
                usage("exit");
            } else if (command == "search") {
                if (in >> arg && endOfCommand(in))
                    searchDocuments(index, explorer, arg);
                else usage("search <word> or search <prefix>*");
            } else if (command == "new" || command == "open" ||
                       command == "mkdir" || command == "cd") {
                if (!(in >> arg) || !endOfCommand(in)) {
                    usage(command + (command == "new" || command == "mkdir" ? " <name>" : " <path>"));
                } else if (command == "new") {
                    explorer.newDocument(arg, now());
                } else if (command == "open") explorer.open(arg);
                else if (command == "mkdir") explorer.mkdir(arg);
                else explorer.cd(arg);
            } else if (command == "pwd") {
                if (endOfCommand(in)) explorer.pwd();
                else usage("pwd");
            } else if (command == "block" || command == "unblock") {
                if (!(in >> arg) || !endOfCommand(in)) usage(command + " <word>");
                else if (command == "block") std::cout << blocklist.block(arg) << '\n';
                else std::cout << blocklist.unblock(arg) << '\n';
            } else if (command == "blocked") {
                if (endOfCommand(in)) std::cout << blocklist.blockedText();
                else usage("blocked");
            } else if (command == "as" || command == "save" ||
                       command == "discard" || command == "show") {
                ExplorerNode* file = explorer.getCurrentFile();
                if (file == nullptr) {
                    std::cout << "error: no document is open\n";
                    continue;
                }
                Document& doc = *file->document;
                if (command == "as") editDocument(doc, in);
                else if (!endOfCommand(in)) usage(command);
                else if (command == "save") doc.save();
                else if (command == "discard") doc.discard();
                else doc.show();
            } else {
                std::cout << "error: unknown command \"" << command << "\"\n";
            }
        }
    }
    return printAllocReport();
}
