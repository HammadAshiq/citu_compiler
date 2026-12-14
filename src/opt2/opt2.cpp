// opt2.cpp - Optimizer 2: peephole optimizations on x86 assembly
// Usage:   ./opt2 outputs/prog.asm   ->   outputs/prog.opt.asm

#include <iostream>
#include <fstream>
#include <string>
#include <vector>
#include <map>
using namespace std;

vector<string> lines;
map<string, int> stats;

string trim(string s) {
    size_t a = s.find_first_not_of(' ');
    return a == string::npos ? "" : s.substr(a);
}

bool isCode(int i) {
    string t = trim(lines[i]);
    return !t.empty() && t[0] != ';';
}

int nextCode(int i) {
    for (int j = i + 1; j < (int)lines.size(); j++) if (isCode(j)) return j;
    return -1;
}

bool starts(string s, string prefix) { return s.rfind(prefix, 0) == 0; }

bool isNumber(string s) {
    if (s.empty()) return false;
    size_t i = s[0] == '-' ? 1 : 0;
    if (i == s.size()) return false;
    for (; i < s.size(); i++) if (!isdigit(s[i])) return false;
    return true;
}

void removeLine(int i, string why) {
    lines[i] = "    ; peephole: removed  " + trim(lines[i]) + "  (" + why + ")";
    stats[why]++;
}

void replaceLine(int i, string with, string why) {
    lines[i] = "    " + with + "    ; peephole: was " + trim(lines[i]);
    stats[why]++;
}

bool pass() {
    bool changed = false;
    for (int i = 0; i < (int)lines.size(); i++) {
        if (!isCode(i)) continue;
        string a = trim(lines[i]);
        int j = nextCode(i);
        string b = j < 0 ? "" : trim(lines[j]);
        if (a.find(';') != string::npos) a = trim(a.substr(0, a.find(';')));
        if (b.find(';') != string::npos) b = trim(b.substr(0, b.find(';')));

        if (starts(a, "mov dword [") && a.size() > 5 && a.substr(a.size() - 5) == ", eax" && j >= 0) {
            string slot = a.substr(10, a.size() - 15);
            if (b == "mov eax, dword " + slot) { removeLine(j, "redundant load"); changed = true; continue; }
            if (b == "mov ecx, dword " + slot) { replaceLine(j, "mov ecx, eax", "load from register"); changed = true; continue; }
            if (b == "mov edx, dword " + slot) { replaceLine(j, "mov edx, eax", "load from register"); changed = true; continue; }
        }
        if (starts(a, "movss dword [") && a.substr(a.size() - 6) == ", xmm0" && j >= 0) {
            string slot = a.substr(12, a.size() - 18);
            if (b == "movss xmm0, dword " + slot) { removeLine(j, "redundant load"); changed = true; continue; }
        }
        if (starts(a, "add esp, ") && j >= 0 && b == "sub esp, " + a.substr(9)) {
            removeLine(i, "stack adjust pair");
            removeLine(j, "stack adjust pair");
            changed = true;
            continue;
        }
        if (starts(a, "jmp ") && j >= 0 && b == a.substr(4) + ":") {
            removeLine(i, "jump to next line");
            changed = true;
            continue;
        }
        if (starts(a, "mov ecx, ") && isNumber(a.substr(9)) && j >= 0) {
            string imm = a.substr(9);
            for (string op : {"add", "sub", "imul", "cmp"})
                if (b == op + " eax, ecx") {
                    removeLine(i, "immediate operand");
                    lines[j] = "    " + op + " eax, " + imm;
                    changed = true;
                    break;
                }
            if (changed) continue;
        }
        if (a == "add eax, 1") { replaceLine(i, "inc eax", "inc/dec"); changed = true; continue; }
        if (a == "sub eax, 1") { replaceLine(i, "dec eax", "inc/dec"); changed = true; continue; }
        if (a == "cmp eax, 0") { replaceLine(i, "test eax, eax", "test instead of cmp 0"); changed = true; continue; }
        if (a == "mov eax, 0") { replaceLine(i, "xor eax, eax", "xor instead of mov 0"); changed = true; continue; }
    }
    return changed;
}

int main(int argc, char* argv[]) {
    if (argc < 2) {
        cout << "usage: ./opt2 outputs/<file>.asm\n";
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
    if (line.rfind("; CITU ASM 1 ", 0) != 0) { cerr << path << " is not a C_ITU ASM file\n"; return 1; }
    string fileName = line.substr(13);
    while (getline(in, line)) lines.push_back(line);

    int start = 0;
    while (start < (int)lines.size() && lines[start] != "section .text") start++;
    vector<string> head(lines.begin(), lines.begin() + start);
    lines.erase(lines.begin(), lines.begin() + start);

    int before = 0, after = 0;
    for (int i = 0; i < (int)lines.size(); i++) if (isCode(i)) before++;
    while (pass()) {}
    for (int i = 0; i < (int)lines.size(); i++) if (isCode(i)) after++;

    string outFile = dir + base + ".opt.asm";
    ofstream out(outFile);
    out << "; CITU ASM-OPT 1 " << fileName << "\n";
    for (string& l : head) out << l << "\n";
    for (string& l : lines) out << l << "\n";

    cout << "opt2: wrote " << outFile << " (" << before << " -> " << after << " instructions;";
    for (auto& [why, count] : stats) cout << " " << why << "=" << count;
    cout << ")\n";
    return 0;
}
