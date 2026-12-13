// lexer.cpp - Lexer for the C_ITU language
// Usage:   ./lexer prog.citu

#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <filesystem>
using namespace std;

string src;
int pos = 0;
int line = 1, col = 1;
string fileName;
stringstream tokens;
stringstream errors;
int errorCount = 0;

char peek(int k = 0) {
    if (pos + k < (int)src.size()) return src[pos + k];
    return '\0';
}

char advance() {
    if (pos >= (int)src.size()) return '\0';
    char c = src[pos++];
    if (c == '\n') { line++; col = 1; }
    else col++;
    return c;
}

bool isLetter(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; }
bool isDigit(char c)  { return c >= '0' && c <= '9'; }
bool isSpace(char c)  { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; }
bool isEscape(char c) { return c == 'n' || c == 't' || c == '0' || c == '\\' || c == '\'' || c == '"'; }

void addToken(int l, int c, string type, string lexeme) {
    tokens << l << '\t' << c << '\t' << type << '\t' << lexeme << '\n';
}

void error(int l, int c, string msg) {
    errors << fileName << ':' << l << ':' << c << ": error[lex]: " << msg << '\n';
    errorCount++;
}

const string keywords[] = {
    "int16", "int32", "uint16", "uint32", "real", "char", "khali",
    "dhancha", "pakka", "bahar", "agar", "warna", "jabtak", "nikal",
    "aage", "wapas", "likho", "parho", "medalo", "shuru", "khatam",
    "sach", "jhoot"
};

void readWord() {
    int l = line, c = col;
    string lex;
    while (isLetter(peek()) || isDigit(peek())) lex += advance();

    string type = "IDENT";
    for (string k : keywords) {
        if (lex == k) {
            type = "KW_";
            for (char ch : lex) type += toupper(ch);
        }
    }
    if (type == "IDENT" && lex.size() > 64) error(l, c, "identifier longer than 64 characters");
    addToken(l, c, type, lex);
}

void readNumber() {
    int l = line, c = col;
    string lex;
    string type = "INT_LIT";
    while (isDigit(peek())) lex += advance();

    if (peek() == '.' && isDigit(peek(1))) {
        type = "REAL_LIT";
        lex += advance();
        while (isDigit(peek())) lex += advance();
    }
    if (isLetter(peek())) {
        while (isLetter(peek()) || isDigit(peek())) lex += advance();
        error(l, c, "invalid number '" + lex + "'");
        return;
    }
    addToken(l, c, type, lex);
}

void readChar() {
    int l = line, c = col;
    string lex;
    lex += advance();

    if (peek() == '\\') {
        lex += advance();
        char e = advance();
        lex += e;
        if (!isEscape(e)) error(l, c, "unknown escape '\\" + string(1, e) + "'");
    }
    else if (peek() == '\'') {
        advance();
        error(l, c, "empty char literal");
        return;
    }
    else if (peek() == '\n' || peek() == '\0') {
        error(l, c, "unclosed char literal");
        return;
    }
    else lex += advance();

    if (peek() != '\'') {
        error(l, c, "char literal must hold exactly one character");
        while (peek() != '\'' && peek() != '\n' && peek() != '\0') advance();
        if (peek() == '\'') advance();
        return;
    }
    lex += advance();
    addToken(l, c, "CHAR_LIT", lex);
}

void readString() {
    int l = line, c = col;
    string lex;
    lex += advance();

    while (peek() != '"') {
        if (peek() == '\n' || peek() == '\0') {
            error(l, c, "string not closed on the same line");
            return;
        }
        if (peek() == '\\') {
            lex += advance();
            char e = peek();
            if (!isEscape(e)) error(line, col, "unknown escape '\\" + string(1, e) + "'");
            lex += advance();
        }
        else lex += advance();
    }
    lex += advance();
    addToken(l, c, "STRING_LIT", lex);
}

string twoCharType(string s) {
    if (s == "<<") return "SHL";
    if (s == ">>") return "SHR";
    if (s == "<=") return "LE";
    if (s == ">=") return "GE";
    if (s == "!=") return "NE";
    if (s == "&&") return "AND";
    if (s == "||") return "OR";
    return "";
}

string oneCharType(char c) {
    switch (c) {
        case '+': return "PLUS";
        case '-': return "MINUS";
        case '*': return "STAR";
        case '/': return "SLASH";
        case '%': return "PERCENT";
        case '=': return "EQ";
        case '<': return "LT";
        case '>': return "GT";
        case '!': return "NOT";
        case '.': return "DOT";
        case '(': return "LPAREN";
        case ')': return "RPAREN";
        case '[': return "LBRACKET";
        case ']': return "RBRACKET";
        case ',': return "COMMA";
        case ';': return "SEMI";
    }
    return "";
}

void readSymbol() {
    int l = line, c = col;

    string two = string(1, peek()) + peek(1);
    string type = twoCharType(two);
    if (type != "") {
        advance(); advance();
        addToken(l, c, type, two);
        return;
    }

    char ch = advance();
    type = oneCharType(ch);
    if (type == "") error(l, c, "unexpected character '" + string(1, ch) + "'");
    else addToken(l, c, type, string(1, ch));
}

int main(int argc, char* argv[]) {
    if (argc < 2) {
        cout << "usage: ./lexer <file.citu>\n";
        return 1;
    }

    string path = argv[1];
    ifstream in(path);
    if (!in) {
        cerr << "cannot open " << path << "\n";
        return 1;
    }
    stringstream ss;
    ss << in.rdbuf();
    src = ss.str();

    fileName = path.substr(path.find_last_of('/') + 1);
    string base = fileName.substr(0, fileName.find('.'));

    while (pos < (int)src.size()) {
        char c = peek();
        if (isSpace(c)) advance();
        else if (c == '/' && peek(1) == '/') {
            while (peek() != '\n' && peek() != '\0') advance();
        }
        else if (isLetter(c)) readWord();
        else if (isDigit(c))  readNumber();
        else if (c == '\'')   readChar();
        else if (c == '"')    readString();
        else                  readSymbol();
    }
    addToken(line, col, "END_OF_FILE", "");

    filesystem::create_directories("outputs");
    string tokFile = "outputs/" + base + ".tok";
    string errFile = "outputs/" + base + ".err";

    if (errorCount > 0) {
        cerr << errors.str();
        ofstream(errFile) << errors.str();
        filesystem::remove(tokFile);
        return 1;
    }

    ofstream out(tokFile);
    out << "#CITU TOK 1 " << fileName << "\n";
    out << tokens.str();
    filesystem::remove(errFile);
    cout << "lexer: wrote " << tokFile << "\n";
    return 0;
}