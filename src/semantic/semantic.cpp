// semantic.cpp - Semantic analyzer for the C_ITU language
// Usage:   ./semantic outputs/prog.ast   ->   outputs/prog.sym + outputs/prog.sast

#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <map>
#include <filesystem>
using namespace std;

struct Node {
    string kind;
    vector<pair<string, string>> attrs;
    int line, col;
    vector<Node*> kids;
};

struct Type {
    string base = "error";
    bool array = false;
    int size = 0;
};

struct Symbol {
    int id = 0;
    string name, kind;
    Type type;
    int scope = 0;
    string storage;
    int offset = 0;
    int size = 0;
    string asmName, extra;
    vector<Type> params;
};

struct Scope {
    int id, parent;
    string owner;
    map<string, int> names;
};

struct Field {
    string name;
    Type type;
    int offset, size;
};

struct StructInfo {
    vector<Field> fields;
    int size = 0, align = 4;
};

string fileName, base;
vector<string> errors;
vector<Symbol> syms;
vector<Scope> scopes;
vector<int> stk;
map<string, StructInfo> structs;
vector<string> structOrder;
vector<pair<string, int>> frames;
map<Node*, Type> types;

string curFunc;
Type curRet;
int loopDepth = 0, frameUsed = 0, frameMax = 0;
bool seenError = false;

// ---------- tree helpers ----------

string get(Node* n, string key) {
    for (auto& a : n->attrs) if (a.first == key) return a.second;
    return "";
}

void set(Node* n, string key, string val) {
    for (auto& a : n->attrs) if (a.first == key) { a.second = val; return; }
    if (key == "sym")
        for (size_t i = 0; i < n->attrs.size(); i++)
            if (n->attrs[i].first == "name") {
                n->attrs.insert(n->attrs.begin() + i + 1, {key, val});
                return;
            }
    n->attrs.push_back({key, val});
}

void error(Node* n, string msg) {
    errors.push_back(fileName + ":" + to_string(n->line) + ":" + to_string(n->col) +
                     ": error[semantic]: " + msg);
}

// ---------- types ----------

bool isBuiltin(string b) {
    return b == "int16" || b == "int32" || b == "uint16" || b == "uint32" || b == "real" || b == "char";
}
bool bad(Type t) { return t.base == "error"; }
bool scalar(Type t) { return !t.array && isBuiltin(t.base); }
bool isInt(Type t) { return scalar(t) && t.base != "real"; }
bool isStruct(Type t) { return structs.count(t.base) > 0; }

Type mk(string b) { Type t; t.base = b; return t; }

string str(Type t) {
    string s = t.base;
    if (t.array) s += t.size < 0 ? "[]" : "[" + to_string(t.size) + "]";
    return s;
}

Type elem(Type t) { t.array = false; t.size = 0; return t; }

Type promote(Type t) {
    if (t.base == "real" || t.base == "uint32") return mk(t.base);
    return mk("int32");
}

Type arith(Type a, Type b) {
    if (a.base == "real" || b.base == "real") return mk("real");
    if (a.base == "uint32" || b.base == "uint32") return mk("uint32");
    return mk("int32");
}

int baseSize(string b) {
    if (b == "char") return 1;
    if (b == "int16" || b == "uint16") return 2;
    if (structs.count(b)) return structs[b].size;
    return 4;
}

int sizeOf(Type t) {
    if (!t.array) return baseSize(t.base);
    if (t.size < 0) return 4;
    return baseSize(t.base) * t.size;
}

int lookup(string name);

Type parseType(string s, Node* n) {
    Type t;
    size_t b = s.find('[');
    t.base = s.substr(0, b);
    if (t.base != "khali" && !isBuiltin(t.base) && !structs.count(t.base)) {
        error(n, "unknown type '" + t.base + "'");
        return mk("error");
    }
    if (b == string::npos) return t;

    t.array = true;
    string inner = s.substr(b + 1, s.size() - b - 2);
    if (inner.empty()) { t.size = -1; return t; }
    if (isdigit(inner[0])) t.size = stoi(inner);
    else {
        int id = lookup(inner);
        if (id < 0 || syms[id].kind != "const" || !isInt(syms[id].type)) {
            error(n, "array size '" + inner + "' must be a number or a pakka integer");
            return mk("error");
        }
        t.size = stoi(syms[id].extra.substr(6));
    }
    if (t.size <= 0) {
        error(n, "array size must be positive");
        return mk("error");
    }
    return t;
}

