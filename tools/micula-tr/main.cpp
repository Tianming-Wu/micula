#include "catalog.h"
#include <chrono>
#include <optional>

namespace tr {
const char usage[] = R"(micula-tr (C++17)
  extract FILE_OR_DIR... [--base BASE.lang]
  check BASE.lang [TARGET.lang ...] [--source FILE_OR_DIR]...
  sync BASE.lang TARGET.lang [--write]
  export BASE.lang TARGET.lang [--previous OLD.lang] [--source FILE_OR_DIR]...
  import BASE.lang TARGET.lang PATCH.lang [--write] [--replace]
extract and export print UTF-8 JSON Lines. sync and import preview unless --write is specified.
)";

string quote(string_view s) {
    string result = "\"";
    for (unsigned char c : s) {
        if (c<32) {
            constexpr char digits[]="0123456789abcdef";
            result+="\\u00"; result+=digits[c>>4]; result+=digits[c&15];
        } else {
            if (c=='"' || c=='\\') result+='\\';
            result+=char(c);
        }
    }
    return result+'"';
}

struct SiteInfo { vector<string> locations, notes; };
using Sites = std::map<string,SiteInfo>;
void scanFile(const fs::path &file, Sites &sites, Ids &ids) {
    const auto s=read(file);
    Lexer lex(s,file);
    std::map<size_t,vector<string>> lines;
    Token previous{Token::End,{},0,0};
    for (auto t=lex.next();;previous=t,t=lex.next()) {
        if (t.kind==Token::End) break;
        if (t.kind!=Token::Narrow || previous.bytes=="operator") continue;
        auto p=t.start+t.bytes.size();
        if (s.compare(p,3,"_tr")!=0 || (p+3<s.size() && identifier(s[p+3]))) continue;
        string id(t.bytes.substr(1,t.bytes.size()-2));
        string where=lex.at(t.line);
        ids.record(id,where);
        sites[id].locations.push_back(where);
        lines[t.line].push_back(id);
    }
    for (const auto &note:lex.notes) {
        auto row=lines.find(note.first);
        if (row==lines.end()) row=lines.find(note.first+1);
        if (row!=lines.end()) for (const auto &id:row->second) sites[id].notes.push_back(note.second);
    }
}

Sites scan(const vector<fs::path> &paths, Ids &ids) {
    std::set<fs::path> files;
    static const std::set<fs::path> extensions={".cpp",".cc",".cxx",".h",".hpp",".hxx",".inl"};
    for (const auto &path : paths) {
        if (!fs::is_directory(path)) { files.insert(path); continue; }
        for (fs::recursive_directory_iterator it(path), end; it!=end; ++it) {
            const auto &p=it->path();
            if (it->is_directory()) {
                auto name=p.filename().u8string();
                if (name==".git" || name=="build" || name=="out" || name=="CMakeFiles")
                    it.disable_recursion_pending();
            } else if (it->is_regular_file() && extensions.count(p.extension())) files.insert(p);
        }
    }
    Sites sites;
    for (const auto &p:files) scanFile(p,sites,ids);
    return sites;
}

string arrayJson(const vector<string> &sites) {
    string result="[";
    for (const auto &s:sites) {
        if (result.size()>1) result+=',';
        result+=quote(s);
    }
    return result+"]";
}

string context(const SiteInfo &s) {
    return ",\"locations\":"+arrayJson(s.locations)+",\"notes\":"+arrayJson(s.notes);
}

void writeFile(const fs::path &path,const Catalog &old,const string &data) {
    if (fs::is_symlink(path)) throw runtime_error("refusing to replace a symlink");
    auto temp=path;
    temp+=".tmp-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
    if (fs::exists(temp)) throw runtime_error("temporary file already exists");
    try {
        std::ofstream out(temp,std::ios::binary);
        out.exceptions(std::ios::failbit|std::ios::badbit);
        out<<data;
        out.close();
        Ids ids;
        Catalog verify(temp,ids);
        if (fs::exists(path)) {
            if (read(path)!=old.bytes) throw runtime_error("target changed while processing");
            fs::permissions(temp,fs::status(path).permissions());
        } else if (!old.bytes.empty()) throw runtime_error("target disappeared");
        fs::rename(temp,path);
    } catch (...) {
        std::error_code ignored;
        fs::remove(temp,ignored);
        throw;
    }
}

void merge(const Catalog &base,const fs::path &path,const Catalog &target,
           const Catalog *patch,bool write,bool replace) {
    const auto &input=patch ? *patch : base;
    string output=target.bytes;
    const string nl=output.find("\r\n")!=string::npos ? "\r\n" : "\n";
    std::map<size_t,std::pair<size_t,string>,std::greater<size_t>> changes;
    string added;
    size_t count=0;
    for (const auto &id:input.order) {
        const auto &src=input.entries.at(id);
        const auto *original=base.find(id);
        if (!original) throw runtime_error(src.where+": unknown ID "+id);
        if (src.todo) throw runtime_error(src.where+": unresolved input "+id);
        compare(id,*original,src);
        const auto *old=target.find(id);
        if (old && !patch) continue;
        if (old && !old->todo) {
            if (src.value==old->value) continue;
            if (!replace) throw runtime_error(old->where+": "+id+" already translated, use --replace after review");
        }
        string pattern=input.bytes.substr(src.begin,src.end-src.begin);
        if (old) changes.emplace(old->begin,std::make_pair(old->end-old->begin,pattern));
        else {
            added+="{ \""+id+"\", ";
            if (!patch) added+=pending;
            added+=pattern+" },"+nl;
        }
        std::cout<<(old ? "update " : "add ")<<id<<'\n';
        ++count;
    }
    for (const auto &change:changes)
        output.replace(change.first,change.second.first,change.second.second);
    if (!added.empty()) {
        if (!output.empty() && output.back()!='\n') output+=nl;
        if (!target.trailingComma) output+=","+nl;
        output+=added;
    }
    if (write && count) writeFile(path,target,output);
    std::cout<<(write ? "applied " : "preview ")<<count<<'\n';
}

