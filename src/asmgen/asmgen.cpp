// asmgen.cpp - Code gen 2: three-address code -> NASM x86 (32-bit)
// Usage:   ./asmgen outputs/prog.tac   (also reads outputs/prog.sym)   ->   outputs/prog.asm

#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <map>
using namespace std;

struct Var {
    string type, storage;
    int offset = 0;
};

string fileName;
map<string, Var> vars;
map<string, int> structSize;
map<string, string> floats;
map<int, string> strFormats;
vector<string> out;
int localBytes = 0;

void emit(string s) { out.push_back("    " + s); }

vector<string> words(string line) {
    vector<string> w;
    stringstream ss(line);
    string s;
    while (ss >> s) w.push_back(s);
    return w;
}

// ---------- operands ----------

bool isConst(string op) { return isdigit(op[0]) || (op[0] == '-' && op.size() > 1); }
bool isTemp(string op) { return op[0] == 't' && op.size() > 1 && isdigit(op[1]); }

string loc(string op) {
    if (isTemp(op)) return "[ebp-" + to_string(localBytes + 4 * (stoi(op.substr(1)) + 1)) + "]";
    Var& v = vars[op];
    if (v.storage == "local" || v.storage == "param") {
        int o = v.offset;
        return o < 0 ? "[ebp-" + to_string(-o) + "]" : "[ebp+" + to_string(o) + "]";
    }
    return "[" + op + "]";
}

string floatLabel(string value) {
    if (value.find('.') == string::npos) value += ".0";
    if (!floats.count(value)) floats[value] = "flt" + to_string(floats.size());
    return floats[value];
}

void loadInt(string op, string reg = "eax") {
    if (isConst(op)) { emit("mov " + reg + ", " + op); return; }
    string t = isTemp(op) ? "int32" : vars[op].type;
    if (t.find('[') != string::npos) t = "int32";
    if (t == "char") emit("movsx " + reg + ", byte " + loc(op));
    else if (t == "int16") emit("movsx " + reg + ", word " + loc(op));
    else if (t == "uint16") emit("movzx " + reg + ", word " + loc(op));
    else emit("mov " + reg + ", dword " + loc(op));
}

void loadFloat(string op, string reg = "xmm0") {
    if (isConst(op)) emit("movss " + reg + ", [" + floatLabel(op) + "]");
    else emit("movss " + reg + ", dword " + loc(op));
}

void storeInt(string dest, string type) {
    if (isTemp(dest) || type == "i32" || type == "u32" || type == "ptr") emit("mov dword " + loc(dest) + ", eax");
    else if (type == "i8") emit("mov byte " + loc(dest) + ", al");
    else emit("mov word " + loc(dest) + ", ax");
}

void storeFloat(string dest) { emit("movss dword " + loc(dest) + ", xmm0"); }

void callC(string func, string fmt, string arg2) {
    emit("sub esp, 16");
    emit("mov dword [esp], " + fmt);
    if (!arg2.empty()) emit("mov dword [esp+4], " + arg2);
    emit("call " + func);
    emit("add esp, 16");
}

// ---------- instructions ----------

string setcc(string op, bool isUnsigned) {
    if (op == "=") return "sete";
    if (op == "!=") return "setne";
    if (op == "<") return isUnsigned ? "setb" : "setl";
    if (op == ">") return isUnsigned ? "seta" : "setg";
    if (op == "<=") return isUnsigned ? "setbe" : "setle";
    return isUnsigned ? "setae" : "setge";
}

bool isCompare(string op) {
    return op == "=" || op == "!=" || op == "<" || op == ">" || op == "<=" || op == ">=";
}

