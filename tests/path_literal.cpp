#include <micula/path_literal.h>
#include <cstdio>
#include <cstring>

namespace vi = micula::vector_icon;
constexpr auto curves=vi::CompilePath("M1,1 L3 4 Q.5 -1 2 2 C1 2 3 4 5 6 Z M0 0 H1 V2");
static_assert(curves.count==8 && curves.commands[2].v[0]==.5f);

int main() {
    for(auto bad : {"L1 1","M0 0 A3 3 0 0 2 4 5","M1 2 Q1 2","M. .","M0 0 X"}) {
        char input[32]{};
        std::memcpy(input,bad,std::strlen(bad));
        std::memset(input+std::strlen(bad),' ',31-std::strlen(bad));
        try {
            (void)vi::CompilePath(input);
        } catch (const char *) {
            continue;
        }
        std::fprintf(stderr, "Accepted invalid path %s\n", bad);
        return 1;
    }
}
