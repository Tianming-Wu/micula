#include <micula/button.h>
#ifndef PROBE_baseline
#include "icons.h"
#endif
int main() {
    micula::Button b(L"Probe",micula::ButtonStyle::Standard,[]{});
#ifdef PROBE_used
    b.glyph=micula::vector_icon::Animated<icons::ring>(24,icons::sweep);
#else
    b.glyph=micula::glyph::kSettings;
#endif
    return b.Animating() ? 1 : 0;
}