void binary(string x, string a, string op, string b, string t) {
    if (t == "f32") {
        loadFloat(a, "xmm0");
        loadFloat(b, "xmm1");
        if (isCompare(op)) {
            emit("comiss xmm0, xmm1");
            emit(setcc(op, true) + " al");
            emit("movzx eax, al");
            storeInt(x, "i32");
            return;
        }
        string ins = op == "+" ? "addss" : op == "-" ? "subss" : op == "*" ? "mulss" : "divss";
        emit(ins + " xmm0, xmm1");
        storeFloat(x);
        return;
    }
    bool u = t == "u32";
    loadInt(a, "eax");
    loadInt(b, "ecx");
    if (isCompare(op)) {
        emit("cmp eax, ecx");
        emit(setcc(op, u) + " al");
        emit("movzx eax, al");
        storeInt(x, "i32");
        return;
    }
    if (op == "+") emit("add eax, ecx");
    else if (op == "-") emit("sub eax, ecx");
    else if (op == "*") emit("imul eax, ecx");
    else {
        if (u) { emit("xor edx, edx"); emit("div ecx"); }
        else { emit("cdq"); emit("idiv ecx"); }
        if (op == "%") emit("mov eax, edx");
    }
    storeInt(x, t);
}

void convert(string x, string y, string from, string to) {
    if (from == to) {
        if (to == "f32") { loadFloat(y); storeFloat(x); }
        else { loadInt(y); storeInt(x, to); }
        return;
    }
    if (to == "f32") {
        loadInt(y);
        if (from == "u32") {
            emit("push 0");
            emit("push eax");
            emit("fild qword [esp]");
            emit("fstp dword [esp]");
            emit("movss xmm0, [esp]");
            emit("add esp, 8");
        } else emit("cvtsi2ss xmm0, eax");
        storeFloat(x);
        return;
    }
    if (from == "f32") {
        loadFloat(y);
        emit("cvttss2si eax, xmm0");
    } else loadInt(y);
    if (isTemp(x)) {
        if (to == "i8") emit("movsx eax, al");
        else if (to == "i16") emit("movsx eax, ax");
        else if (to == "u16") emit("movzx eax, ax");
    }
    storeInt(x, to);
}

string width(string t) {
    if (t == "i8") return "byte";
    if (t == "i16" || t == "u16") return "word";
    return "dword";
}

vector<pair<string, string>> pendingParams;