// ---------- symbol table ----------

void enter(string owner) {
    Scope s{(int)scopes.size(), stk.empty() ? -1 : stk.back(), owner, {}};
    scopes.push_back(s);
    stk.push_back(s.id);
}

void leave() { stk.pop_back(); }

int lookup(string name) {
    for (int i = stk.size() - 1; i >= 0; i--) {
        auto& m = scopes[stk[i]].names;
        if (m.count(name)) return m[name];
    }
    return -1;
}

int declare(Node* n, Symbol s) {
    auto& m = scopes[stk.back()].names;
    if (m.count(s.name)) {
        error(n, "'" + s.name + "' is already declared in this scope");
        return -1;
    }
    s.id = syms.size();
    s.scope = stk.back();
    syms.push_back(s);
    scopes[stk.back()].names[s.name] = s.id;
    set(n, "sym", to_string(s.id));
    return s.id;
}

int allocLocal(int size) {
    frameUsed += (size + 3) / 4 * 4;
    frameMax = max(frameMax, frameUsed);
    return -frameUsed;
}

string signature(Type ret, vector<Type>& ps) {
    string s = str(ret) + "(";
    for (size_t i = 0; i < ps.size(); i++) s += (i ? "," : "") + str(ps[i]);
    return s + ")";
}

// ---------- expressions ----------

Type expr(Node* n, bool whole = false);

void convert(Node* parent, int i, Type to) {
    Node* k = parent->kids[i];
    Type from = types[k];
    if (bad(from) || bad(to)) return;
    if (!scalar(from) || !scalar(to)) {
        error(k, "cannot use " + str(from) + " as " + str(to));
        return;
    }
    if (str(from) == str(to)) return;
    Node* c = new Node{"Conv", {{"to", str(to)}, {"t", str(to)}}, k->line, k->col, {k}};
    parent->kids[i] = c;
    types[c] = to;
}

void condition(Node* parent, int i) {
    Type t = expr(parent->kids[i]);
    if (!bad(t) && !isInt(t)) error(parent->kids[i], "condition must be an integer or char, not " + str(t));
}

Type result(Node* n, Type t) {
    types[n] = t;
    if (!bad(t)) set(n, "t", str(t));
    return t;
}

Type literal(Node* n) {
    if (n->kind == "RealLit") return result(n, mk("real"));
    if (n->kind == "CharLit") return result(n, mk("char"));
    if (n->kind == "BoolLit") return result(n, mk("int32"));
    string v = get(n, "value");
    if (v[0] == '-') v = v.substr(1);
    if (v.size() > 10 || stoull(v) > 4294967295ULL) {
        error(n, "number " + v + " is too large");
        return result(n, mk("error"));
    }
    return result(n, mk(stoull(v) > 2147483647ULL ? "uint32" : "int32"));
}

Type call(Node* n, bool asValue) {
    string name = get(n, "name");
    int id = lookup(name);
    for (Node* a : n->kids) if (id < 0 || syms[id].kind != "func") expr(a, true);
    if (id < 0) { error(n, "function '" + name + "' is not declared"); return result(n, mk("error")); }
    Symbol& f = syms[id];
    if (f.kind != "func") { error(n, "'" + name + "' is not a function"); return result(n, mk("error")); }
    set(n, "sym", to_string(id));

    if (n->kids.size() != f.params.size()) {
        error(n, "'" + name + "' expects " + to_string(f.params.size()) + " argument(s), got " +
                 to_string(n->kids.size()));
        return result(n, f.type);
    }
    for (size_t i = 0; i < n->kids.size(); i++) {
        Type p = f.params[i];
        if (p.array) {
            Type a = expr(n->kids[i], true);
            if (!bad(a) && (!a.array || a.base != p.base))
                error(n->kids[i], "argument " + to_string(i + 1) + " must be an array of " + p.base);
        } else {
            expr(n->kids[i]);
            convert(n, i, p);
        }
    }
    if (asValue && f.type.base == "khali") {
        error(n, "'" + name + "' is khali and returns no value");
        return result(n, mk("error"));
    }
    return result(n, f.type);
}

