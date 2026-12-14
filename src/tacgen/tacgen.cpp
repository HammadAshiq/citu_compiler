// tacgen.cpp - Code gen 1: annotated AST -> three-address code
// Usage:   ./tacgen outputs/prog.sast   (also reads outputs/prog.sym)   ->   outputs/prog.tac

#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <map>
using namespace std;

struct Node {
    string kind;
    vector<pair<string, string>> attrs;
    int line, col;
    vector<Node*> kids;
};

struct Sym {
    string name, kind, type, storage, asmName, extra;
};

string fileName, base;
map<int, Sym> syms;
map<string, int> structSize;
map<string, map<string, int>> fieldOffset;
map<string, int> frames;

vector<string> strings;
vector<string> code;
int temps = 0, labels = 0;
vector<pair<string, string>> loops;

string get(Node* n, string key) {
    for (auto& a : n->attrs) if (a.first == key) return a.second;
    return "";
}

Sym& symOf(Node* n) { return syms[stoi(get(n, "sym"))]; }

string suffix(string t) {
    if (t == "char") return "i8";
    if (t == "int16") return "i16";
    if (t == "uint16") return "u16";
    if (t == "uint32") return "u32";
    if (t == "real") return "f32";
    return "i32";
}

int sizeOf(string t) {
    if (t == "char") return 1;
    if (t == "int16" || t == "uint16") return 2;
    if (structSize.count(t)) return structSize[t];
    return 4;
}

bool isArray(string t) { return t.find('[') != string::npos; }

string temp() { return "t" + to_string(temps++); }
string label() { return "L" + to_string(labels++); }
void emit(string s) { code.push_back("    " + s); }
void place(string l) { code.push_back(l + ":"); }

string charCode(string lit) {
    if (lit[1] != '\\') return to_string((int)(unsigned char)lit[1]);
    switch (lit[2]) {
        case 'n': return "10";
        case 't': return "9";
        case '0': return "0";
        default: return to_string((int)(unsigned char)lit[2]);
    }
}

string stringId(string lit) {
    for (size_t i = 0; i < strings.size(); i++)
        if (strings[i] == lit) return "str" + to_string(i);
    strings.push_back(lit);
    return "str" + to_string(strings.size() - 1);
}

// ---------- expressions ----------

string gen(Node* n);

pair<string, int> address(Node* n) {
    if (n->kind == "VarRef") {
        Sym& s = symOf(n);
        if (s.storage == "param") return {s.asmName, 0};
        string t = temp();
        emit(t + " = addr " + s.asmName);
        return {t, 0};
    }
    if (n->kind == "Member") {
        auto [p, off] = address(n->kids[0]);
        string st = get(n->kids[0], "t");
        return {p, off + fieldOffset[st][get(n, "name")]};
    }
    auto [p, off] = address(n->kids[0]);
    if (off != 0) {
        string t = temp();
        emit(t + " = " + p + " + " + to_string(off) + " : ptr");
        p = t;
    }
    string idx = gen(n->kids[1]);
    int es = sizeOf(get(n, "t"));
    if (isdigit(idx[0]) || idx[0] == '-') return {p, stoi(idx) * es};
    if (es != 1) {
        string t = temp();
        emit(t + " = " + idx + " * " + to_string(es) + " : i32");
        idx = t;
    }
    string t = temp();
    emit(t + " = " + p + " + " + idx + " : ptr");
    return {t, 0};
}

string logic(Node* n) {
    bool isAnd = get(n, "op") == "&&";
    string t = temp(), jump = label(), end = label();
    string a = gen(n->kids[0]);
    emit(string(isAnd ? "iffalse " : "iftrue ") + a + " goto " + jump);
    string b = gen(n->kids[1]);
    emit(string(isAnd ? "iffalse " : "iftrue ") + b + " goto " + jump);
    emit(t + " = " + (isAnd ? "1" : "0") + " : i32");
    emit("goto " + end);
    place(jump);
    emit(t + " = " + (isAnd ? "0" : "1") + " : i32");
    place(end);
    return t;
}

string call(Node* n) {
    vector<string> args;
    for (Node* a : n->kids) {
        string at = get(a, "t");
        if (isArray(at)) {
            auto [p, off] = address(a);
            if (off != 0) {
                string q = temp();
                emit(q + " = " + p + " + " + to_string(off) + " : ptr");
                p = q;
            }
            args.push_back(p + " : ptr");
        }
        else args.push_back(gen(a) + " : " + suffix(at));
    }
    for (int i = args.size() - 1; i >= 0; i--) emit("param " + args[i]);
    Sym& f = symOf(n);
    string c = "call " + f.asmName + " " + to_string(args.size());
    if (n->kind == "CallStmt" || f.type == "khali") {
        emit(c);
        return "";
    }
    string t = temp();
    emit(t + " = " + c + " : " + suffix(f.type));
    return t;
}