void instruction(vector<string> w, string funcName) {
    string first = w[0];

    if (first.back() == ':') { out.push_back("." + first); return; }
    if (first == "goto") { emit("jmp ." + w[1]); return; }
    if (first == "iffalse" || first == "iftrue") {
        loadInt(w[1]);
        emit("cmp eax, 0");
        emit(string(first == "iffalse" ? "je ." : "jne .") + w[3]);
        return;
    }
    if (first == "param") { pendingParams.push_back({w[1], w[3]}); return; }
    if (first == "call") {
        int n = stoi(w[2]);
        int pad = (16 - (4 * n) % 16) % 16;
        if (pad) emit("sub esp, " + to_string(pad));
        for (auto& [op, t] : pendingParams) {
            if (t == "f32") {
                if (isConst(op)) emit("push dword [" + floatLabel(op) + "]");
                else emit("push dword " + loc(op));
            } else {
                loadInt(op);
                emit("push eax");
            }
        }
        pendingParams.clear();
        emit("call " + w[1]);
        if (4 * n + pad) emit("add esp, " + to_string(4 * n + pad));
        return;
    }
    if (first == "ret") {
        if (w.size() > 1) {
            if (w[3] == "f32") loadFloat(w[1]);
            else loadInt(w[1]);
        } else if (funcName == "main") emit("mov eax, 0");
        emit("mov esp, ebp");
        emit("pop ebp");
        emit("ret");
        return;
    }
    if (first == "print") {
        string t = w[3];
        if (t == "f32") {
            loadFloat(w[1]);
            emit("cvtss2sd xmm0, xmm0");
            emit("sub esp, 16");
            emit("mov dword [esp], fmt_g");
            emit("movsd [esp+4], xmm0");
            emit("call printf");
            emit("add esp, 16");
            return;
        }
        loadInt(w[1]);
        string fmt = t == "i8" ? "fmt_c" : (t == "u16" || t == "u32") ? "fmt_u" : "fmt_d";
        callC("printf", fmt, "eax");
        return;
    }
    if (first == "printstr") {
        if (w[1].rfind("str", 0) == 0) callC("printf", "fmt_s", w[1]);
        else { loadInt(w[1]); callC("printf", "fmt_s", "eax"); }
        return;
    }
    if (first == "read" || first == "readstr") {
        callC("fflush", "0", "");
        if (first == "readstr") {
            int n = stoi(w[2]) - 1;
            strFormats[n] = "in_s" + to_string(n);
            loadInt(w[1]);
            callC("scanf", strFormats[n], "eax");
            return;
        }
        string t = w[3];
        string fmt = t == "i8" ? "in_c" : t == "i16" ? "in_hd" : t == "u16" ? "in_hu" :
                     t == "u32" ? "in_u" : t == "f32" ? "in_f" : "in_d";
        if (isTemp(w[1])) emit("mov dword " + loc(w[1]) + ", 0");
        emit("lea eax, " + loc(w[1]));
        callC("scanf", fmt, "eax");
        return;
    }
    if (first == "store") {
        string p = w[1], off = w[2], y = w[3], t = w[5];
        if (t == "f32") {
            loadFloat(y);
            emit("movd eax, xmm0");
        } else loadInt(y);
        loadInt(p, "edx");
        string reg = t == "i8" ? "al" : (t == "i16" || t == "u16") ? "ax" : "eax";
        emit("mov " + width(t) + " [edx+" + off + "], " + reg);
        return;
    }

    string x = w[0];
    if (w[2] == "addr") {
        emit("lea eax, " + loc(w[3]));
        storeInt(x, "ptr");
        return;
    }
    if (w[2] == "call") {
        instruction({"call", w[3], w[4]}, funcName);
        if (w[6] == "f32") storeFloat(x);
        else storeInt(x, w[6]);
        return;
    }
    if (w[2] == "load") {
        string p = w[3], off = w[4], t = w[6];
        loadInt(p, "edx");
        string addr = "[edx+" + off + "]";
        if (t == "i8") emit("movsx eax, byte " + addr);
        else if (t == "i16") emit("movsx eax, word " + addr);
        else if (t == "u16") emit("movzx eax, word " + addr);
        else emit("mov eax, dword " + addr);
        storeInt(x, "i32");
        return;
    }
    if (w[2] == "conv") {
        string types = w[4];
        size_t arrow = types.find("->");
        convert(x, w[3], types.substr(0, arrow), types.substr(arrow + 2));
        return;
    }
    if (w[2] == "neg" || w[2] == "not") {
        string t = w[5];
        if (w[2] == "neg" && t == "f32") {
            loadFloat(w[3], "xmm1");
            emit("xorps xmm0, xmm0");
            emit("subss xmm0, xmm1");
            storeFloat(x);
            return;
        }
        loadInt(w[3]);
        if (w[2] == "neg") emit("neg eax");
        else {
            emit("cmp eax, 0");
            emit("sete al");
            emit("movzx eax, al");
        }
        storeInt(x, w[2] == "neg" ? t : "i32");
        return;
    }
    if (w.size() == 7) {
        binary(x, w[2], w[3], w[4], w[6]);
        return;
    }
    string t = w[4];
    if (t == "f32") { loadFloat(w[2]); storeFloat(x); }
    else { loadInt(w[2]); storeInt(x, t); }
}

// ---------- functions ----------

void function(vector<string>& header, vector<string>& body) {
    string name = header[1];
    localBytes = stoi(header[3].substr(7));

    int maxTemp = -1;
    for (string& line : body)
        for (string& w : words(line))
            if (isTemp(w)) maxTemp = max(maxTemp, stoi(w.substr(1)));

    int frame = localBytes + 4 * (maxTemp + 1);
    frame = (frame + 8 + 15) / 16 * 16 - 8;

    out.push_back("");
    out.push_back(name + ":");
    emit("push ebp");
    emit("mov ebp, esp");
    emit("sub esp, " + to_string(frame));
    for (string& line : body) {
        out.push_back("    ; " + line.substr(line.find_first_not_of(' ')));
        instruction(words(line), name);
    }
}

// ---------- input ----------

