// opt1.cpp - Optimizer 1: machine-independent optimizations on three-address code
// Usage:   ./opt1 outputs/prog.tac   ->   outputs/prog.opt.tac

#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <map>
#include <set>
#include <cstdint>
#include <cmath>
using namespace std;

typedef vector<string> Line;

Line words(string s) {
    Line w;
    stringstream ss(s);
    string x;
    while (ss >> x) w.push_back(x);
    return w;
}

string join(Line& w) {
    string s;
    for (size_t i = 0; i < w.size(); i++) s += (i ? " " : "") + w[i];
    return s;
}

bool isTemp(string s) { return s.size() > 1 && s[0] == 't' && isdigit(s[1]); }
bool isConst(string s) { return isdigit(s[0]) || (s[0] == '-' && s.size() > 1 && isdigit(s[1])); }
bool isIntConst(string s) { return isConst(s) && s.find('.') == string::npos; }
bool isLabel(Line& w) { return w[0].back() == ':'; }
bool isJump(Line& w) { return w[0] == "goto" || w[0] == "ret"; }

string target(Line& w) {
    if (w[0] == "goto") return w[1];
    if (w[0] == "iffalse" || w[0] == "iftrue") return w[3];
    return "";
}

string dest(Line& w) {
    if (w.size() > 2 && w[1] == "=") return w[0];
    return "";
}

bool isPure(Line& w) { return !dest(w).empty() && w[2] != "call"; }

bool isBinary(Line& w) { return w.size() == 7 && w[1] == "=" && w[5] == ":"; }

vector<int> operandPositions(Line& w) {
    if (isLabel(w) || w[0] == "goto") return {};
    if (w[0] == "iffalse" || w[0] == "iftrue" || w[0] == "param" || w[0] == "print" || w[0] == "printstr") return {1};
    if (w[0] == "ret") return w.size() > 1 ? vector<int>{1} : vector<int>{};
    if (w[0] == "read") return {};
    if (w[0] == "readstr") return {1};
    if (w[0] == "store") return {1, 3};
    if (dest(w).empty()) return {};
    if (w[2] == "addr" || w[2] == "call") return {};
    if (w[2] == "load" || w[2] == "conv" || w[2] == "neg" || w[2] == "not") return {3};
    if (isBinary(w)) return {2, 4};
    return {2};
}

// ---------- constant folding ----------

string fold(string a, string op, string b, string t) {
    if (!isIntConst(a) || !isIntConst(b) || t == "f32" || t == "ptr") return "";
    bool u = t == "u32";
    long long x = stoll(a), y = stoll(b);
    if (u) { x = (uint32_t)x; y = (uint32_t)y; }
    if ((op == "/" || op == "%") && y == 0) return "";
    long long r;
    if (op == "+") r = x + y;
    else if (op == "-") r = x - y;
    else if (op == "*") r = x * y;
    else if (op == "/") r = x / y;
    else if (op == "%") r = x % y;
    else if (op == "=") return x == y ? "1" : "0";
    else if (op == "!=") return x != y ? "1" : "0";
    else if (op == "<") return x < y ? "1" : "0";
    else if (op == ">") return x > y ? "1" : "0";
    else if (op == "<=") return x <= y ? "1" : "0";
    else if (op == ">=") return x >= y ? "1" : "0";
    else return "";
    return u ? to_string((uint32_t)r) : to_string((int32_t)r);
}

string convertConst(string v, string from, string to) {
    if (!isConst(v)) return "";
    if (to == "f32") {
        if (from == "f32") return v;
        return v + ".0";
    }
    long long x = from == "f32" ? (long long)trunc(stod(v)) : stoll(v);
    if (to == "i8") return to_string((int8_t)x);
    if (to == "i16") return to_string((int16_t)x);
    if (to == "u16") return to_string((uint16_t)x);
    if (to == "u32") return to_string((uint32_t)x);
    return to_string((int32_t)x);
}