Type expr(Node* n, bool whole) {
    string k = n->kind;

    if (k == "IntLit" || k == "RealLit" || k == "CharLit" || k == "BoolLit") return literal(n);
    if (k == "StrLit") {
        error(n, "a string can only be printed with likho");
        return result(n, mk("error"));
    }
    if (k == "Call") return call(n, true);

    if (k == "VarRef") {
        string name = get(n, "name");
        int id = lookup(name);
        if (id < 0) { error(n, "'" + name + "' is not declared"); return result(n, mk("error")); }
        Symbol& s = syms[id];
        if (s.kind == "func") { error(n, "function '" + name + "' used without ()"); return result(n, mk("error")); }
        if (s.kind == "struct") { error(n, "'" + name + "' is a struct type, not a variable"); return result(n, mk("error")); }
        if (s.kind == "const") {
            string v = s.extra.substr(6);
            n->kind = s.type.base == "real" ? "RealLit" : s.type.base == "char" ? "CharLit" : "IntLit";
            n->attrs = {{"value", v}};
            return result(n, s.type);
        }
        set(n, "sym", to_string(id));
        if (!whole && s.type.array) { error(n, "array '" + name + "' must be indexed here"); return result(n, mk("error")); }
        if (!whole && isStruct(s.type)) { error(n, "struct '" + name + "' can only be used through its fields"); return result(n, mk("error")); }
        return result(n, s.type);
    }

    if (k == "Index") {
        Type a = expr(n->kids[0], true);
        Type i = expr(n->kids[1]);
        if (!bad(i)) {
            if (!isInt(i)) error(n->kids[1], "array index must be an integer");
            else convert(n, 1, mk("int32"));
        }
        if (bad(a)) return result(n, a);
        if (!a.array) { error(n, "only an array can be indexed"); return result(n, mk("error")); }
        Type e = elem(a);
        if (!whole && isStruct(e)) { error(n, "a struct can only be used through its fields"); return result(n, mk("error")); }
        return result(n, e);
    }

    if (k == "Member") {
        Type s = expr(n->kids[0], true);
        if (bad(s)) return result(n, s);
        if (s.array || !isStruct(s)) { error(n, "'.' needs a struct"); return result(n, mk("error")); }
        string f = get(n, "name");
        for (Field& fl : structs[s.base].fields)
            if (fl.name == f) {
                if (!whole && fl.type.array) { error(n, "array '" + f + "' must be indexed here"); return result(n, mk("error")); }
                return result(n, fl.type);
            }
        error(n, "struct " + s.base + " has no field '" + f + "'");
        return result(n, mk("error"));
    }

    if (k == "UnOp") {
        Type t = expr(n->kids[0]);
        if (bad(t)) return result(n, t);
        if (get(n, "op") == "!") {
            if (!isInt(t)) { error(n, "'!' needs an integer or char"); return result(n, mk("error")); }
            return result(n, mk("int32"));
        }
        if (!scalar(t)) { error(n, "'-' needs a number"); return result(n, mk("error")); }
        Type r = promote(t);
        convert(n, 0, r);
        return result(n, r);
    }

    if (k == "BinOp") {
        string op = get(n, "op");
        Type l = expr(n->kids[0]), r = expr(n->kids[1]);
        if (bad(l) || bad(r)) return result(n, mk("error"));

        if (op == "&&" || op == "||") {
            if (!isInt(l) || !isInt(r)) { error(n, "'" + op + "' needs integer or char operands"); return result(n, mk("error")); }
            return result(n, mk("int32"));
        }
        if (!scalar(l) || !scalar(r)) { error(n, "'" + op + "' needs numbers"); return result(n, mk("error")); }
        Type c = arith(l, r);
        if (op == "%" && c.base == "real") { error(n, "'%' needs integers"); return result(n, mk("error")); }
        convert(n, 0, c);
        convert(n, 1, c);
        if (op == "+" || op == "-" || op == "*" || op == "/" || op == "%") return result(n, c);
        return result(n, mk("int32"));
    }

    error(n, "unexpected node " + k);
    return result(n, mk("error"));
}