int typeSize(string t) {
    size_t b = t.find('[');
    string base = t.substr(0, b);
    int s = base == "char" ? 1 : (base == "int16" || base == "uint16") ? 2 :
            structSize.count(base) ? structSize[base] : 4;
    if (b != string::npos) s *= stoi(t.substr(b + 1));
    return s;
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
    string line, section;
    getline(in, line);
    while (getline(in, line)) {
        if (line.empty()) continue;
        if (line[0] == '[') { section = line; continue; }
        vector<string> f = split(line);
        if (section == "[STRUCTS]" && line[0] != '\t') structSize[f[0]] = stoi(f[1]);
        if (section == "[SYMBOLS]" && (f[2] == "var" || f[2] == "param")) {
            Var v;
            v.type = f[3];
            v.storage = f[5];
            if (f[6] != "-") v.offset = stoi(f[6]);
            vars[f[8]] = v;
        }
    }
}

int main(int argc, char* argv[]) {
    if (argc < 2) {
        cout << "usage: ./asmgen outputs/<file>.tac\n";
        return 1;
    }
    string path = argv[1];
    string dir = path.substr(0, path.find_last_of('/') + 1);
    string base = path.substr(path.find_last_of('/') + 1);
    base = base.substr(0, base.find('.'));

    ifstream in(path);
    if (!in) { cerr << "cannot open " << path << "\n"; return 1; }
    string line;
    getline(in, line);
    if (line.rfind("#CITU TAC 1 ", 0) != 0) { cerr << path << " is not a C_ITU TAC file\n"; return 1; }
    fileName = line.substr(12);
    readSym(dir + base + ".sym");

    vector<string> data, bss, externs, globals;
    vector<string> header, body;
    bool inFunc = false;

    while (getline(in, line)) {
        if (line.empty() || line[0] == '#') continue;
        vector<string> w = words(line);
        if (w[0] == ".string") {
            string text = line.substr(line.find('"') + 1, line.rfind('"') - line.find('"') - 1), safe;
            for (char c : text) safe += c == '`' ? string("\\`") : string(1, c);
            data.push_back(w[1] + ": db `" + safe + "`, 0");
        }
        else if (w[0] == ".extern") externs.push_back(w[1]);
        else if (w[0] == ".global") {
            globals.push_back(w[1]);
            string t = w[2], v = w[3];
            if (t.find('[') != string::npos || structSize.count(t))
                bss.push_back(w[1] + ": resb " + to_string(typeSize(t)));
            else if (t == "real") data.push_back(w[1] + ": dd " + (v.find('.') == string::npos ? v + ".0" : v));
            else data.push_back(w[1] + ": " + (t == "char" ? "db " : (t == "int16" || t == "uint16") ? "dw " : "dd ") + v);
        }
        else if (w[0] == ".func") { header = w; body.clear(); inFunc = true; globals.push_back(w[1]); }
        else if (w[0] == ".endfunc") { function(header, body); inFunc = false; }
        else if (inFunc) body.push_back(line);
    }

    string outFile = dir + base + ".asm";
    ofstream o(outFile);
    o << "; CITU ASM 1 " << fileName << "\n";
    o << "section .data\n";
    o << "fmt_d: db \"%d\", 0\nfmt_u: db \"%u\", 0\nfmt_c: db \"%c\", 0\nfmt_g: db \"%g\", 0\nfmt_s: db \"%s\", 0\n";
    o << "in_d: db \"%d\", 0\nin_u: db \"%u\", 0\nin_hd: db \"%hd\", 0\nin_hu: db \"%hu\", 0\nin_c: db \" %c\", 0\nin_f: db \"%f\", 0\n";
    for (auto& [n, label] : strFormats) o << label << ": db \"%" << n << "s\", 0\n";
    for (auto& [value, label] : floats) o << label << ": dd " << value << "\n";
    o << "align 4\n";
    for (string& d : data) o << d << "\n";
    o << "\nsection .bss\nalignb 4\n";
    for (string& b : bss) o << b << "\nalignb 4\n";
    o << "\nsection .note.GNU-stack noalloc noexec nowrite progbits\n";
    o << "\nsection .text\nextern printf, scanf, fflush\n";
    for (string& e : externs) o << "extern " << e << "\n";
    for (string& g : globals) o << "global " << g << "\n";
    for (string& l : out) o << l << "\n";
    cout << "asmgen: wrote " << outFile << "\n";
    return 0;
}
