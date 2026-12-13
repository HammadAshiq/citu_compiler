// parser.cpp - Parser for the C_ITU language
// Usage:   ./parser outputs/prog.tok   ->   outputs/prog.ast

#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <filesystem>
using namespace std;

struct Token {
    int line, col;
    string type, lexeme;
};

struct Node {
    string kind;
    vector<pair<string, string>> attrs;
    int line, col;
    vector<Node*> kids;
};

vector<Token> toks;
int p = 0;
string fileName, base;

Token& cur() { return toks[p]; }
Token& next() { return toks[min(p + 1, (int)toks.size() - 1)]; }
bool check(string type) { return cur().type == type; }

void fail(string msg) {
    string text = fileName + ":" + to_string(cur().line) + ":" + to_string(cur().col) +
                  ": error[parse]: " + msg + "\n";
    cerr << text;
    filesystem::create_directories("outputs");
    ofstream("outputs/" + base + ".err") << text;
    filesystem::remove("outputs/" + base + ".ast");
    exit(1);
}

string found() {
    return cur().type == "END_OF_FILE" ? "end of file" : "'" + cur().lexeme + "'";
}

Token expect(string type, string what) {
    if (!check(type)) fail("expected " + what + ", found " + found());
    return toks[p++];
}

Node* node(string kind, Token& t) {
    Node* n = new Node;
    n->kind = kind;
    n->line = t.line;
    n->col = t.col;
    return n;
}

bool isBaseType() {
    string t = cur().type;
    return t == "KW_INT16" || t == "KW_INT32" || t == "KW_UINT16" ||
           t == "KW_UINT32" || t == "KW_REAL" || t == "KW_CHAR";
}

bool isTypeStart() { return isBaseType() || check("KW_DHANCHA"); }

string baseType() {
    if (!isBaseType()) fail("expected a type, found " + found());
    return toks[p++].lexeme;
}

string type() {
    if (check("KW_DHANCHA")) {
        p++;
        return expect("IDENT", "struct name").lexeme;
    }
    return baseType();
}

string arraySize() {
    expect("LBRACKET", "'['");
    string size;
    if (check("INT_LIT") || check("IDENT")) size = toks[p++].lexeme;
    else fail("expected array size, found " + found());
    expect("RBRACKET", "']'");
    return "[" + size + "]";
}

// ---------- expressions ----------

Node* expr();

Node* lvalueFrom(Token name) {
    Node* n = node("VarRef", name);
    n->attrs.push_back({"name", name.lexeme});
    while (check("LBRACKET") || check("DOT")) {
        Token t = toks[p++];
        if (t.type == "LBRACKET") {
            Node* idx = node("Index", t);
            idx->kids = {n, expr()};
            expect("RBRACKET", "']'");
            n = idx;
        } else {
            Node* mem = node("Member", t);
            mem->attrs.push_back({"name", expect("IDENT", "field name").lexeme});
            mem->kids = {n};
            n = mem;
        }
    }
    return n;
}

Node* lvalue() {
    Token name = expect("IDENT", "a variable");
    return lvalueFrom(name);
}

Node* call(string kind) {
    Token name = toks[p++];
    Node* n = node(kind, name);
    n->attrs.push_back({"name", name.lexeme});
    expect("LPAREN", "'('");
    if (!check("RPAREN")) {
        n->kids.push_back(expr());
        while (check("COMMA")) {
            p++;
            n->kids.push_back(expr());
        }
    }
    expect("RPAREN", "')'");
    return n;
}