bool assignable(Node* n) {
    if (n->kind == "VarRef") {
        int id = lookup(get(n, "name"));
        if (id >= 0 && syms[id].kind == "const") { error(n, "cannot change pakka '" + get(n, "name") + "'"); return false; }
    }
    return true;
}

// ---------- statements ----------

void block(Node* n);

void localDecl(Node* n) {
    Type t = parseType(get(n, "type"), n);
    if (!n->kids.empty()) {
        expr(n->kids[0]);
        if (isStruct(t)) error(n, "a struct cannot have an initializer");
        else convert(n, 0, t);
    }
    if (bad(t)) return;
    Symbol s;
    s.name = get(n, "name");
    s.kind = "var";
    s.type = t;
    s.storage = "local";
    s.size = sizeOf(t);
    s.offset = allocLocal(s.size);
    s.asmName = s.name + "_" + to_string(stk.back());
    declare(n, s);
}

void stmt(Node* n) {
    string k = n->kind;

    if (k == "Assign") {
        if (!assignable(n->kids[0])) return;
        Type t = expr(n->kids[0]);
        expr(n->kids[1]);
        if (!bad(t)) convert(n, 1, t);
    }
    else if (k == "If") {
        condition(n, 0);
        block(n->kids[1]);
        if (n->kids.size() > 2) {
            if (n->kids[2]->kind == "If") stmt(n->kids[2]);
            else block(n->kids[2]);
        }
    }
    else if (k == "While") {
        condition(n, 0);
        loopDepth++;
        block(n->kids[1]);
        loopDepth--;
    }
    else if (k == "Break" || k == "Continue") {
        if (loopDepth == 0) error(n, string(k == "Break" ? "nikal" : "aage") + " must be inside jabtak");
    }
    else if (k == "Return") {
        if (curRet.base == "khali") {
            if (!n->kids.empty()) error(n, "'" + curFunc + "' is khali and cannot return a value");
        } else if (n->kids.empty()) error(n, "'" + curFunc + "' must return a value of type " + str(curRet));
        else {
            expr(n->kids[0]);
            convert(n, 0, curRet);
        }
    }
    else if (k == "Print") {
        for (Node* item : n->kids) {
            if (item->kind == "StrLit") { result(item, mk("string")); continue; }
            Type t = expr(item, true);
            if (bad(t)) continue;
            if (isStruct(t) || (t.array && t.base != "char"))
                error(item, "likho can print numbers, chars, strings and char arrays only");
        }
    }
    else if (k == "Read") {
        for (Node* item : n->kids) {
            if (!assignable(item)) continue;
            Type t = expr(item, true);
            if (bad(t)) continue;
            if (isStruct(t) || (t.array && t.base != "char"))
                error(item, "parho can read into numbers, chars and char arrays only");
        }
    }
    else if (k == "CallStmt") call(n, false);
    else error(n, "unexpected statement " + k);
}

void block(Node* n) {
    enter(curFunc);
    int saved = frameUsed;
    for (Node* k : n->kids) {
        if (k->kind == "VarDecl") localDecl(k);
        else stmt(k);
    }
    frameUsed = saved;
    leave();
}

// ---------- global level ----------

string literalText(Node* n) {
    if (n->kind == "BoolLit") return get(n, "value") == "sach" ? "1" : "0";
    if (n->kind == "UnOp") return "-" + get(n->kids[0], "value");
    return get(n, "value");
}

bool isLiteral(Node* n) {
    if (n->kind == "UnOp" && get(n, "op") == "-")
        return n->kids[0]->kind == "IntLit" || n->kids[0]->kind == "RealLit";
    return n->kind == "IntLit" || n->kind == "RealLit" || n->kind == "CharLit" || n->kind == "BoolLit";
}

void constDecl(Node* n) {
    Type t = parseType(get(n, "type"), n);
    Node* lit = n->kids[0];
    expr(lit);
    string v = literalText(lit);
    string lk = lit->kind;
    bool ok = (t.base == "real" && (lk == "IntLit" || lk == "RealLit")) ||
              (t.base == "char" && lk == "CharLit") ||
              (isInt(t) && t.base != "char" && (lk == "IntLit" || lk == "BoolLit"));
    if (!ok) error(lit, "value does not fit a pakka " + str(t));
    if (bad(t)) return;
    Symbol s;
    s.name = get(n, "name");
    s.kind = "const";
    s.type = t;
    s.storage = "none";
    s.size = sizeOf(t);
    s.asmName = s.name;
    s.extra = "value=" + v;
    declare(n, s);
}

