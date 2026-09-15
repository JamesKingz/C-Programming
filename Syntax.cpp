#include <iostream>
#include <fstream>
#include <string>
#include <vector>
#include <stack>
#include <algorithm>
#include <cctype>
#include <set>
#include <sstream>

enum Language { PYTHON, C_LANG, CPP, CS, JAVA, JS, TS, DART, HTML, CSS, UNKNOWN };

struct LineInfo {
    int line_no;
    std::string text;
    std::string clean_text;
};

struct BracketPos {
    char ch;
    int line_no;
    int col_no;
};

struct HTMLTag {
    std::string name;
    int line_no;
};

// ============================================================================
// LANGUAGE DETECTION & UTILITIES
// ============================================================================

std::string getExtension(const std::string& filename) {
    size_t idx = filename.rfind('.');
    if (idx != std::string::npos) {
        std::string ext = filename.substr(idx);
        std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
        return ext;
    }
    return "";
}

Language detectLanguage(const std::string& filename) {
    std::string ext = getExtension(filename);
    if (ext == ".py") return PYTHON;
    if (ext == ".c") return C_LANG;
    if (ext == ".cpp" || ext == ".hpp" || ext == ".cc" || ext == ".cxx" || ext == ".h") return CPP;
    if (ext == ".cs") return CS;
    if (ext == ".java") return JAVA;
    if (ext == ".js" || ext == ".mjs" || ext == ".cjs") return JS;
    if (ext == ".ts" || ext == ".tsx") return TS;
    if (ext == ".dart") return DART;
    if (ext == ".html" || ext == ".htm") return HTML;
    if (ext == ".css") return CSS;
    return UNKNOWN;
}

std::string getLanguageName(Language lang) {
    switch (lang) {
        case PYTHON: return "Python";
        case C_LANG: return "C";
        case CPP: return "C++";
        case CS: return "C#";
        case JAVA: return "Java";
        case JS: return "JavaScript";
        case TS: return "TypeScript";
        case DART: return "Dart";
        case HTML: return "HTML";
        case CSS: return "CSS";
        default: return "Unknown";
    }
}

std::string trim(const std::string& str) {
    size_t start = str.find_first_not_of(" \t\r\n");
    if (start == std::string::npos) return "";
    size_t end = str.find_last_not_of(" \t\r\n");
    return str.substr(start, end - start + 1);
}

// ============================================================================
// COMMENT STRIPPING
// ============================================================================

void stripComments(std::vector<LineInfo>& lines, Language lang) {
    bool in_multi_comment = false;

    for (size_t i = 0; i < lines.size(); ++i) {
        std::string src = lines[i].text;
        std::string clean = "";
        size_t len = src.length();

        for (size_t j = 0; j < len; ++j) {
            // HTML comments <!-- -->
            if (lang == HTML) {
                if (!in_multi_comment && j + 3 < len && src.substr(j, 4) == "<!--") {
                    in_multi_comment = true;
                    j += 3;
                    continue;
                }
                if (in_multi_comment && j + 2 < len && src.substr(j, 3) == "-->") {
                    in_multi_comment = false;
                    j += 2;
                    continue;
                }
            }
            // Block comments /* */ for standard C-style languages and CSS
            else if (lang != PYTHON) {
                if (!in_multi_comment && j + 1 < len && src[j] == '/' && src[j+1] == '*') {
                    in_multi_comment = true;
                    j++;
                    continue;
                }
                if (in_multi_comment && j + 1 < len && src[j] == '*' && src[j+1] == '/') {
                    in_multi_comment = false;
                    j++;
                    continue;
                }
            }

            if (in_multi_comment) continue;

            // Single line comments
            if (lang == PYTHON) {
                if (src[j] == '#') break;
            } else if (lang != HTML) {
                if (j + 1 < len && src[j] == '/' && src[j+1] == '/') break;
            }

            clean += src[j];
        }
        lines[i].clean_text = clean;
    }
}

// ============================================================================
// CORE SYNTAX CHECKERS
// ============================================================================

