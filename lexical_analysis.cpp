#include <iostream>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>
#include <unordered_set>
#include <optional>
#include <cctype>
#include <stdexcept>
using namespace std;

enum class TokType {
    NUMBER_INT, NUMBER_REAL, NUMBER_HEX, NUMBER_OCT, NUMBER_BIN,
    STRING, CHAR, DIRECTIVE, COMMENT,
    KEYWORD, IDENT,
    OPERATOR, DELIM,
    ERROR_, END
};

struct Token {
    TokType type{};
    string  lexeme;
    int line{};
    int col{};
    string message; 
};

static const unordered_set<string> KEYWORDS = {
    "program","uses","unit","interface","implementation",
    "begin","end","var","const","type","record","array","set","file",
    "with","goto","procedure","function",
    "if","then","else","for","to","downto","do","while","repeat","until","case","of",
    "and","or","not","div","mod","shl","shr","xor","in",
    "nil","true","false"
};

static string color(TokType t) {
    switch (t) {
    case TokType::KEYWORD:     return "\033[1;36m";
    case TokType::IDENT:       return "\033[1;37m";
    case TokType::NUMBER_INT:
    case TokType::NUMBER_REAL:
    case TokType::NUMBER_HEX:
    case TokType::NUMBER_OCT:
    case TokType::NUMBER_BIN:  return "\033[1;33m";
    case TokType::STRING:
    case TokType::CHAR:        return "\033[0;32m";
    case TokType::DIRECTIVE:   return "\033[1;35m";
    case TokType::COMMENT:     return "\033[0;90m";
    case TokType::OPERATOR:    return "\033[1;34m";
    case TokType::DELIM:       return "\033[0;34m";
    case TokType::ERROR_:      return "\033[1;31m";
    default: return "\033[0m";
    }
}

struct Scanner {
    string src;
    size_t i = 0;
    int line = 1, col = 1;
    bool colorize = false;

    explicit Scanner(string s, bool clr = false) : src(move(s)), colorize(clr) {}

    bool eos() const { return i >= src.size(); }
    char peek(int k = 0) const { return (i + k < src.size()) ? src[i + k] : '\0'; }
    char get() {
        if (eos()) return '\0';
        char c = src[i++];
        if (c == '\n') { line++; col = 1; }
        else col++;
        return c;
    }
    void advance() {
        if (!eos()) {
            if (src[i] == '\n') { line++; col = 1; }
            else col++;
            i++;
        }
    }

    static bool isLetter(char c) { return std::isalpha(static_cast<unsigned char>(c)) || c == '_'; }
    static bool isDigit(char c) { return std::isdigit(static_cast<unsigned char>(c)); }
    static bool isHex(char c) { return std::isxdigit(static_cast<unsigned char>(c)); }
    static bool isOct(char c) { return c >= '0' && c <= '7'; }
    static bool isBin(char c) { return c == '0' || c == '1'; }

    void skipSpaces() {
        while (!eos()) {
            char c = peek();
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n') { advance(); }
            else break;
        }
    }

    optional<Token> tryCommentOrDirective() {
        int L = line, C = col;
        if (peek() == '{') {
            string lex; lex.push_back(get());
            bool directive = false;
            if (peek() == '$') { directive = true; lex.push_back(get()); }
            while (!eos() && peek() != '}') lex.push_back(get());
            if (eos()) {
                return Token{ TokType::ERROR_, lex, L, C,
                    directive ? "Unterminated compiler directive {$...}" : "Unterminated comment {...}" };
            }
            lex.push_back(get());
            return Token{ directive ? TokType::DIRECTIVE : TokType::COMMENT, lex, L, C, "" };
        }
        if (peek() == '(' && peek(1) == '*') {
            string lex; int l0 = line, c0 = col;
            lex.push_back(get()); lex.push_back(get());
            bool directive = false;
            if (peek() == '$') { directive = true; lex.push_back(get()); }
            while (!eos() && !(peek() == '*' && peek(1) == ')')) lex.push_back(get());
            if (eos()) {
                return Token{ TokType::ERROR_, lex, l0, c0,
                    directive ? "Unterminated compiler directive (*$...*)" : "Unterminated comment (*...*)" };
            }
            lex.push_back(get()); lex.push_back(get());
            return Token{ directive ? TokType::DIRECTIVE : TokType::COMMENT, lex, l0, c0, "" };
        }
        if (peek() == '/' && peek(1) == '/') {
            string lex; int l0 = line, c0 = col;
            while (!eos() && peek() != '\n') lex.push_back(get());
            return Token{ TokType::COMMENT, lex, l0, c0, "" };
        }
        return nullopt;
    }

