#pragma once

#include "syntax_c_family.h"

namespace micula::Syntax {

inline SyntaxRules Cpp(CppStandard standard = CppStandard::Latest) {
    switch (standard) {
    case CppStandard::Cpp11: return c_family::Rules<true, 2011>();
    case CppStandard::Cpp14: return c_family::Rules<true, 2014>();
    case CppStandard::Cpp17: return c_family::Rules<true, 2017>();
    case CppStandard::Cpp20: return c_family::Rules<true, 2020>();
    case CppStandard::Cpp23: return c_family::Rules<true, 2023>();
    case CppStandard::Cpp26: return c_family::Rules<true, 2026>();
    }
    return nullptr;
}

} // namespace micula::Syntax