int run(const vector<string> &argv) {
    if (argv.empty() || argv[0]=="--help") { std::cout<<usage; return argv.empty()?2:0; }
    const auto &cmd=argv[0];
    vector<fs::path> files,sources;
    bool write=false,replace=false;
    fs::path previous,basePath;
    for (size_t i=1;i<argv.size();++i) {
        const auto &a=argv[i];
        auto path=[&]() {
            if (++i==argv.size()) throw runtime_error("missing path after "+a);
            return fs::u8path(argv[i]);
        };
        if (a=="--write" && (cmd=="sync" || cmd=="import")) write=true;
        else if (a=="--replace" && cmd=="import") replace=true;
        else if (a=="--previous" && cmd=="export") previous=path();
        else if (a=="--base" && cmd=="extract") basePath=path();
        else if (a=="--source" && (cmd=="check" || cmd=="export")) sources.push_back(path());
        else if (a.substr(0,2)=="--") throw runtime_error("unknown option: "+a);
        else files.push_back(fs::u8path(a));
    }
    Ids ids;
    if (cmd=="extract" && !files.empty()) {
        auto sites=scan(files,ids);
        std::optional<Catalog> known;
        if (!basePath.empty()) known.emplace(basePath,ids);
        for (auto &pair:sites) {
            if (known && known->find(pair.first)) continue;
            std::cout<<"{\"id\":"<<quote(pair.first)<<context(pair.second)<<"}\n";
        }
        return 0;
    }
    if (!((cmd=="check" && !files.empty()) || (cmd=="import" && files.size()==3) ||
          ((cmd=="sync" || cmd=="export") && files.size()==2))) throw runtime_error(usage);
    Catalog base(files[0],ids);
    if (base.order.empty()) throw runtime_error("empty base catalog");
    for (auto &pair:base.entries) {
        if (pair.second.todo) throw runtime_error(pair.second.where+": unresolved base ID "+pair.first);
        compare(pair.first,pair.second,pair.second);
    }
    auto sites=scan(sources,ids);
    if (cmd=="check") {
        int errors=0;
        for (auto &pair:sites)
            if (!base.find(pair.first) && pair.first.compare(0,7,"micula.")!=0) {
                std::cerr<<pair.second.locations.front()<<": missing base ID "<<pair.first<<'\n'; ++errors;
            }
        for (size_t i=1;i<files.size();++i) {
            Catalog target(files[i],ids);
            for (auto &id:base.order) {
                auto e=target.find(id);
                if (!e || e->todo) {
                    std::cerr<<(e ? e->where : files[i].u8string())<<(e ? ": pending " : ": missing ")<<id<<'\n';
                    ++errors;
                } else {
                    try { compare(id,base.entries.at(id),*e); }
                    catch (const runtime_error &ex) { std::cerr<<ex.what()<<'\n'; ++errors; }
                }
            }
            for (auto &id:target.order)
                if (!base.find(id) && id.compare(0,7,"micula.")!=0) {
                    std::cerr<<target.find(id)->where<<": extra "<<id<<'\n'; ++errors;
                }
        }
        std::cout<<base.order.size()<<" IDs, "<<files.size()-1<<" targets, "<<errors<<" errors\n";
        return errors?1:0;
    }
    if (write && files[1].extension()!=".lang")
        throw runtime_error("write target must be a .lang file");
    Catalog target(files[1],ids,true);
    if (cmd=="export") {
        std::optional<Catalog> before;
        if (!previous.empty()) before.emplace(previous,ids);
        for (auto &id:base.order) {
            auto &src=base.entries.at(id);
            auto e=target.find(id);
            auto old=before ? before->find(id) : nullptr;
            bool changed=before && (!old || old->value!=src.value);
            if (e && !e->todo && !changed) continue;
            std::cout<<"{\"id\":"<<quote(id)<<",\"source\":"<<quote(src.value)
                     <<",\"previous\":"<<(old ? quote(old->value) : "null")
                     <<",\"translation\":"<<(e && !e->todo ? quote(e->value) : "null")
                     <<context(sites[id])<<"}\n";
        }
        return 0;
    }
    if (fs::exists(files[1]) && fs::equivalent(files[0],files[1]))
        throw runtime_error("base and target must be different");
    std::optional<Catalog> patch;
    if (cmd=="import") patch.emplace(files[2],ids);
    merge(base,files[1],target,patch ? &*patch : nullptr,write,replace);
    return 0;
}
} // namespace tr

#if defined(_WIN32) && (defined(_MSC_VER) || defined(UNICODE))
int wmain(int argc,wchar_t **argv) {
#else
int main(int argc,char **argv) {
#endif
    try {
        std::vector<std::string> args;
        for (int i=1;i<argc;++i) args.push_back(std::filesystem::path(argv[i]).u8string());
        return tr::run(args);
    }
    catch (const std::exception &e) { std::cerr<<"micula-tr: "<<e.what()<<'\n'; return 2; }
}
