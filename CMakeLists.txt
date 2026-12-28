cmake_minimum_required(VERSION 3.20)

# The version is written down once, in the header, and read back out of it here. The header owns
# it because the library is header-only: somebody who fetches include/micula and never runs CMake
# still gets the numbers, which a generated header would not give them. See include/micula/version.h.
file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/include/micula/version.h" _micula_version_lines
     REGEX "^#define MICULA_VERSION_(MAJOR|MINOR|PATCH) ")
# Reading the version is the one thing here that is not re-done by a build: the numbers are baked
# into micula-config-version.cmake at *configure* time, which is what find_package answers with, so
# a bump followed by only a build installs a package that still says the previous version. This is
# what makes editing version.h re-run CMake, which is the only other thing that would.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS include/micula/version.h)
set(_micula_version_parts "")
foreach(_part MAJOR MINOR PATCH)
    # No ^ anchor: file(STRINGS) hands back a list, which reaches string() as one string joined
    # with semicolons, so only the first line would ever be at the start of it.
    string(REGEX MATCH "#define MICULA_VERSION_${_part} ([0-9]+)" _match "${_micula_version_lines}")
    if(NOT _match)
        message(FATAL_ERROR "include/micula/version.h does not define MICULA_VERSION_${_part}")
    endif()
    list(APPEND _micula_version_parts "${CMAKE_MATCH_1}")
endforeach()
list(JOIN _micula_version_parts "." _micula_version)
unset(_match)
unset(_part)

project(micula VERSION ${_micula_version} DESCRIPTION "A small Fluent control set for plain Win32" LANGUAGES CXX)

if(NOT WIN32)
    message(FATAL_ERROR "Micula is a Windows library: it draws with Direct2D over DirectComposition.")
endif()

# Header-only. The target carries the include path, the language level and the system
# libraries; there is nothing to compile until a program includes it.
add_library(micula INTERFACE)
add_library(micula::micula ALIAS micula)

target_include_directories(micula INTERFACE
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>)
target_compile_features(micula INTERFACE cxx_std_17)
# window.h calls the wide API throughout, so a consumer has to compile with UNICODE as
# well: without it its own <windows.h> still answers with the A variants, and whatever
# it hands in -- a class name, a font name -- is a byte string these wide calls read as
# UTF-16. On the library rather than on the examples, because the header *is* the
# interface.
target_compile_definitions(micula INTERFACE UNICODE _UNICODE)
# `WS_EX_NOREDIRECTIONBITMAP` sits behind `WINVER >= 0x0602` in some SDKs -- MinGW-w64's,
# whose default is lower, is one -- and this window is Windows 10+ by construction. Said
# out loud rather than inherited, so the same source builds under more than one toolchain.
target_compile_definitions(micula INTERFACE WINVER=0x0A00 _WIN32_WINNT=0x0A00)
# MSVC gets these from window.h's #pragma comment lines as well; other toolchains need them
# spelled out. UIAutomationCore is deliberately not here: the four functions used out of it are
# looked up at run time (see the UIA section of window.h), because MinGW-w64 ships no import
# library for it, and a load-time dependency on an export is what frameclock::Resolve exists to
# avoid in the first place.
target_link_libraries(micula INTERFACE
    d2d1 d3d11 dxgi dcomp dwrite dwmapi imm32 windowscodecs user32 gdi32 ole32 oleaut32 advapi32 shell32)