int constantFolding(vector<Line>& code) {
    int n = 0;
    for (Line& w : code) {
        if (dest(w).empty()) continue;
        string r;
        if (isBinary(w)) {
            r = fold(w[2], w[3], w[4], w[6]);
            if (r.empty() && (w[6] == "i32" || w[6] == "u32")) {
                if ((w[3] == "+" || w[3] == "-") && w[4] == "0") r = w[2];
                else if (w[3] == "+" && w[2] == "0") r = w[4];
                else if (w[3] == "*" && w[4] == "1") r = w[2];
                else if (w[3] == "*" && w[2] == "1") r = w[4];
            }
            if (!r.empty()) { w = {w[0], "=", r, ":", w[6]}; n++; }
        }
        else if ((w[2] == "neg" || w[2] == "not") && isIntConst(w[3]) && w[5] != "f32") {
            long long x = stoll(w[3]);
            string t = w[5];
            r = w[2] == "not" ? (x == 0 ? "1" : "0") : t == "u32" ? to_string((uint32_t)(-x)) : to_string((int32_t)(-x));
            w = {w[0], "=", r, ":", w[2] == "not" ? "i32" : t};
            n++;
        }
        else if (w[2] == "conv") {
            size_t a = w[4].find("->");
            string from = w[4].substr(0, a), to = w[4].substr(a + 2);
            r = convertConst(w[3], from, to);
            if (!r.empty()) { w = {w[0], "=", r, ":", to}; n++; }
        }
    }
    return n;
}

// ---------- propagation ----------

map<string, int> definitions(vector<Line>& code) {
    map<string, int> defs;
    for (Line& w : code) {
        string d = dest(w);
        if (isTemp(d)) defs[d]++;
        if (w[0] == "read" && isTemp(w[1])) defs[w[1]]++;
    }
    return defs;
}

void replaceUses(vector<Line>& code, string from, string to) {
    for (Line& w : code)
        for (int p : operandPositions(w))
            if (w[p] == from) w[p] = to;
}

int constantPropagation(vector<Line>& code) {
    int n = 0;
    map<string, int> defs = definitions(code);
    for (size_t i = 0; i < code.size(); i++) {
        Line& w = code[i];
        string d = dest(w);
        if (isTemp(d) && defs[d] == 1 && w.size() == 5 && isConst(w[2])) {
            replaceUses(code, d, w[2]);
            n++;
        }
    }
    return n;
}

int copyPropagation(vector<Line>& code) {
    int n = 0;
    map<string, int> uses;
    for (Line& w : code)
        for (int p : operandPositions(w))
            if (isTemp(w[p])) uses[w[p]]++;
    map<string, int> defs = definitions(code);

    for (size_t i = 0; i + 1 < code.size(); i++) {
        Line& a = code[i];
        Line& b = code[i + 1];
        string t = dest(a);
        if (!isTemp(t) || defs[t] != 1 || uses[t] != 1) continue;
        if (b.size() != 5 || dest(b).empty() || b[2] != t) continue;
        if (a.back() != b.back() && !(a[2] == "conv" && a[4].substr(a[4].find("->") + 2) == b.back())) continue;
        a[0] = b[0];
        code.erase(code.begin() + i + 1);
        n++;
    }
    return n;
}

int commonSubexpressions(vector<Line>& code) {
    int n = 0;
    map<string, string> seen;
    map<string, int> defs = definitions(code);
    for (size_t i = 0; i < code.size(); i++) {
        Line& w = code[i];
        if (isLabel(w) || !target(w).empty() || w[0] == "call" || (dest(w) != "" && w[2] == "call")) {
            seen.clear();
            continue;
        }
        string d = dest(w);
        if (!d.empty() && !isTemp(d))
            for (auto it = seen.begin(); it != seen.end();)
                it = (" " + it->first + " ").find(" " + d + " ") != string::npos ? seen.erase(it) : next(it);
        if (w[0] == "read")
            for (auto it = seen.begin(); it != seen.end();)
                it = (" " + it->first + " ").find(" " + w[1] + " ") != string::npos ? seen.erase(it) : next(it);
        if (!isTemp(d) || defs[d] != 1) continue;

        string key;
        if (isBinary(w)) key = w[2] + " " + w[3] + " " + w[4] + " " + w[6];
        else if (w[2] == "addr") key = "addr " + w[3];
        if (key.empty()) continue;
        if (seen.count(key)) {
            replaceUses(code, d, seen[key]);
            code.erase(code.begin() + i);
            i--;
            n++;
        } else seen[key] = d;
    }
    return n;
}

