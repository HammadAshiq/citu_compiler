// linker.cpp - Exe gen + linker for the C_ITU language
// Usage:   ./linker -o program outputs/main.sym outputs/hisaab.sym ...
// Checks bahar names across files, then runs nasm and gcc. Report: outputs/program.link

#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <map>
#include <filesystem>
using namespace std;

struct LinkSym {
    string name, asmName, signature, file;
};

struct Module {
    string source, asmFile, objFile;
    bool hasMarkazi = false;
    vector<LinkSym> defines, needs;
};

vector<Module> modules;
vector<string> errors, commands;

vector<string> split(string line) {
    vector<string> parts;
    stringstream ss(line);
    string part;
    while (getline(ss, part, '\t')) parts.push_back(part);
    return parts;
}

void error(string file, string msg) {
    errors.push_back(file + ":0:0: error[link]: " + msg);
}

Module readModule(string symPath) {
    Module m;
    ifstream in(symPath);
    if (!in) { cerr << "cannot open " << symPath << "\n"; exit(1); }
    string line, section;
    getline(in, line);
    if (line.rfind("#CITU SYM 1 ", 0) != 0) { cerr << symPath << " is not a C_ITU symbol file\n"; exit(1); }
    m.source = line.substr(12);

    string base = symPath.substr(0, symPath.size() - 4);
    m.asmFile = filesystem::exists(base + ".opt.asm") ? base + ".opt.asm" : base + ".asm";
    m.objFile = base + ".o";

    while (getline(in, line)) {
        if (line.empty()) continue;
        if (line[0] == '[') { section = line; continue; }
        if (section != "[SYMBOLS]") continue;
        vector<string> f = split(line);
        string kind = f[2], storage = f[5];
        if (f[4] != "0" || (kind != "func" && kind != "var")) continue;

        LinkSym s{f[1], f[8], f[3], m.source};
        if (kind == "func") s.signature += "(" + (f.size() > 9 ? f[9].substr(7) : "") + ")";
        if (storage == "global") m.defines.push_back(s);
        if (storage == "extern") m.needs.push_back(s);
        if (kind == "func" && f[1] == "markazi" && storage == "global") m.hasMarkazi = true;
    }
    return m;
}

int run(string cmd) {
    commands.push_back(cmd);
    return system(cmd.c_str());
}

int main(int argc, char* argv[]) {
    string program = "a.out";
    vector<string> symFiles;
    for (int i = 1; i < argc; i++) {
        string a = argv[i];
        if (a == "-o" && i + 1 < argc) program = argv[++i];
        else symFiles.push_back(a);
    }
    if (symFiles.empty()) {
        cout << "usage: ./linker -o <program> outputs/<file>.sym ...\n";
        return 1;
    }

    for (string& f : symFiles) modules.push_back(readModule(f));

    map<string, LinkSym> table;
    for (Module& m : modules)
        for (LinkSym& s : m.defines) {
            if (table.count(s.name) && s.name == "markazi") continue;
            if (table.count(s.name)) error(m.source, "'" + s.name + "' is defined in both " + table[s.name].file + " and " + m.source);
            else table[s.name] = s;
        }

    map<string, string> usedBy;
    for (Module& m : modules)
        for (LinkSym& s : m.needs) {
            usedBy[s.name] += (usedBy[s.name].empty() ? "" : ",") + m.source;
            if (!table.count(s.name)) error(m.source, "'" + s.name + "' is declared bahar but defined in no file");
            else if (table[s.name].signature != s.signature)
                error(m.source, "'" + s.name + "' is declared as " + s.signature + " but defined in " +
                                table[s.name].file + " as " + table[s.name].signature);
        }

    int mains = 0;
    for (Module& m : modules) if (m.hasMarkazi) mains++;
    if (mains == 0) error(modules[0].source, "no file defines markazi");
    if (mains > 1) error(modules[0].source, "markazi is defined in more than one file");

    bool ok = errors.empty();
    if (ok) {
        string objs;
        for (Module& m : modules) {
            if (run("nasm -f elf32 " + m.asmFile + " -o " + m.objFile) != 0) { ok = false; break; }
            objs += " " + m.objFile;
        }
        if (ok && run("gcc -m32 -no-pie" + objs + " -o " + program) != 0) ok = false;
        if (!ok) errors.push_back(program + ":0:0: error[link]: nasm or gcc failed (see the messages above)");
    }

    string name = program.substr(program.find_last_of('/') + 1);
    filesystem::create_directories("outputs");
    ofstream rep("outputs/" + name + ".link");
    rep << "#CITU LINK 1 " << name << "\n[MODULES]\n";
    for (Module& m : modules)
        rep << m.source << '\t' << m.asmFile << '\t' << m.objFile << '\t' << (m.hasMarkazi ? "markazi" : "-") << '\n';
    rep << "[SYMBOLS]\n";
    for (auto& [n, s] : table)
        rep << n << '\t' << s.asmName << '\t' << s.signature << '\t' << s.file << '\t'
            << (usedBy.count(n) ? usedBy[n] : "-") << '\n';
    rep << "[COMMANDS]\n";
    for (string& c : commands) rep << c << '\n';
    rep << "[RESULT]\n";
    if (ok) rep << "ok " << program << '\n';
    else rep << "failed " << errors.size() << " errors\n";

    if (!ok) {
        string text;
        for (string& e : errors) text += e + "\n";
        cerr << text;
        ofstream("outputs/" + name + ".err") << text;
        return 1;
    }
    filesystem::remove("outputs/" + name + ".err");
    cout << "linker: built " << program << " (report: outputs/" << name << ".link)\n";
    return 0;
}