string gen(Node* n) {
    string k = n->kind;
    if (k == "IntLit" || k == "RealLit") return get(n, "value");
    if (k == "CharLit") return charCode(get(n, "value"));
    if (k == "BoolLit") return get(n, "value") == "sach" ? "1" : "0";
    if (k == "VarRef") return symOf(n).asmName;
    if (k == "Call") return call(n);

    if (k == "Index" || k == "Member") {
        auto [p, off] = address(n);
        string t = temp();
        emit(t + " = load " + p + " " + to_string(off) + " : " + suffix(get(n, "t")));
        return t;
    }
    if (k == "Conv") {
        string x = gen(n->kids[0]);
        string t = temp();
        emit(t + " = conv " + x + " " + suffix(get(n->kids[0], "t")) + "->" + suffix(get(n, "to")));
        return t;
    }
    if (k == "UnOp") {
        string x = gen(n->kids[0]);
        string t = temp();
        string op = get(n, "op") == "-" ? "neg" : "not";
        emit(t + " = " + op + " " + x + " : " + suffix(get(n->kids[0], "t")));
        return t;
    }
    if (k == "BinOp") {
        string op = get(n, "op");
        if (op == "&&" || op == "||") return logic(n);
        string a = gen(n->kids[0]);
        string b = gen(n->kids[1]);
        string t = temp();
        emit(t + " = " + a + " " + op + " " + b + " : " + suffix(get(n->kids[0], "t")));
        return t;
    }
    return "?";
}

// ---------- statements ----------

void block(Node* n);

void store(Node* target, string value, string type) {
    if (target->kind == "VarRef") {
        emit(symOf(target).asmName + " = " + value + " : " + suffix(type));
        return;
    }
    auto [p, off] = address(target);
    emit("store " + p + " " + to_string(off) + " " + value + " : " + suffix(type));
}

void stmt(Node* n) {
    string k = n->kind;

    if (k == "VarDecl") {
        if (!n->kids.empty()) {
            Sym& s = symOf(n);
            emit(s.asmName + " = " + gen(n->kids[0]) + " : " + suffix(s.type));
        }
    }
    else if (k == "Assign") {
        string v = gen(n->kids[1]);
        store(n->kids[0], v, get(n->kids[0], "t"));
    }
    else if (k == "If") {
        string elseL = label();
        emit("iffalse " + gen(n->kids[0]) + " goto " + elseL);
        block(n->kids[1]);
        if (n->kids.size() > 2) {
            string end = label();
            emit("goto " + end);
            place(elseL);
            if (n->kids[2]->kind == "If") stmt(n->kids[2]);
            else block(n->kids[2]);
            place(end);
        } else place(elseL);
    }
    else if (k == "While") {
        string start = label(), end = label();
        place(start);
        emit("iffalse " + gen(n->kids[0]) + " goto " + end);
        loops.push_back({start, end});
        block(n->kids[1]);
        loops.pop_back();
        emit("goto " + start);
        place(end);
    }
    else if (k == "Break") emit("goto " + loops.back().second);
    else if (k == "Continue") emit("goto " + loops.back().first);
    else if (k == "Return") {
        if (n->kids.empty()) emit("ret");
        else emit("ret " + gen(n->kids[0]) + " : " + suffix(get(n->kids[0], "t")));
    }
    else if (k == "Print") {
        for (Node* item : n->kids) {
            string t = get(item, "t");
            if (item->kind == "StrLit") emit("printstr " + stringId(get(item, "value")));
            else if (isArray(t)) {
                auto [p, off] = address(item);
                if (off != 0) {
                    string q = temp();
                    emit(q + " = " + p + " + " + to_string(off) + " : ptr");
                    p = q;
                }
                emit("printstr " + p);
            }
            else emit("print " + gen(item) + " : " + suffix(t));
        }
    }
    else if (k == "Read") {
        for (Node* item : n->kids) {
            string t = get(item, "t");
            if (isArray(t)) {
                auto [p, off] = address(item);
                if (off != 0) {
                    string q = temp();
                    emit(q + " = " + p + " + " + to_string(off) + " : ptr");
                    p = q;
                }
                int size = stoi(t.substr(t.find('[') + 1));
                emit("readstr " + p + " " + to_string(size));
            }
            else if (item->kind == "VarRef") emit("read " + symOf(item).asmName + " : " + suffix(t));
            else {
                string v = temp();
                emit("read " + v + " : " + suffix(t));
                store(item, v, t);
            }
        }
    }
    else if (k == "CallStmt") call(n);
}

void block(Node* n) {
    for (Node* k : n->kids) stmt(k);
}

// ---------- functions and program ----------

