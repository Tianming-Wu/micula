#pragma once
#include <micula/vector_icon.h>

namespace icons {
using namespace micula::vector_icon;
inline constexpr auto steps = CompilePath("M1 13 H5 V9 H10 V4 H15");
inline constexpr auto ring = CompilePath("M12 2 A10 10 0 0 1 12 22 A10 10 0 0 1 12 2 Z");
inline Frame sweep(double seconds, micula::ColorF ink) {
    const float t=float(std::fmod(seconds,1.6)/1.6);
    Frame f;
    f.width=2.4f;
    f.start=t;
    f.duty=.46f-.28f*std::cos(6.2831853f*t);
    f.gradient=true;
    f.from=micula::Rgb(0x008ED6);
    f.to=micula::Rgb(0xAD48DF);
    f.from.a=f.to.a=ink.a;
    return f;
}
inline Frame dots(double seconds, micula::ColorF ink) {
    auto f=sweep(seconds,ink);
    f.repeat=10;
    f.duty*=.65f;
    f.width=1.7f;
    return f;
}
}