option(MICULA_BUILD_EXAMPLES "Build the examples" ${PROJECT_IS_TOP_LEVEL})
# Draw what the layouts worked out, over the pages in the examples: the rectangle each widget was
# arranged into, the rectangle a widget is gliding toward while it is not there yet, the box its own
# layout places children in, and the page's clip. Off by default -- it is a thing to look at while a
# layout is being written rather than a thing to ship -- and a build that has it can still turn it
# off at run time with `micula::debug::layout = false`, without a rebuild.
option(MICULA_DEBUG_LAYOUT "Build the examples with the layout debug overlay" OFF)
if(MICULA_BUILD_EXAMPLES)
    # The examples are written against the tree. Each is a *console* program rather than a WIN32
    # one because of its `--dump`: the rectangles a layout came out as are printed instead of drawn,
    # and that needs somewhere to print. Each drops the console it was given when it was launched from
    # Explorer and keeps the one it was launched from a terminal with.
    #
    # nav is the pane's playground: the style, the width, the scrim, the key behaviour and the pane's
    # own button are each a control on the page the window opens on, and the same state can be asked
    # for on the command line. settings is the window in the README screenshot -- a rail, four pages of
    # cards, and the system folder picker behind one of them.
    add_executable(micula-localization-demo WIN32 examples/localization/localization.cpp)
    target_link_libraries(micula-localization-demo PRIVATE micula::micula)
    if(MINGW)
        target_link_options(micula-localization-demo PRIVATE -municode)
    elseif(MSVC)
        target_compile_options(micula-localization-demo PRIVATE /utf-8)
    endif()
    add_executable(micula-gallery examples/gallery/gallery.cpp)
    target_link_libraries(micula-gallery PRIVATE micula::micula)
    add_executable(micula-vector-icons examples/vector_icon/demo.cpp)
    target_link_libraries(micula-vector-icons PRIVATE micula::micula)
    add_executable(micula-nav examples/nav/nav.cpp)
    target_link_libraries(micula-nav PRIVATE micula::micula)
    add_executable(micula-settings examples/settings/settings.cpp)
    target_link_libraries(micula-settings PRIVATE micula::micula)
    add_executable(micula-cards examples/cards/cards.cpp)
    target_link_libraries(micula-cards PRIVATE micula::micula)
    add_executable(micula-tree-demo examples/tree/tree.cpp)
    target_link_libraries(micula-tree-demo PRIVATE micula::micula)
    add_executable(micula-list-demo examples/list/list.cpp)
    target_link_libraries(micula-list-demo PRIVATE micula::micula)
    add_executable(micula-local-drag examples/local-drag/local_drag.cpp)
    target_link_libraries(micula-local-drag PRIVATE micula::micula)
    add_executable(micula-text-styling examples/text_styling/demo.cpp)
    target_link_libraries(micula-text-styling PRIVATE micula::micula)
    add_executable(micula-text-drag examples/text-drag/text_drag.cpp)
    target_link_libraries(micula-text-drag PRIVATE micula::micula)
    add_executable(micula-caption-demo WIN32 examples/caption/caption.cpp)
    target_link_libraries(micula-caption-demo PRIVATE micula::micula)
    add_executable(micula-tabs-demo WIN32 examples/tabs/tabs.cpp)
    target_link_libraries(micula-tabs-demo PRIVATE micula::micula)
    add_executable(micula-chart-demo WIN32 examples/chart/chart.cpp)
    target_link_libraries(micula-chart-demo PRIVATE micula::micula)
    add_executable(micula-radial-demo WIN32 examples/chart/radial.cpp)
    target_link_libraries(micula-radial-demo PRIVATE micula::micula)
    if(MICULA_DEBUG_LAYOUT)
        target_compile_definitions(micula-gallery PRIVATE MICULA_DEBUG_LAYOUT=1)
        target_compile_definitions(micula-nav PRIVATE MICULA_DEBUG_LAYOUT=1)
        target_compile_definitions(micula-settings PRIVATE MICULA_DEBUG_LAYOUT=1)
        target_compile_definitions(micula-cards PRIVATE MICULA_DEBUG_LAYOUT=1)
    endif()
    # The entry point is wmain, which MSVC's linker finds on its own from the subsystem (and from
    # the startup code, for a console program) and MinGW's does not: without -municode it looks for
    # WinMain and the link fails on the one symbol the program never mentions. The folder picker is
    # a shell interface, which MSVC is told about by a `#pragma comment` in settings.cpp and MinGW by
    # naming the library here.
    if(MINGW)
        target_link_options(micula-gallery PRIVATE -municode)
        target_link_options(micula-nav PRIVATE -municode)
        target_link_options(micula-settings PRIVATE -municode)
        target_link_options(micula-cards PRIVATE -municode)
        target_link_options(micula-tree-demo PRIVATE -municode)
        target_link_options(micula-list-demo PRIVATE -municode)
        target_link_options(micula-local-drag PRIVATE -municode)
        target_link_options(micula-text-styling PRIVATE -municode)
        target_link_options(micula-text-drag PRIVATE -municode)
        target_link_options(micula-caption-demo PRIVATE -municode)
        target_link_options(micula-tabs-demo PRIVATE -municode)
        target_link_options(micula-chart-demo PRIVATE -municode)
        target_link_options(micula-radial-demo PRIVATE -municode)
        target_link_libraries(micula-settings PRIVATE shell32)
    endif()
    if(MSVC)
        # /utf-8 because the examples' own strings are Chinese and MSVC reads a source file in the
        # system code page otherwise: on a machine set to 936 that turns every literal in it into
        # mojibake, and the compiler then reports the string as an unterminated one. On the examples
        # rather than on the library, whose headers stay ASCII for exactly this reason -- see the
        # note over glyphs.h.
        target_compile_options(micula-gallery PRIVATE /W4 /permissive- /utf-8)
        target_compile_options(micula-nav PRIVATE /W4 /permissive- /utf-8)
        target_compile_options(micula-settings PRIVATE /W4 /permissive- /utf-8)
        target_compile_options(micula-cards PRIVATE /W4 /permissive- /utf-8)
        target_compile_options(micula-tree-demo PRIVATE /W4 /permissive- /utf-8)
        target_compile_options(micula-list-demo PRIVATE /W4 /permissive- /utf-8)
        target_compile_options(micula-local-drag PRIVATE /W4 /permissive- /utf-8)
        target_compile_options(micula-text-styling PRIVATE /W4 /permissive- /utf-8)
        target_compile_options(micula-text-drag PRIVATE /W4 /permissive- /utf-8)
        target_compile_options(micula-caption-demo PRIVATE /W4 /permissive- /utf-8)
        target_compile_options(micula-tabs-demo PRIVATE /W4 /permissive- /utf-8)
        target_compile_options(micula-chart-demo PRIVATE /W4 /permissive- /utf-8)
        target_compile_options(micula-radial-demo PRIVATE /W4 /permissive- /utf-8)
    endif()