Node* primary() {
    Token t = cur();
    if (t.type == "INT_LIT" || t.type == "REAL_LIT" || t.type == "CHAR_LIT") {
        p++;
        string kind = t.type == "INT_LIT" ? "IntLit" : t.type == "REAL_LIT" ? "RealLit" : "CharLit";
        Node* n = node(kind, t);
        n->attrs.push_back({"value", t.lexeme});
        return n;
    }
    if (t.type == "KW_SACH" || t.type == "KW_JHOOT") {
        p++;
        Node* n = node("BoolLit", t);
        n->attrs.push_back({"value", t.lexeme});
        return n;
    }
    if (t.type == "IDENT") {
        if (next().type == "LPAREN") return call("Call");
        return lvalue();
    }
    if (t.type == "LPAREN") {
        p++;
        Node* n = expr();
        expect("RPAREN", "')'");
        return n;
    }
    fail("expected an expression, found " + found());
    return nullptr;
}

Node* unary() {
    if (check("MINUS") || check("NOT")) {
        Token t = toks[p++];
        Node* n = node("UnOp", t);
        n->attrs.push_back({"op", t.lexeme});
        n->kids = {unary()};
        return n;
    }
    return primary();
}

const vector<vector<string>> levels = {
    {"OR"}, {"AND"}, {"EQ", "NE"}, {"LT", "GT", "LE", "GE"},
    {"PLUS", "MINUS"}, {"STAR", "SLASH", "PERCENT"}
};

bool inLevel(int i) {
    for (string op : levels[i]) if (check(op)) return true;
    return false;
}

Node* binary(int i) {
    if (i == (int)levels.size()) return unary();
    Node* left = binary(i + 1);
    while (inLevel(i)) {
        Token t = toks[p++];
        Node* n = node("BinOp", t);
        n->attrs.push_back({"op", t.lexeme});
        n->kids = {left, binary(i + 1)};
        left = n;
    }
    return left;
}

Node* expr() { return binary(0); }

// ---------- statements ----------

Node* block();

Node* varTail(Node* n, string t) {
    if (check("LBRACKET")) t += arraySize();
    else if (check("KW_MEDALO")) {
        p++;
        n->kids.push_back(expr());
    }
    n->attrs.push_back({"type", t});
    expect("SEMI", "';'");
    return n;
}

Node* localDecl() {
    Token start = cur();
    string t = type();
    Node* n = node("VarDecl", start);
    n->attrs.push_back({"name", expect("IDENT", "variable name").lexeme});
    return varTail(n, t);
}

Node* ifStmt() {
    Node* n = node("If", cur());
    expect("KW_AGAR", "'agar'");
    expect("LPAREN", "'(' after agar");
    n->kids.push_back(expr());
    expect("RPAREN", "')'");
    n->kids.push_back(block());
    if (check("KW_WARNA")) {
        p++;
        if (check("KW_AGAR")) n->kids.push_back(ifStmt());
        else n->kids.push_back(block());
    }
    return n;
}

Node* stmt() {
    Token t = cur();

    if (t.type == "IDENT") {
        if (next().type == "LPAREN") {
            Node* n = call("CallStmt");
            expect("SEMI", "';'");
            return n;
        }
        Node* n = node("Assign", t);
        n->kids.push_back(lvalue());
        expect("KW_MEDALO", "'medalo'");
        n->kids.push_back(expr());
        expect("SEMI", "';'");
        return n;
    }
    if (t.type == "KW_AGAR") return ifStmt();
    if (t.type == "KW_JABTAK") {
        p++;
        Node* n = node("While", t);
        expect("LPAREN", "'(' after jabtak");
        n->kids.push_back(expr());
        expect("RPAREN", "')'");
        n->kids.push_back(block());
        return n;
    }
    if (t.type == "KW_NIKAL" || t.type == "KW_AAGE") {
        p++;
        expect("SEMI", "';'");
        return node(t.type == "KW_NIKAL" ? "Break" : "Continue", t);
    }
    if (t.type == "KW_WAPAS") {
        p++;
        Node* n = node("Return", t);
        if (!check("SEMI")) n->kids.push_back(expr());
        expect("SEMI", "';'");
        return n;
    }
    if (t.type == "KW_LIKHO") {
        p++;
        Node* n = node("Print", t);
        do {
            expect("SHL", "'<<'");
            if (check("STRING_LIT")) {
                Node* s = node("StrLit", cur());
                s->attrs.push_back({"value", toks[p++].lexeme});
                n->kids.push_back(s);
            } else n->kids.push_back(expr());
        } while (check("SHL"));
        expect("SEMI", "';'");
        return n;
    }
    if (t.type == "KW_PARHO") {
        p++;
        Node* n = node("Read", t);
        do {
            expect("SHR", "'>>'");
            n->kids.push_back(lvalue());
        } while (check("SHR"));
        expect("SEMI", "';'");
        return n;
    }
    if (isTypeStart()) fail("declarations must come before statements in a block");
    fail("expected a statement, found " + found());
    return nullptr;
}