void checkBracketBalance(const std::vector<LineInfo>& lines, Language lang, std::ofstream& fout) {
    if (lang == HTML) return;

    std::stack<BracketPos> st;
    bool in_single_quote = false;
    bool in_double_quote = false;
    bool in_backtick = false;

    for (const auto& line : lines) {
        const std::string& txt = line.clean_text;
        for (size_t i = 0; i < txt.length(); ++i) {
            char c = txt[i];

            if (i > 0 && txt[i-1] == '\\') continue;

            if (c == '\'' && !in_double_quote && !in_backtick) in_single_quote = !in_single_quote;
            if (c == '"' && !in_single_quote && !in_backtick) in_double_quote = !in_double_quote;
            if (c == '`' && !in_single_quote && !in_double_quote && (lang == JS || lang == TS)) in_backtick = !in_backtick;

            if (in_single_quote || in_double_quote || in_backtick) continue;

            if (c == '(' || c == '{' || c == '[') {
                st.push({c, line.line_no, static_cast<int>(i + 1)});
            } else if (c == ')' || c == '}' || c == ']') {
                if (st.empty()) {
                    fout << "Syntax Error [Line " << line.line_no << "]: Unmatched closing bracket '" << c << "'\n";
                } else {
                    char top = st.top().ch;
                    if ((c == ')' && top == '(') || (c == '}' && top == '{') || (c == ']' && top == '[')) {
                        st.pop();
                    } else {
                        fout << "Syntax Error [Line " << line.line_no << "]: Mismatched closing bracket '" << c 
                             << "' (expected match for '" << top << "' from line " << st.top().line_no << ")\n";
                        st.pop();
                    }
                }
            }
        }
    }

    while (!st.empty()) {
        fout << "Syntax Error [Line " << st.top().line_no << "]: Unclosed opening bracket '" << st.top().ch << "'\n";
        st.pop();
    }
}

void checkQuotes(const std::vector<LineInfo>& lines, Language lang, std::ofstream& fout) {
    for (const auto& line : lines) {
        const std::string& txt = line.clean_text;
        int single_q = 0, double_q = 0, backtick_q = 0;

        for (size_t i = 0; i < txt.length(); ++i) {
            if (i > 0 && txt[i-1] == '\\') continue;
            if (txt[i] == '\'') single_q++;
            if (txt[i] == '"') double_q++;
            if (txt[i] == '`') backtick_q++;
        }

        if (single_q % 2 != 0 && lang != PYTHON) {
            fout << "Syntax Error [Line " << line.line_no << "]: Unbalanced single quotes (').\n";
        }
        if (double_q % 2 != 0) {
            fout << "Syntax Error [Line " << line.line_no << "]: Unbalanced double quotes (\").\n";
        }
        if ((lang == JS || lang == TS) && backtick_q % 2 != 0) {
            fout << "Syntax Error [Line " << line.line_no << "]: Unbalanced template literals (`).\n";
        }
    }
}

void checkPythonSyntax(const std::vector<LineInfo>& lines, std::ofstream& fout) {
    std::vector<std::string> block_keywords = {
        "def", "class", "if", "elif", "else", "for", "while", 
        "try", "except", "finally", "with", "async def", "async for", "async with"
    };

    for (const auto& line : lines) {
        std::string txt = trim(line.clean_text);
        if (txt.empty()) continue;

        for (const auto& kw : block_keywords) {
            if (txt.rfind(kw, 0) == 0) {
                if (!txt.empty() && txt.back() != ':') {
                    fout << "Python Syntax Error [Line " << line.line_no << "]: Missing colon ':' at end of '" << kw << "' block.\n";
                }
            }
        }

        if (txt.find("&&") != std::string::npos || txt.find("||") != std::string::npos) {
            fout << "Python Syntax Error [Line " << line.line_no << "]: Use logical words 'and' / 'or' instead of '&&' / '||'.\n";
        }
    }
}

void checkHTMLSyntax(const std::vector<LineInfo>& lines, std::ofstream& fout) {
    std::stack<HTMLTag> tags;
    std::set<std::string> self_closing = {
        "br", "hr", "img", "input", "link", "meta", "base", 
        "col", "embed", "param", "source", "track", "wbr", "!doctype"
    };

    for (const auto& line : lines) {
        std::string txt = line.clean_text;
        size_t pos = 0;

        while ((pos = txt.find('<', pos)) != std::string::npos) {
            size_t end_pos = txt.find('>', pos);
            if (end_pos == std::string::npos) {
                fout << "HTML Syntax Error [Line " << line.line_no << "]: Unclosed tag angle bracket '<'.\n";
                break;
            }

            std::string tag_content = txt.substr(pos + 1, end_pos - pos - 1);
            tag_content = trim(tag_content);

            if (!tag_content.empty() && tag_content[0] != '!' && tag_content[0] != '?') {
                bool is_closing = (tag_content[0] == '/');
                if (is_closing) tag_content = tag_content.substr(1);

                std::stringstream ss(tag_content);
                std::string tag_name;
                ss >> tag_name;
                std::transform(tag_name.begin(), tag_name.end(), tag_name.begin(), ::tolower);

                if (tag_name.back() == '/') tag_name.pop_back();

                if (self_closing.find(tag_name) == self_closing.end()) {
                    if (is_closing) {
                        if (tags.empty()) {
                            fout << "HTML Syntax Error [Line " << line.line_no << "]: Unexpected closing tag </" << tag_name << ">.\n";
                        } else if (tags.top().name != tag_name) {
                            fout << "HTML Syntax Error [Line " << line.line_no << "]: Mismatched closing tag </" << tag_name 
                                 << "> (expected </" << tags.top().name << "> from line " << tags.top().line_no << ").\n";
                            tags.pop();
                        } else {
                            tags.pop();
                        }
                    } else {
                        tags.push({tag_name, line.line_no});
                    }
                }
            }
            pos = end_pos + 1;
        }
    }

    while (!tags.empty()) {
        fout << "HTML Syntax Error [Line " << tags.top().line_no << "]: Unclosed tag <" << tags.top().name << ">.\n";
        tags.pop();
    }
}