endif()

include(CMakePackageConfigHelpers)
include(GNUInstallDirs)
install(DIRECTORY include/micula DESTINATION ${CMAKE_INSTALL_INCLUDEDIR} PATTERN "glb.h" EXCLUDE)
install(TARGETS micula EXPORT micula-targets)
install(EXPORT micula-targets FILE micula-config.cmake NAMESPACE micula::
        DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/micula)
# Without this file `find_package(micula 0.2)` is a request nothing can answer: it is what turns
# the version into a check. SameMinorVersion, because this is 0.x -- a minor version may break,
# so a request for one must not be answered with another.
write_basic_package_version_file(
    "${CMAKE_CURRENT_BINARY_DIR}/micula-config-version.cmake"
    VERSION ${PROJECT_VERSION}
    COMPATIBILITY SameMinorVersion)
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/micula-config-version.cmake"
        DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/micula)

option(MICULA_BUILD_TESTS "Build control regression checks" OFF)
if(MICULA_BUILD_TESTS)
    enable_testing()
    foreach(_test IN ITEMS probe controls tree)
        add_executable(micula-localization-${_test} tests/localization/${_test}.cpp)
        target_link_libraries(micula-localization-${_test} PRIVATE micula::micula)
        if(MSVC)
            target_compile_options(micula-localization-${_test} PRIVATE /utf-8)
        endif()
        add_test(NAME micula-localization-${_test} COMMAND micula-localization-${_test})
    endforeach()
    add_executable(micula-portable-input-test tests/portable_input.cpp)
    target_link_libraries(micula-portable-input-test PRIVATE micula::micula)
    add_test(NAME micula-portable-input COMMAND micula-portable-input-test)
    add_executable(micula-portable-drawing-test tests/portable_drawing.cpp)
    target_link_libraries(micula-portable-drawing-test PRIVATE micula::micula)
    add_test(NAME micula-portable-drawing COMMAND micula-portable-drawing-test)
    add_executable(micula-control-borders-test tests/control_borders.cpp)
    target_link_libraries(micula-control-borders-test PRIVATE micula::micula)
    add_test(NAME micula-control-borders COMMAND micula-control-borders-test)
    add_executable(micula-page-transition-test tests/page_transition.cpp)
    target_link_libraries(micula-page-transition-test PRIVATE micula::micula)
    add_test(NAME micula-page-transition COMMAND micula-page-transition-test)
    add_executable(micula-toggle-switch-test tests/toggle_switch.cpp)
    target_link_libraries(micula-toggle-switch-test PRIVATE micula::micula)
    add_test(NAME micula-toggle-switch COMMAND micula-toggle-switch-test)
    add_executable(micula-pointer-test tests/pointer.cpp)
    target_link_libraries(micula-pointer-test PRIVATE micula::micula)
    add_test(NAME micula-pointer COMMAND micula-pointer-test)
    add_executable(micula-local-drag-test tests/local_drag.cpp)
    target_link_libraries(micula-local-drag-test PRIVATE micula::micula)
    add_test(NAME micula-local-drag COMMAND micula-local-drag-test)
    add_executable(micula-drop-down-test tests/drop_down.cpp)
    target_link_libraries(micula-drop-down-test PRIVATE micula::micula)
    add_test(NAME micula-drop-down COMMAND micula-drop-down-test)
    add_executable(micula-drag-drop-test tests/drag_drop.cpp)
    target_link_libraries(micula-drag-drop-test PRIVATE micula::micula)
    add_test(NAME micula-drag-drop COMMAND micula-drag-drop-test)
    enable_language(RC)
    add_executable(micula-image-view-test tests/image_view.cpp tests/image_view.rc)
    target_link_libraries(micula-image-view-test PRIVATE micula::micula)
    add_test(NAME micula-image-view COMMAND micula-image-view-test)
    add_executable(micula-app-loop-test tests/app_loop.cpp)
    target_link_libraries(micula-app-loop-test PRIVATE micula::micula)
    add_test(NAME micula-app-loop COMMAND micula-app-loop-test)

    add_executable(micula-shortcut-test tests/shortcut.cpp)
    target_link_libraries(micula-shortcut-test PRIVATE micula::micula)
    add_test(NAME micula-shortcut COMMAND micula-shortcut-test)

    add_executable(micula-dialog-test tests/dialog.cpp)
    target_link_libraries(micula-dialog-test PRIVATE micula::micula)
    add_test(NAME micula-dialog COMMAND micula-dialog-test)

    add_executable(micula-caption-buttons-test tests/caption_buttons.cpp)
    target_link_libraries(micula-caption-buttons-test PRIVATE micula::micula)
    add_test(NAME micula-caption-buttons COMMAND micula-caption-buttons-test)
    add_executable(micula-color-picker-test tests/color_picker.cpp)
    target_link_libraries(micula-color-picker-test PRIVATE micula::micula)
    add_test(NAME micula-color-picker COMMAND micula-color-picker-test)
    if(TARGET micula-text-styling)
        add_test(NAME micula-text-styling-demo COMMAND micula-text-styling --check)
    endif()
    add_executable(micula-text-styling-test tests/text_styling.cpp)
    target_link_libraries(micula-text-styling-test PRIVATE micula::micula)
    add_test(NAME micula-text-styling COMMAND micula-text-styling-test)

    add_executable(micula-markdown-test tests/markdown.cpp tests/image_view.rc)
    target_link_libraries(micula-markdown-test PRIVATE micula::micula)
    add_test(NAME micula-markdown COMMAND micula-markdown-test)
    add_executable(micula-scroll-render-test tests/scroll_render.cpp)
    target_link_libraries(micula-scroll-render-test PRIVATE micula::micula)
    add_test(NAME micula-scroll-render COMMAND micula-scroll-render-test)
    add_executable(micula-tree-test tests/tree_view.cpp)
    target_link_libraries(micula-tree-test PRIVATE micula::micula)
    add_test(NAME micula-tree COMMAND micula-tree-test)
    add_executable(micula-list-test tests/list_view.cpp)
    target_link_libraries(micula-list-test PRIVATE micula::micula)
    add_test(NAME micula-list COMMAND micula-list-test)
    add_executable(micula-tree-benchmark EXCLUDE_FROM_ALL tests/tree_benchmark.cpp)
    target_link_libraries(micula-tree-benchmark PRIVATE micula::micula psapi)
    foreach(_case IN ITEMS verify damage)
        add_executable(micula-icon-${_case} examples/vector_icon/${_case}.cpp)
        target_link_libraries(micula-icon-${_case} PRIVATE micula::micula)
        add_test(NAME micula-icon-${_case} COMMAND micula-icon-${_case})
    endforeach()
    add_executable(micula-tabs-test tests/tab_strip.cpp)
    target_link_libraries(micula-tabs-test PRIVATE micula::micula)
    add_test(NAME micula-tabs COMMAND micula-tabs-test)
    add_executable(micula-chart-test tests/chart.cpp)
    target_link_libraries(micula-chart-test PRIVATE micula::micula)
    add_test(NAME micula-chart COMMAND micula-chart-test)
    add_executable(micula-radial-test tests/radial.cpp)
    target_link_libraries(micula-radial-test PRIVATE micula::micula)
    add_test(NAME micula-radial COMMAND micula-radial-test)
    add_executable(micula-chart-benchmark EXCLUDE_FROM_ALL tests/chart_benchmark.cpp)
    target_link_libraries(micula-chart-benchmark PRIVATE micula::micula)