Node* block() {
    Node* n = node("Block", cur());
    expect("KW_SHURU", "'shuru'");
    while (isTypeStart()) n->kids.push_back(localDecl());
    while (!check("KW_KHATAM")) {
        if (check("END_OF_FILE")) fail("missing 'khatam'");
        n->kids.push_back(stmt());
    }
    p++;
    return n;
}

// ---------- global level ----------

void params(Node* n) {
    expect("LPAREN", "'('");
    if (!check("RPAREN")) {
        do {
            if (check("COMMA")) p++;
            Node* prm = node("Param", cur());
            string t = baseType();
            prm->attrs.push_back({"name", expect("IDENT", "parameter name").lexeme});
            if (check("LBRACKET")) {
                p++;
                expect("RBRACKET", "']' (array parameters have no size)");
                t += "[]";
            }
            prm->attrs.push_back({"type", t});
            n->kids.push_back(prm);
        } while (check("COMMA"));
    }
    expect("RPAREN", "')'");
}

Node* funcDef(Token start, string name, string ret) {
    Node* n = node("FuncDef", start);
    n->attrs = {{"name", name}, {"type", ret}};
    params(n);
    n->kids.push_back(block());
    return n;
}

Node* constLit() {
    Token t = cur();
    string value;
    if (check("MINUS")) {
        p++;
        value = "-";
        if (!check("INT_LIT") && !check("REAL_LIT")) fail("expected a number after '-'");
    }
    string kind;
    if (check("INT_LIT")) kind = "IntLit";
    else if (check("REAL_LIT")) kind = "RealLit";
    else if (check("CHAR_LIT")) kind = "CharLit";
    else if (check("KW_SACH") || check("KW_JHOOT")) kind = "BoolLit";
    else fail("expected a literal, found " + found());
    Node* n = node(kind, t);
    n->attrs.push_back({"value", value + toks[p++].lexeme});
    return n;
}

Node* constDecl() {
    Node* n = node("ConstDecl", cur());
    p++;
    string t = baseType();
    n->attrs.push_back({"name", expect("IDENT", "constant name").lexeme});
    n->attrs.push_back({"type", t});
    expect("KW_MEDALO", "'medalo'");
    n->kids.push_back(constLit());
    expect("SEMI", "';'");
    return n;
}

Node* externDecl() {
    Node* n = node("ExternDecl", cur());
    p++;
    string t;
    if (check("KW_KHALI")) { p++; t = "khali"; }
    else t = type();
    n->attrs.push_back({"name", expect("IDENT", "name").lexeme});
    if (check("LPAREN")) {
        n->attrs.push_back({"func", "yes"});
        params(n);
    } else {
        if (t == "khali") fail("expected '(' after a khali name");
        if (check("LBRACKET")) t += arraySize();
    }
    n->attrs.push_back({"type", t});
    expect("SEMI", "';'");
    return n;
}