// ---------- dead code ----------

int constantBranches(vector<Line>& code) {
    int n = 0;
    for (size_t i = 0; i < code.size(); i++) {
        Line& w = code[i];
        if ((w[0] == "iffalse" || w[0] == "iftrue") && isIntConst(w[1])) {
            bool zero = stoll(w[1]) == 0;
            bool jumps = (w[0] == "iffalse") == zero;
            if (jumps) w = {"goto", w[3]};
            else { code.erase(code.begin() + i); i--; }
            n++;
        }
    }
    return n;
}

int deadCode(vector<Line>& code) {
    int n = 0;
    set<string> used;
    for (Line& w : code) if (!target(w).empty()) used.insert(target(w));
    for (size_t i = 0; i < code.size(); i++)
        if (isLabel(code[i]) && !used.count(code[i][0].substr(0, code[i][0].size() - 1))) {
            code.erase(code.begin() + i);
            i--;
            n++;
        }

    for (size_t i = 0; i < code.size(); i++) {
        if (!isJump(code[i])) continue;
        while (i + 1 < code.size() && !isLabel(code[i + 1])) {
            code.erase(code.begin() + i + 1);
            n++;
        }
        if (code[i][0] == "goto" && i + 1 < code.size() && code[i + 1][0] == code[i][1] + ":") {
            code.erase(code.begin() + i);
            i--;
            n++;
        }
    }

    map<string, int> uses;
    for (Line& w : code)
        for (int p : operandPositions(w))
            if (isTemp(w[p])) uses[w[p]]++;
    for (size_t i = 0; i < code.size(); i++) {
        Line& w = code[i];
        string d = dest(w);
        if (!isTemp(d) || uses[d]) continue;
        if (isPure(w)) { code.erase(code.begin() + i); i--; n++; }
        else if (w[2] == "call") { w = {"call", w[3], w[4]}; n++; }
    }
    return n;
}

// ---------- driver ----------

map<string, int> stats;

void optimize(vector<Line>& code) {
    for (int round = 0; round < 20; round++) {
        int c = 0, k;
        k = constantFolding(code);      stats["constfold"] += k; c += k;
        k = constantPropagation(code);  stats["constprop"] += k; c += k;
        k = constantBranches(code);     stats["branches"] += k; c += k;
        k = commonSubexpressions(code); stats["cse"] += k; c += k;
        k = copyPropagation(code);      stats["copyprop"] += k; c += k;
        k = deadCode(code);             stats["deadcode"] += k; c += k;
        if (c == 0) break;
    }
}

int main(int argc, char* argv[]) {
    if (argc < 2) {
        cout << "usage: ./opt1 outputs/<file>.tac\n";
        return 1;
    }
    string path = argv[1];
    string dir = path.substr(0, path.find_last_of('/') + 1);
    string base = path.substr(path.find_last_of('/') + 1);
    base = base.substr(0, base.find('.'));

    ifstream in(path);
    if (!in) { cerr << "cannot open " << path << "\n"; return 1; }
    string header, line;
    getline(in, header);
    if (header.rfind("#CITU TAC 1 ", 0) != 0) { cerr << path << " is not a C_ITU TAC file\n"; return 1; }

    vector<string> result;
    vector<Line> code;
    int before = 0, after = 0;
    while (getline(in, line)) {
        if (line.empty() || line[0] == '#') continue;
        if (line.rfind(".func", 0) == 0) { result.push_back(line); code.clear(); continue; }
        if (line == ".endfunc") {
            before += code.size();
            optimize(code);
            after += code.size();
            for (Line& w : code) result.push_back((isLabel(w) ? "" : "    ") + join(w));
            result.push_back(line);
            continue;
        }
        if (line[0] == '.') { result.push_back(line); continue; }
        code.push_back(words(line));
    }

    string outFile = dir + base + ".opt.tac";
    ofstream out(outFile);
    out << header << "\n#OPT constfold,constprop,branches,cse,copyprop,deadcode\n";
    for (string& l : result) out << l << "\n";

    cout << "opt1: wrote " << outFile << " (" << before << " -> " << after << " instructions;";
    for (auto& [name, count] : stats) cout << " " << name << "=" << count;
    cout << ")\n";
    return 0;
}
