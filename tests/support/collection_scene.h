#pragma once
#include <cstdio>
#include <cstdlib>
#include <micula/micula.h>

using namespace micula;
using Hand = Surface::Hand;
#define CHECK(expr)                                                                                               \
    do {                                                                                                          \
        if (!(expr)) {                                                                                            \
            std::fprintf(stderr, "line %d: %s\n", __LINE__, #expr);                                               \
            std::exit(1);                                                                                         \
        }                                                                                                         \
    } while (0)

template<class Control>
struct CollectionScene : Surface {
    Control *control;
    CollectionScene() {
        content = std::make_unique<View>();
        content->host = this;
        content->rect = Rect(0, 0, 320, 240);
        control = content->Add(new Control);
        control->rect = Rect(0, 0, 280, 180);
    }
    void Arrange() {
        Room room{};
        room.width = 280;
        room.height = 180;
        room.spec = &control->layout->spec;
        control->layout->Arrange(room, control->rect);
        control->layout->Glide(0);
    }
};