Node* structDef(Token start, string name) {
    Node* n = node("StructDef", start);
    n->attrs.push_back({"name", name});
    expect("KW_SHURU", "'shuru'");
    while (!check("KW_KHATAM")) {
        Node* f = node("Field", cur());
        string t = baseType();
        f->attrs.push_back({"name", expect("IDENT", "field name").lexeme});
        if (check("LBRACKET")) t += arraySize();
        f->attrs.push_back({"type", t});
        expect("SEMI", "';'");
        n->kids.push_back(f);
    }
    if (n->kids.empty()) fail("a dhancha needs at least one field");
    p++;
    return n;
}

Node* program() {
    Node* root = node("Program", cur());
    root->attrs.push_back({"name", fileName});
    bool seenFunc = false;

    while (!check("END_OF_FILE")) {
        Token start = cur();
        Node* item = nullptr;

        if (check("KW_PAKKA")) item = constDecl();
        else if (check("KW_BAHAR")) item = externDecl();
        else if (check("KW_DHANCHA")) {
            p++;
            string name = expect("IDENT", "struct name").lexeme;
            if (check("KW_SHURU")) item = structDef(start, name);
            else {
                item = node("VarDecl", start);
                item->attrs.push_back({"name", expect("IDENT", "variable name").lexeme});
                varTail(item, name);
            }
        }
        else if (check("KW_KHALI")) {
            p++;
            string name = expect("IDENT", "function name").lexeme;
            item = funcDef(start, name, "khali");
        }
        else if (isBaseType()) {
            string t = baseType();
            string name = expect("IDENT", "a name").lexeme;
            if (check("LPAREN")) item = funcDef(start, name, t);
            else {
                item = node("VarDecl", start);
                item->attrs.push_back({"name", name});
                varTail(item, t);
            }
        }
        else fail("expected a declaration or function, found " + found());

        if (item->kind == "FuncDef") seenFunc = true;
        else if (seenFunc) {
            p = 0;
            while (toks[p].line != start.line || toks[p].col != start.col) p++;
            fail("global declarations must come before all functions");
        }
        root->kids.push_back(item);
    }
    return root;
}

// ---------- input / output ----------

void readTokens(string path) {
    ifstream in(path);
    if (!in) {
        cerr << "cannot open " << path << "\n";
        exit(1);
    }
    string line;
    getline(in, line);
    if (line.rfind("#CITU TOK 1 ", 0) != 0) {
        cerr << path << " is not a C_ITU token file\n";
        exit(1);
    }
    fileName = line.substr(12);

    while (getline(in, line)) {
        if (line.empty()) continue;
        Token t;
        size_t a = line.find('\t'), b = line.find('\t', a + 1), c = line.find('\t', b + 1);
        t.line = stoi(line.substr(0, a));
        t.col = stoi(line.substr(a + 1, b - a - 1));
        t.type = line.substr(b + 1, c - b - 1);
        t.lexeme = c == string::npos ? "" : line.substr(c + 1);
        toks.push_back(t);
    }
    if (toks.empty() || toks.back().type != "END_OF_FILE") {
        cerr << path << " has no END_OF_FILE token\n";
        exit(1);
    }
}

void write(ostream& out, Node* n, int depth) {
    out << string(depth * 2, ' ') << n->kind;
    for (auto& a : n->attrs) out << ' ' << a.first << '=' << a.second;
    out << " @" << n->line << ':' << n->col << '\n';
    for (Node* k : n->kids) write(out, k, depth + 1);
}

int main(int argc, char* argv[]) {
    if (argc < 2) {
        cout << "usage: ./parser outputs/<file>.tok\n";
        return 1;
    }
    string path = argv[1];
    base = path.substr(path.find_last_of('/') + 1);
    base = base.substr(0, base.find('.'));

    readTokens(path);
    Node* root = program();

    filesystem::create_directories("outputs");
    string astFile = "outputs/" + base + ".ast";
    ofstream out(astFile);
    out << "#CITU AST 1 " << fileName << "\n";
    write(out, root, 0);
    filesystem::remove("outputs/" + base + ".err");
    cout << "parser: wrote " << astFile << "\n";
    return 0;
}