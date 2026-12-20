#pragma once

#include <micula/translation.h>
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <set>

namespace tr {
namespace fs = std::filesystem;
using std::string;
using std::string_view;
using std::vector;
using std::runtime_error;

inline string read(const fs::path &path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw runtime_error("cannot read " + path.u8string());
    string data((std::istreambuf_iterator<char>(in)), {});
    if (in.bad()) throw runtime_error("read failed: " + path.u8string());
    return data;
}

inline bool identifier(char c) {
    return std::isalnum(static_cast<unsigned char>(c)) || c == '_';
}

struct Token {
    enum Kind { Other, Narrow, Wide, Raw, End } kind;
    string_view bytes;
    size_t start, line;
};

// Literal-only scanner. Never preprocess or execute a translation file.
class Lexer {
    const string &s;
    size_t pos = 0, line = 1;
    void advance(size_t end) {
        line += std::count(s.begin() + pos, s.begin() + end, '\n');
        pos = end;
    }
public:
    string file;
    std::map<size_t,string> notes;
    Lexer(const string &bytes, const fs::path &path) : s(bytes), file(path.generic_u8string()) {
        if (s.compare(0, 3, "\xef\xbb\xbf") == 0) pos = 3;
    }
    string at(size_t n) const { return file + ":" + std::to_string(n); }
    Token next() {
        while (pos < s.size()) {
            if (std::isspace(static_cast<unsigned char>(s[pos]))) { advance(pos+1); continue; }
            if (s.compare(pos, 2, "//") == 0) {
                size_t end = s.find('\n', pos+2);
                while (end != string::npos && (s[end-1] == '\\' ||
                       (s[end-1] == '\r' && s[end-2] == '\\'))) end = s.find('\n', end+1);
                if (s.compare(pos,6,"// tr:")==0) {
                    auto text=s.substr(pos+6,end==string::npos ? end : end-pos-6);
                    if (!text.empty() && text.back()=='\r') text.pop_back();
                    text.erase(0,text.find_first_not_of(" \t"));
                    if (!text.empty()) notes[line]=text;
                }
                advance(std::min(end, s.size()));
                continue;
            }
            if (s.compare(pos, 2, "/*") == 0) {
                auto end = s.find("*/", pos+2);
                if (end == string::npos) throw runtime_error(at(line) + ": unfinished comment");
                advance(end+2);
                continue;
            }
            break;
        }
        if (pos == s.size()) return {Token::End, {}, pos, line};
        const size_t start = pos, n = line;
        auto take = [&](Token::Kind kind, size_t end) {
            advance(end);
            return Token{kind, string_view(s).substr(start, end-start), start, n};
        };
        for (string_view prefix : {"R\"", "LR\"", "u8R\"", "uR\"", "UR\""}) {
            if (s.compare(start, prefix.size(), prefix) != 0) continue;
            auto left = start+prefix.size(), paren = s.find('(', left);
            if (paren == string::npos || paren-left > 16) throw runtime_error(at(n)+": invalid raw literal");
            auto last = ")" + s.substr(left, paren-left) + "\"";
            auto close = s.find(last, paren+1);
            if (close == string::npos) throw runtime_error(at(n)+": unfinished raw literal");
            return take(Token::Raw, close+last.size());
        }
        bool wide = s.compare(start, 2, "L\"") == 0;
        size_t q = start + (wide ? 1 : 0);
        if (s[q] == '"' || s[q] == '\'') {
            for (size_t i = q+1; i < s.size(); ++i) {
                if (s[i] == s[q]) return take(wide ? Token::Wide :
                    (s[q] == '"' ? Token::Narrow : Token::Other), i+1);
                if (s[i] == '\n') break;
                if (s[i] == '\\') {
                    ++i;
                    if (i+1 < s.size() && s[i] == '\r' && s[i+1] == '\n') ++i;
                }
            }
            throw runtime_error(at(n)+": unfinished quoted literal");
        }
        size_t end = start+1;
        if (identifier(s[start])) {
            const bool number = std::isdigit(static_cast<unsigned char>(s[start]));
            while (end < s.size() && (identifier(s[end]) || (number && s[end]=='\''))) ++end;
        }
        return take(Token::Other, end);
    }
};

inline void validateId(string_view id, const string &where) {
    if (id.empty() || id.front()=='.' || id.back()=='.' || id.find("..")!=string::npos ||
        id.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.-")!=string::npos)
        throw runtime_error(where+": expected an ASCII translation ID");
}

struct Ids {
    std::map<micula::TranslationId, std::pair<string,string>> ids;
    void record(const string &id, const string &where) {
        validateId(id, where);
        auto hit = ids.emplace(micula::MakeTranslationId(id), std::make_pair(id,where));
        const auto &first = hit.first->second;
        if (!hit.second && first.first != id)
            throw runtime_error(where+": hash collision: "+id+" / "+first.first+" at "+first.second);
    }
};

inline void appendUnicode(string &s, uint32_t n, const string &where) {
    if (n > 0x10ffff || (n>=0xd800 && n<=0xdfff)) throw runtime_error(where+": invalid Unicode scalar");
    if (n < 128) { s += char(n); return; }
    int count = n < 2048 ? 1 : n < 65536 ? 2 : 3;
    s += char((count==1 ? 0xc0 : count==2 ? 0xe0 : 0xf0) | (n >> (6*count)));
    while (count--) s += char(0x80 | ((n >> (6*count)) & 63));
}

inline string decode(string_view literal, const string &where) {
    auto s = literal.substr(2, literal.size()-3);
    string out;
    for (size_t i=0; i<s.size(); ++i) {
        if (s[i] != '\\') { out += s[i]; continue; }
        const char c = s[++i];
        switch (c) {
        case '0':
            if (i+1<s.size() && s[i+1]>='0' && s[i+1]<='7')
                throw runtime_error(where+": split adjacent literals after \\0 before an octal digit");
            out += '\0'; break;
        case 'n': out += '\n'; break;
        case 'r': out += '\r'; break;
        case 't': out += '\t'; break;
        case '\\': case '"': case '\'': case '?': out += c; break;
        case 'u': case 'U': {
            uint32_t n = 0;
            for (int j = 0; j < (c=='u' ? 4 : 8); ++j) {
                if (++i >= s.size() || !std::isxdigit(static_cast<unsigned char>(s[i])))
                    throw runtime_error(where+": bad Unicode escape");
                n = n*16 + (s[i]<='9' ? s[i]-'0' : (s[i]|32)-'a'+10);
            }
            appendUnicode(out,n,where);
            break;
        }
        default: throw runtime_error(where+": unsupported escape");
        }
    }
    return out;
}

constexpr string_view pending = "/*micula:pending*/";
struct Entry {
    string where, value;
    size_t begin, end;
    bool todo;
};
struct Catalog {
    string bytes;
    vector<string> order;
    std::map<string,Entry> entries;
    bool trailingComma = true;
    Catalog(const fs::path &path, Ids &ids, bool optional = false) {
        if (optional && !fs::exists(path)) return;
        bytes = read(path);
        Lexer lex(bytes,path);
        auto t = lex.next();
        auto expect = [&](string_view symbol) {
            if (t.bytes != symbol) throw runtime_error(lex.at(t.line)+": expected "+string(symbol));
            t = lex.next();
        };
        while (t.kind != Token::End) {
            expect("{");
            string where = lex.at(t.line);
            if (t.kind != Token::Narrow) throw runtime_error(where+": expected ID string");
            string id(t.bytes.substr(1,t.bytes.size()-2));
            ids.record(id,where);
            t = lex.next();
            expect(",");
            if (t.kind != Token::Wide) throw runtime_error(where+": expected L\"...\"");
            size_t start=t.start, end=start;
            size_t markerEnd=start;
            while (markerEnd && std::isspace(static_cast<unsigned char>(bytes[markerEnd-1]))) --markerEnd;
            bool todo = markerEnd>=pending.size() &&
                        bytes.compare(markerEnd-pending.size(),pending.size(),pending)==0;
            string value;
            do {
                value += decode(t.bytes,lex.at(t.line));
                end=t.start+t.bytes.size();
                t=lex.next();
            } while (t.kind==Token::Wide);
            expect("}");
            auto hit=entries.emplace(id,Entry{where,value,todo ? markerEnd-pending.size() : start,end,todo});
            if (!hit.second) throw runtime_error(where+": duplicate "+id+" also at "+hit.first->second.where);
            order.push_back(id);
            trailingComma = t.bytes==",";
            if (trailingComma) t=lex.next();
            else if (t.kind!=Token::End) throw runtime_error(lex.at(t.line)+": expected comma");
        }
    }
    const Entry *find(const string &id) const {
        auto it=entries.find(id);
        return it==entries.end() ? nullptr : &it->second;
    }
};

inline vector<string> parts(const string &s) {
    vector<string> result;
    size_t start=0;
    for (;;) {
        size_t end=s.find('\0',start);
        result.push_back(s.substr(start,end-start));
        if (end==string::npos) return result;
        start=end+1;
    }
}

inline std::multiset<size_t> arguments(const string &s, const string &where) {
    std::multiset<size_t> indices;
    for (size_t i=0; i<s.size();) {
        char c=s[i++];
        if (c!='{' && c!='}') continue;
        if (i<s.size() && s[i]==c) { ++i; continue; }
        if (c!='{' || i==s.size() || s[i]<'0' || s[i]>'9')
            throw runtime_error(where+": malformed placeholder");
        size_t n=0;
        while (i<s.size() && s[i]>='0' && s[i]<='9') {
            size_t d=s[i++]-'0';
            if (n>(SIZE_MAX-d)/10) throw runtime_error(where+": oversized placeholder");
            n=n*10+d;
        }
        if (i==s.size() || s[i++]!='}') throw runtime_error(where+": unterminated placeholder");
        indices.insert(n);
    }
    return indices;
}

inline void compare(const string &id, const Entry &base, const Entry &target) {
    auto a=parts(base.value), b=parts(target.value);
    string where=target.where+" "+id;
    if (a.size()!=b.size()) throw runtime_error(where+": list length differs from "+base.where);
    for (size_t i=0; i<a.size(); ++i) {
        if (a[i].empty()!=b[i].empty()) throw runtime_error(where+": empty slot mismatch at "+std::to_string(i));
        if (arguments(a[i],base.where)!=arguments(b[i],where))
            throw runtime_error(where+": placeholders differ at slot "+std::to_string(i)+" from "+base.where);
    }
}
} // namespace tr
