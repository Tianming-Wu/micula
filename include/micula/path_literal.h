#pragma once
// Experimental C++17 path literal. Explicit absolute commands only.
#include <array>
#include <cstddef>
#include <string_view>

namespace micula::vector_icon {
struct Command {
    char op;
    float v[7];
};

namespace detail {
struct Reader {
    std::string_view s;
    constexpr void space() {
        while (!s.empty() && (s.front()==' ' || s.front()=='\t' ||
               s.front()=='\r' || s.front()=='\n')) s.remove_prefix(1);
    }
    constexpr bool digit() const { return !s.empty() && s.front()>='0' && s.front()<='9'; }
    constexpr float number(bool comma) {
        space();
        if (comma && !s.empty() && s.front()==',') { s.remove_prefix(1); space(); }
        bool neg = !s.empty() && s.front()=='-';
        if (neg || (!s.empty() && s.front()=='+')) s.remove_prefix(1);
        bool any = digit();
        double x = 0;
        while (digit()) {
            x = x*10 + (s.front()-'0');
            if (x > 1e6) throw "icon coordinate too large";
            s.remove_prefix(1);
        }
        if (!s.empty() && s.front()=='.') {
            s.remove_prefix(1);
            any = any || digit();
            double scale = .1;
            while (digit()) {
                x += scale*(s.front()-'0');
                scale *= .1;
                s.remove_prefix(1);
            }
        }
        if (!any) throw "expected decimal";
        return float(neg ? -x : x);
    }
};
}

template<std::size_t N> struct Path {
    std::array<Command,N> commands{};
    std::size_t count = 0;
};

template<std::size_t N>
constexpr auto CompilePath(const char (&literal)[N]) {
    detail::Reader r{{literal,N-1}};
    Path<N/2> path{};
    bool open = false;
    for (;;) {
        r.space();
        if (r.s.empty()) break;
        char op = r.s.front();
        r.s.remove_prefix(1);
        int n = op=='M'||op=='L' ? 2 : op=='H'||op=='V' ? 1 : op=='Q' ? 4 :
                op=='C' ? 6 : op=='A' ? 7 : op=='Z' ? 0 : -1;
        if (n<0 || (!open && op!='M')) throw "expected explicit absolute path command";
        Command c{op,{}};
        for (int i=0;i<n;++i) c.v[i]=r.number(i!=0);
        if (op=='A' && (c.v[0]<=0 || c.v[1]<=0 ||
            (c.v[3]!=0 && c.v[3]!=1) || (c.v[4]!=0 && c.v[4]!=1)))
            throw "invalid arc radius or flag";
        path.commands[path.count++]=c;
        open = op!='Z';
    }
    if (!path.count) throw "empty path";
    return path;
}
} // namespace micula::vector_icon