void structDef(Node* n) {
    string name = get(n, "name");
    StructInfo info;
    int off = 0;
    for (Node* f : n->kids) {
        Type t = parseType(get(f, "type"), f);
        for (Field& x : info.fields)
            if (x.name == get(f, "name")) error(f, "field '" + x.name + "' appears twice");
        int a = baseSize(t.base);
        off = (off + a - 1) / a * a;
        int sz = sizeOf(t);
        info.fields.push_back({get(f, "name"), t, off, sz});
        off += sz;
    }
    info.size = (off + 3) / 4 * 4;
    Symbol s;
    s.name = name;
    s.kind = "struct";
    s.type = mk(name);
    s.storage = "none";
    s.asmName = name;
    if (declare(n, s) >= 0) {
        structs[name] = info;
        structOrder.push_back(name);
        syms.back().size = info.size;
    }
}

int existingGlobal(string name) {
    auto& m = scopes[0].names;
    return m.count(name) ? m[name] : -1;
}

void externDecl(Node* n) {
    Symbol s;
    s.name = get(n, "name");
    s.type = parseType(get(n, "type"), n);
    s.storage = "extern";
    if (get(n, "func") == "yes") {
        s.kind = "func";
        for (Node* p : n->kids) s.params.push_back(parseType(get(p, "type"), p));
        s.asmName = s.name == "markazi" ? "main" : "_f_" + s.name;
        string ps;
        for (size_t i = 0; i < s.params.size(); i++) ps += (i ? "," : "") + str(s.params[i]);
        s.extra = "params=" + ps;
    } else {
        s.kind = "var";
        s.size = sizeOf(s.type);
        s.asmName = "_v_" + s.name;
    }
    int old = existingGlobal(s.name);
    if (old >= 0 && syms[old].kind == s.kind &&
        signature(syms[old].type, syms[old].params) == signature(s.type, s.params)) {
        set(n, "sym", to_string(old));
        return;
    }
    declare(n, s);
}

void globalVar(Node* n) {
    Type t = parseType(get(n, "type"), n);
    string value;
    if (!n->kids.empty()) {
        Node* init = n->kids[0];
        if (!isLiteral(init)) error(init, "a global can only be set to a literal");
        else {
            value = literalText(init);
            expr(init);
            if (isStruct(t)) error(n, "a struct cannot have an initializer");
            else convert(n, 0, t);
        }
    }
    if (bad(t)) return;
    string name = get(n, "name");
    int old = existingGlobal(name);
    if (old >= 0 && syms[old].kind == "var" && syms[old].storage == "extern" && str(syms[old].type) == str(t)) {
        syms[old].storage = "global";
        if (!value.empty()) syms[old].extra = "value=" + value;
        set(n, "sym", to_string(old));
        return;
    }
    Symbol s;
    s.name = name;
    s.kind = "var";
    s.type = t;
    s.storage = "global";
    s.size = sizeOf(t);
    s.asmName = "_v_" + name;
    if (!value.empty()) s.extra = "value=" + value;
    declare(n, s);
}