void function(Node* n, ostream& out) {
    Sym& f = symOf(n);
    code.clear();
    temps = labels = 0;

    string params;
    for (Node* k : n->kids)
        if (k->kind == "Param") {
            Sym& p = symOf(k);
            params += (params.empty() ? "" : ",") + p.asmName + ":" + (isArray(p.type) ? "ptr" : suffix(p.type));
        }
    for (Node* k : n->kids) if (k->kind == "Block") block(k);

    if (f.type == "khali") emit("ret");
    else emit("ret 0 : " + suffix(f.type));

    out << ".func " << f.asmName << " " << (f.type == "khali" ? "khali" : suffix(f.type))
        << " locals=" << frames[f.name];
    if (!params.empty()) out << " params=" << params;
    out << "\n";
    for (string& line : code) out << line << "\n";
    out << ".endfunc\n";
}

string globalValue(Sym& s) {
    if (s.extra.rfind("value=", 0) != 0) return "0";
    string v = s.extra.substr(6);
    if (v[0] == '\'') return charCode(v);
    return v;
}

// ---------- input ----------

Node* parseLine(const string& s, int& depth) {
    int i = 0;
    while (s[i] == ' ') i++;
    depth = i / 2;
    size_t at = s.rfind(" @");
    string body = s.substr(i, at - i), pos = s.substr(at + 2);

    Node* n = new Node;
    n->line = stoi(pos.substr(0, pos.find(':')));
    n->col = stoi(pos.substr(pos.find(':') + 1));
    size_t k = body.find(' ');
    n->kind = body.substr(0, k);

    size_t j = k == string::npos ? body.size() : k + 1;
    while (j < body.size()) {
        size_t eq = body.find('=', j);
        string key = body.substr(j, eq - j), val;
        size_t v = eq + 1, e;
        if (body[v] == '"' || body[v] == '\'') {
            char q = body[v];
            e = v + 1;
            while (body[e] != q) e += body[e] == '\\' ? 2 : 1;
            val = body.substr(v, e - v + 1);
            j = e + 2;
        } else {
            e = body.find(' ', v);
            if (e == string::npos) e = body.size();
            val = body.substr(v, e - v);
            j = e + 1;
        }
        n->attrs.push_back({key, val});
    }
    return n;
}

Node* readTree(string path) {
    ifstream in(path);
    if (!in) { cerr << "cannot open " << path << "\n"; exit(1); }
    string line;
    getline(in, line);
    if (line.rfind("#CITU SAST 1 ", 0) != 0) { cerr << path << " is not a C_ITU SAST file\n"; exit(1); }
    fileName = line.substr(13);

    vector<Node*> open;
    Node* root = nullptr;
    while (getline(in, line)) {
        if (line.empty()) continue;
        int depth;
        Node* n = parseLine(line, depth);
        open.resize(depth);
        if (depth == 0) root = n;
        else open.back()->kids.push_back(n);
        open.push_back(n);
    }
    return root;
}

vector<string> split(string line) {
    vector<string> parts;
    stringstream ss(line);
    string part;
    while (getline(ss, part, '\t')) parts.push_back(part);
    return parts;
}

void readSym(string path) {
    ifstream in(path);
    if (!in) { cerr << "cannot open " << path << "\n"; exit(1); }
    string line, section, current;
    getline(in, line);
    while (getline(in, line)) {
        if (line.empty()) continue;
        if (line[0] == '[') { section = line; continue; }
        vector<string> f = split(line);
        if (section == "[STRUCTS]") {
            if (line[0] != '\t') {
                current = f[0];
                structSize[current] = stoi(f[1]);
            } else fieldOffset[current][f[1]] = stoi(f[3]);
        }
        else if (section == "[SYMBOLS]") {
            Sym s{f[1], f[2], f[3], f[5], f[8], f.size() > 9 ? f[9] : ""};
            syms[stoi(f[0])] = s;
        }
        else if (section == "[FRAMES]") frames[f[0]] = stoi(f[1]);
    }
}

int main(int argc, char* argv[]) {
    if (argc < 2) {
        cout << "usage: ./tacgen outputs/<file>.sast\n";
        return 1;
    }
    string path = argv[1];
    string dir = path.substr(0, path.find_last_of('/') + 1);
    base = path.substr(path.find_last_of('/') + 1);
    base = base.substr(0, base.find('.'));

    Node* root = readTree(path);
    readSym(dir + base + ".sym");

    stringstream funcs;
    for (Node* n : root->kids) if (n->kind == "FuncDef") function(n, funcs);

    string outFile = dir + base + ".tac";
    ofstream out(outFile);
    out << "#CITU TAC 1 " << fileName << "\n";
    for (size_t i = 0; i < strings.size(); i++) out << ".string str" << i << " " << strings[i] << "\n";
    for (auto& [id, s] : syms) {
        if (s.storage == "global" && s.kind == "var")
            out << ".global " << s.asmName << " " << s.type << " " << globalValue(s) << "\n";
        if (s.storage == "extern")
            out << ".extern " << s.asmName << "\n";
    }
    out << funcs.str();
    cout << "tacgen: wrote " << outFile << "\n";
    return 0;
}
