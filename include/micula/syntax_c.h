#pragma once

#include "syntax_c_family.h"

namespace micula::Syntax {

inline SyntaxRules C(CStandard standard = CStandard::Latest) {
    switch (standard) {
    case CStandard::C90: return c_family::Rules<false, 1990>();
    case CStandard::C99: return c_family::Rules<false, 1999>();
    case CStandard::C11: return c_family::Rules<false, 2011>();
    case CStandard::C17: return c_family::Rules<false, 2017>();
    case CStandard::C23: return c_family::Rules<false, 2023>();
    }
    return nullptr;
}

} // namespace micula::Syntax