endif()

if(MICULA_BUILD_EXAMPLES AND MSVC)
    add_executable(micula-viewport3d examples/viewport3d/demo.cpp)
    target_compile_options(micula-viewport3d PRIVATE /utf-8)
    target_link_libraries(micula-viewport3d PRIVATE micula::micula d3dcompiler)
    if(MICULA_BUILD_TESTS)
        add_test(NAME micula-viewport3d COMMAND micula-viewport3d --render viewport-regression.png)
    endif()
endif()

option(MICULA_BUILD_GLB "Build the optional CPU-only GLB reader (cgltf and MikkTSpace)" OFF)
option(MICULA_BUILD_GLB_PREVIEW "Build the experimental Windows GLB viewer and reader" OFF)
if(MICULA_BUILD_GLB OR (MICULA_BUILD_GLB_PREVIEW AND MSVC))
    add_subdirectory(modules/glb)
    if(MICULA_BUILD_TESTS)
        add_executable(micula-glb-test tests/glb.cpp)
        target_link_libraries(micula-glb-test PRIVATE micula::glb)
        add_test(NAME micula-glb-reader COMMAND micula-glb-test)
    endif()
endif()
if(MICULA_BUILD_GLB_PREVIEW AND MSVC)
    add_subdirectory(examples/glb)
endif()