    optional<Token> tryStringOrChar() {
        if (peek() != '\'') return nullopt;
        int L = line, C = col;
        string lex; lex.push_back(get());
        bool closed = false;
        while (!eos()) {
            char c = get();
            lex.push_back(c);
            if (c == '\'') {
                if (peek() == '\'') { lex.push_back(get()); continue; }
                else { closed = true; break; }
            }
            if (c == '\n') break;
        }
        if (!closed) return Token{ TokType::ERROR_, lex, L, C, "Unterminated string literal" };
        return Token{ TokType::STRING, lex, L, C, "" };
    }

    optional<Token> tryNumber() {
        int L = line, C = col; 

        if (peek() == '$') {
            string lex; lex.push_back(get()); 

            if (!isHex(peek())) {
                if (isLetter(peek()) || isDigit(peek())) {
                    while (isLetter(peek()) || isDigit(peek())) lex.push_back(get());
                    return Token{ TokType::ERROR_, lex, L, C, "Invalid hex literal" };
                }
                return Token{ TokType::ERROR_, lex, L, C, "Expected hex digits after '$'" };
            }

            while (isHex(peek())) lex.push_back(get());

            if (isLetter(peek()) || isDigit(peek())) {
                char invalidChar = peek();
                string errMsg = "Invalid character '"; errMsg += invalidChar; errMsg += "' in hex literal";
                while (isLetter(peek()) || isDigit(peek())) lex.push_back(get());
                return Token{ TokType::ERROR_, lex, L, C, errMsg };
            }

            return Token{ TokType::NUMBER_HEX, lex, L, C, "" };
        }

        if (peek() == '&') {
            string lex; lex.push_back(get()); 

            if (!isOct(peek())) {
                if (isLetter(peek()) || isDigit(peek())) { 
                    while (isLetter(peek()) || isDigit(peek())) lex.push_back(get());
                    return Token{ TokType::ERROR_, lex, L, C, "Invalid octal literal" };
                }
                return Token{ TokType::ERROR_, lex, L, C, "Expected octal digits after '&'" };
            }

            while (isOct(peek())) lex.push_back(get());

            if (isLetter(peek()) || isDigit(peek())) { 
                char invalidChar = peek();
                string errMsg = "Invalid character '"; errMsg += invalidChar; errMsg += "' in octal literal";
                while (isLetter(peek()) || isDigit(peek())) lex.push_back(get());
                return Token{ TokType::ERROR_, lex, L, C, errMsg };
            }

            return Token{ TokType::NUMBER_OCT, lex, L, C, "" };
        }

        if (peek() == '%') {
            string lex; lex.push_back(get()); 

            if (!isBin(peek())) {
                if (isLetter(peek()) || isDigit(peek())) { 
                    while (isLetter(peek()) || isDigit(peek())) lex.push_back(get());
                    return Token{ TokType::ERROR_, lex, L, C, "Invalid binary literal" };
                }
                return Token{ TokType::ERROR_, lex, L, C, "Expected binary digits after '%'" };
            }

            while (isBin(peek())) lex.push_back(get());

            if (isLetter(peek()) || isDigit(peek())) { 
                char invalidChar = peek();
                string errMsg = "Invalid character '"; errMsg += invalidChar; errMsg += "' in binary literal";
                while (isLetter(peek()) || isDigit(peek())) lex.push_back(get());
                return Token{ TokType::ERROR_, lex, L, C, errMsg };
            }

            return Token{ TokType::NUMBER_BIN, lex, L, C, "" };
        }

        if (!isDigit(peek())) return nullopt;

        string lex;
        while (isDigit(peek())) lex.push_back(get());

        bool isReal = false;
        if (peek() == '.' && peek(1) != '.') {
            isReal = true; lex.push_back(get());
            if (!isDigit(peek())) return Token{ TokType::ERROR_, lex, L, C, "Expected digits after decimal point" };
            while (isDigit(peek())) lex.push_back(get());
        }
        if (peek() == 'e' || peek() == 'E') {
            isReal = true; lex.push_back(get());
            if (peek() == '+' || peek() == '-') lex.push_back(get());
            if (!isDigit(peek())) return Token{ TokType::ERROR_, lex, L, C, "Expected exponent digits" };
            while (isDigit(peek())) lex.push_back(get());
        }
        return Token{ isReal ? TokType::NUMBER_REAL : TokType::NUMBER_INT, lex, L, C, "" };
    }

    optional<Token> tryIdentOrKeyword() {
        if (!isLetter(peek())) return nullopt;
        int L = line, C = col;
        string lex;
        while (isLetter(peek()) || isDigit(peek())) lex.push_back(get());
        string low = lex;
        for (auto& ch : low) ch = static_cast<char>(tolower(static_cast<unsigned char>(ch)));
        if (KEYWORDS.count(low)) return Token{ TokType::KEYWORD, lex, L, C, "" };
        return Token{ TokType::IDENT, lex, L, C, "" };
    }