void funcDef(Node* n) {
    string name = get(n, "name");
    Type ret = parseType(get(n, "type"), n);
    vector<Type> ps;
    vector<Node*> pnodes;
    Node* body = nullptr;
    for (Node* k : n->kids) {
        if (k->kind == "Param") {
            ps.push_back(parseType(get(k, "type"), k));
            pnodes.push_back(k);
        } else body = k;
    }

    if (name == "markazi" && (ret.base != "khali" || !ps.empty()))
        error(n, "markazi must be 'khali markazi()' with no parameters");

    int old = existingGlobal(name);
    if (old >= 0 && syms[old].kind == "func" && syms[old].storage == "extern") {
        if (signature(syms[old].type, syms[old].params) != signature(ret, ps))
            error(n, "'" + name + "' does not match its bahar declaration");
        syms[old].storage = "global";
        set(n, "sym", to_string(old));
    } else {
        Symbol s;
        s.name = name;
        s.kind = "func";
        s.type = ret;
        s.params = ps;
        s.storage = "global";
        s.asmName = name == "markazi" ? "main" : "_f_" + name;
        string list;
        for (size_t i = 0; i < ps.size(); i++) list += (i ? "," : "") + str(ps[i]);
        s.extra = "params=" + list;
        declare(n, s);
    }

    curFunc = name;
    curRet = ret;
    loopDepth = frameUsed = frameMax = 0;
    enter(name);
    for (size_t i = 0; i < pnodes.size(); i++) {
        if (bad(ps[i])) continue;
        Symbol s;
        s.name = get(pnodes[i], "name");
        s.kind = "param";
        s.type = ps[i];
        s.storage = "param";
        s.offset = 8 + 4 * i;
        s.size = 4;
        s.asmName = s.name + "_" + to_string(stk.back());
        declare(pnodes[i], s);
    }
    block(body);
    leave();
    frames.push_back({name, frameMax});
}

void program(Node* root) {
    enter("global");
    for (Node* n : root->kids) {
        if (n->kind == "ConstDecl") constDecl(n);
        else if (n->kind == "StructDef") structDef(n);
        else if (n->kind == "ExternDecl") externDecl(n);
        else if (n->kind == "VarDecl") globalVar(n);
        else if (n->kind == "FuncDef") funcDef(n);
    }
    leave();
}

// ---------- input / output ----------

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
    if (line.rfind("#CITU AST 1 ", 0) != 0) { cerr << path << " is not a C_ITU AST file\n"; exit(1); }
    fileName = line.substr(12);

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

void writeTree(ostream& out, Node* n, int depth) {
    out << string(depth * 2, ' ') << n->kind;
    for (auto& a : n->attrs) out << ' ' << a.first << '=' << a.second;
    out << " @" << n->line << ':' << n->col << '\n';
    for (Node* k : n->kids) writeTree(out, k, depth + 1);
}

void writeSym(ostream& out) {
    out << "#CITU SYM 1 " << fileName << "\n[STRUCTS]\n";
    for (string& name : structOrder) {
        StructInfo& s = structs[name];
        out << name << '\t' << s.size << '\t' << s.align << '\n';
        for (Field& f : s.fields)
            out << '\t' << f.name << '\t' << str(f.type) << '\t' << f.offset << '\t' << f.size << '\n';
    }
    out << "[SCOPES]\n";
    for (Scope& s : scopes) out << s.id << '\t' << s.parent << '\t' << s.owner << '\n';
    out << "[SYMBOLS]\n";
    for (Symbol& s : syms) {
        bool hasOffset = s.storage == "local" || s.storage == "param";
        out << s.id << '\t' << s.name << '\t' << s.kind << '\t' << str(s.type) << '\t' << s.scope << '\t'
            << s.storage << '\t' << (hasOffset ? to_string(s.offset) : "-") << '\t' << s.size << '\t'
            << s.asmName;
        if (!s.extra.empty()) out << '\t' << s.extra;
        out << '\n';
    }
    out << "[FRAMES]\n";
    for (auto& f : frames) out << f.first << '\t' << f.second << '\n';
}

int main(int argc, char* argv[]) {
    if (argc < 2) {
        cout << "usage: ./semantic outputs/<file>.ast\n";
        return 1;
    }
    string path = argv[1];
    base = path.substr(path.find_last_of('/') + 1);
    base = base.substr(0, base.find('.'));

    Node* root = readTree(path);
    program(root);

    filesystem::create_directories("outputs");
    string out = "outputs/" + base;
    if (!errors.empty()) {
        string text;
        for (string& e : errors) text += e + "\n";
        cerr << text;
        ofstream(out + ".err") << text;
        filesystem::remove(out + ".sym");
        filesystem::remove(out + ".sast");
        return 1;
    }

    ofstream sym(out + ".sym");
    writeSym(sym);
    ofstream sast(out + ".sast");
    sast << "#CITU SAST 1 " << fileName << "\n";
    writeTree(sast, root, 0);
    filesystem::remove(out + ".err");
    cout << "semantic: wrote " << out << ".sym and " << out << ".sast\n";
    return 0;
}