void checkCSSSyntax(const std::vector<LineInfo>& lines, std::ofstream& fout) {
    bool in_block = false;

    for (const auto& line : lines) {
        std::string txt = trim(line.clean_text);
        if (txt.empty()) continue;

        for (char c : txt) {
            if (c == '{') in_block = true;
            if (c == '}') in_block = false;
        }

        if (in_block && txt != "{" && txt != "}") {
            if (txt.find(':') == std::string::npos) {
                fout << "CSS Error [Line " << line.line_no << "]: Property declaration missing key-value colon separation.\n";
            } else if (txt.back() != ';' && txt.back() != '{') {
                fout << "CSS Warning [Line " << line.line_no << "]: Rule declaration missing trailing semicolon ';'.\n";
            }
        }
    }
}

void checkSemicolonLanguages(const std::vector<LineInfo>& lines, std::ofstream& fout) {
    for (const auto& line : lines) {
        std::string txt = trim(line.clean_text);
        if (txt.empty()) continue;

        char last = txt.back();
        if (last != ';' && last != '{' && last != '}' && last != ':' && last != ',' && last != '(' && last != ')') {
            if (txt.rfind("#include", 0) != 0 && txt.rfind("using", 0) != 0 && txt.rfind("import", 0) != 0) {
                fout << "Syntax Warning [Line " << line.line_no << "]: Statement missing trailing semicolon ';'.\n";
            }
        }
    }
}

// ============================================================================
// MAIN PIPELINE DRIVER
// ============================================================================

int main() {
    std::string filename;
    std::cout << "Enter the source file to run syntax check: ";
    if (!(std::cin >> filename)) return 1;

    std::ifstream input(filename);
    if (!input.is_open()) {
        std::cerr << "Error: Could not locate or open target file '" << filename << "'.\n";
        return 1;
    }

    Language lang = detectLanguage(filename);
    std::cout << "Target File Extension Detected As: " << getLanguageName(lang) << "\n";

    std::ofstream fout("Results.txt");
    if (!fout.is_open()) {
        std::cerr << "Error: Write error when opening Results.txt\n";
        return 1;
    }

    std::vector<LineInfo> lines;
    std::string line_buf;
    int line_counter = 1;

    while (std::getline(input, line_buf)) {
        lines.push_back({line_counter++, line_buf, ""});
    }
    input.close();

    stripComments(lines, lang);

    fout << "========================================================\n";
    fout << " SYNTAX ANALYSIS REPORT: " << getLanguageName(lang) << "\n";
    fout << " Target File: " << filename << "\n";
    fout << " Analyzed Lines: " << lines.size() << "\n";
    fout << "========================================================\n\n";

    fout << "--- [1] DELIMITER & BRACKET MATCHING ---\n";
    checkBracketBalance(lines, lang, fout);

    fout << "\n--- [2] STRING & QUOTE INTEGRITY ---\n";
    checkQuotes(lines, lang, fout);

    fout << "\n--- [3] LANGUAGE RULES & VALIDATION ---\n";
    switch (lang) {
        case PYTHON:
            checkPythonSyntax(lines, fout);
            break;
        case HTML:
            checkHTMLSyntax(lines, fout);
            break;
        case CSS:
            checkCSSSyntax(lines, fout);
            break;
        case C_LANG:
        case CPP:
        case CS:
        case JAVA:
        case DART:
            checkSemicolonLanguages(lines, fout);
            break;
        case JS:
        case TS:
            break;
        default:
            fout << "Generic language detection: basic bracket and quote checking completed.\n";
            break;
    }

    fout << "\n========================================================\n";
    fout << " Analysis Finished. Full report saved to 'Results.txt'\n";
    fout << "========================================================\n";

    fout.close();
    std::cout << "Analysis complete. Results exported to 'Results.txt'.\n";
    return 0;
}