    optional<Token> tryOpOrDelim() {
        int L = line, C = col;
        char c = peek();
        if (c == '\0') return nullopt;

        string two; two.push_back(c); two.push_back(peek(1));
        if (two == ":=" || two == "<=" || two == ">=" || two == "<>" || two == "..") {
            string lex; lex.push_back(get()); lex.push_back(get());
            return Token{ TokType::OPERATOR, lex, L, C, "" };
        }
        constexpr string_view ops = "+-*/=<>^@";
        constexpr string_view delims = "(),;:[]";
        if (ops.find(c) != string_view::npos) {
            string lex(1, get());
            return Token{ TokType::OPERATOR, lex, L, C, "" };
        }
        if (delims.find(c) != string_view::npos) {
            string lex(1, get());
            return Token{ TokType::DELIM, lex, L, C, "" };
        }
        if (c == '.') {
            string lex(1, get());
            return Token{ TokType::DELIM, lex, L, C, "" };
        }
        return nullopt;
    }

    Token nextToken() {
        skipSpaces();
        if (eos()) return Token{ TokType::END, "", line, col, "" };
        if (auto t = tryCommentOrDirective()) return *t;
        if (auto t = tryStringOrChar())      return *t;
        if (auto t = tryNumber())            return *t;
        if (auto t = tryIdentOrKeyword())    return *t;
        if (auto t = tryOpOrDelim())         return *t;
        int L = line, C = col;
        char bad = get();
        string lex(1, bad);
        return Token{ TokType::ERROR_, lex, L, C, "Unrecognized character" };
    }
};

static string to_string_type(TokType t) {
    switch (t) {
    case TokType::NUMBER_INT:  return "NUMBER_INT";
    case TokType::NUMBER_REAL: return "NUMBER_REAL";
    case TokType::NUMBER_HEX:  return "NUMBER_HEX";
    case TokType::NUMBER_OCT:  return "NUMBER_OCT";
    case TokType::NUMBER_BIN:  return "NUMBER_BIN";
    case TokType::STRING:      return "STRING";
    case TokType::CHAR:        return "CHAR";
    case TokType::DIRECTIVE:   return "DIRECTIVE";
    case TokType::COMMENT:     return "COMMENT";
    case TokType::KEYWORD:     return "KEYWORD";
    case TokType::IDENT:       return "IDENT";
    case TokType::OPERATOR:    return "OPERATOR";
    case TokType::DELIM:       return "DELIM";
    case TokType::ERROR_:      return "ERROR";
    case TokType::END:         return "END";
    }
    return "?";
}

static string read_file_or_stdin(const string& path) {
    if (path.empty()) {
        string all, line;
        while (getline(cin, line)) { all += line; all.push_back('\n'); }
        return all;
    }
    else {
        ifstream f(path, ios::binary);
        if (!f) throw runtime_error("Cannot open file: " + path);
        string all((istreambuf_iterator<char>(f)), istreambuf_iterator<char>());
        return all;
    }
}

int main(int argc, char** argv) {
    ios::sync_with_stdio(false);
    cin.tie(nullptr);

    bool colorMode = false;
    string path;

    for (int k = 1; k < argc; ++k) {
        string arg = argv[k];
        if (arg == "--color") colorMode = true;
        else if (arg == "--pairs") colorMode = false;
        else path = arg;
    }

    string src;
    try {
        src = read_file_or_stdin(path);
    }
    catch (const exception& e) {
        cerr << "Error: " << e.what() << "\n";
        return 1;
    }

    Scanner sc(move(src), colorMode);

    if (colorMode) {
        while (true) {
            Token t = sc.nextToken();
            if (t.type == TokType::END) break;
            string clr = color(t.type), reset = "\033[0m";
            if (t.type == TokType::ERROR_) {
                cerr << "\n" << clr << "[ERROR " << t.line << ":" << t.col << "] "
                    << t.message << " — \"" << t.lexeme << "\"" << reset << "\n";
            }
            cout << clr << t.lexeme << reset;
        }
        cout << "\n";
    }
    else {
        while (true) {
            Token t = sc.nextToken();
            if (t.type == TokType::END) break;
            if (t.type == TokType::ERROR_) {
                cout << "<" << t.lexeme << ", " << to_string_type(t.type)
                    << ", " << t.line << ":" << t.col << ">  // " << t.message << "\n";
            }
            else {
                cout << "<" << t.lexeme << ", " << to_string_type(t.type)
                    << ", " << t.line << ":" << t.col << ">\n";
            }
        }
    }
    return 0;
}
