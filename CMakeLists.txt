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

# Template-heavy controls exceed the default COFF section limit in unoptimized GCC builds.
if(MINGW AND CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    add_compile_options($<$<COMPILE_LANGUAGE:CXX>:-Wa,-mbig-obj>)
endif()

include(CMakeDependentOption)
cmake_dependent_option(MICULA_BUILD_EXAMPLES "Build the interactive examples" "${PROJECT_IS_TOP_LEVEL}" "WIN32" OFF)
option(MICULA_BUILD_TESTS "Build control regression checks" OFF)
option(MICULA_BUILD_BENCHMARKS "Build performance and size measurements" OFF)
option(MICULA_DEBUG_LAYOUT "Show the layout overlay in examples" OFF)

if(MICULA_BUILD_TESTS)
    enable_testing()
    function(micula_test name source)
        set(target micula-${name}-test)
        add_executable(${target} tests/${source} ${ARGN})
        if(WIN32)
            target_link_libraries(${target} PRIVATE micula::micula)
        else()
            target_include_directories(${target} PRIVATE include)
            target_compile_features(${target} PRIVATE cxx_std_17)
        endif()
        if(MSVC)
            target_compile_options(${target} PRIVATE $<$<COMPILE_LANGUAGE:CXX>:/utf-8>)
        endif()
        add_test(NAME micula-${name} COMMAND ${target})
    endfunction()

    micula_test(localization-probe localization/probe.cpp)
    micula_test(path-literal path_literal.cpp)
    micula_test(portable-input portable_input.cpp)
    set_tests_properties(micula-localization-probe micula-portable-input micula-path-literal PROPERTIES LABELS portable)
endif()

include(GNUInstallDirs)
option(MICULA_BUILD_GLB "Build the optional CPU-only GLB reader (cgltf and MikkTSpace)" OFF)
cmake_dependent_option(MICULA_BUILD_GLB_PREVIEW "Build the experimental Windows GLB viewer and reader" OFF "WIN32;MSVC" OFF)
if(MICULA_BUILD_GLB OR MICULA_BUILD_GLB_PREVIEW)
    add_subdirectory(modules/glb)
    if(MICULA_BUILD_TESTS)
        add_executable(micula-glb-test tests/glb.cpp)
        target_link_libraries(micula-glb-test PRIVATE micula::glb)
        add_test(NAME micula-glb-reader COMMAND micula-glb-test)
        set_tests_properties(micula-glb-reader PROPERTIES LABELS portable)
    endif()
endif()

if(NOT WIN32)
    if(NOT MICULA_BUILD_TESTS OR MICULA_BUILD_BENCHMARKS)
        message(FATAL_ERROR "The UI and benchmarks require Windows. Use -DMICULA_BUILD_TESTS=ON for portable tests.")
    endif()
    return()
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


function(micula_example target)
    add_executable(${target} WIN32 ${ARGN})
    target_link_libraries(${target} PRIVATE micula::micula)
    if(MICULA_DEBUG_LAYOUT)
        target_compile_definitions(${target} PRIVATE MICULA_DEBUG_LAYOUT=1)
    endif()
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /permissive- /utf-8)
    elseif(MINGW)
        target_link_options(${target} PRIVATE -municode)
    endif()
endfunction()

if(MICULA_BUILD_EXAMPLES)
    micula_example(micula-gallery examples/gallery/main.cpp examples/gallery/inputs.cpp
        examples/gallery/cards.cpp examples/gallery/colors.cpp examples/gallery/actions.cpp)
    micula_example(micula-settings examples/settings/settings.cpp)
    micula_example(micula-tabs-demo examples/tabs/tabs.cpp)
    micula_example(micula-collections examples/collections/main.cpp
        examples/collections/list.cpp examples/collections/tree.cpp)
    micula_example(micula-chart-demo examples/chart/chart.cpp examples/chart/radial.cpp)
    micula_example(micula-local-drag examples/local-drag/local_drag.cpp)
    micula_example(micula-localization-demo examples/localization/localization.cpp)
    micula_example(micula-text-styling examples/text_styling/demo.cpp)
    micula_example(micula-vector-icons examples/vector_icon/demo.cpp)
    if(MSVC)
        micula_example(micula-viewport3d examples/viewport3d/demo.cpp)
        target_link_libraries(micula-viewport3d PRIVATE d3dcompiler)
    endif()

    # Launch two instances with different names for a cross-process OLE drop.
    add_executable(micula-text-drag EXCLUDE_FROM_ALL examples/text-drag/text_drag.cpp)
    target_link_libraries(micula-text-drag PRIVATE micula::micula)
    if(MINGW)
        target_link_options(micula-text-drag PRIVATE -municode)
    elseif(MSVC)
        target_compile_options(micula-text-drag PRIVATE /utf-8)
    endif()
endif()

include(CMakePackageConfigHelpers)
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


if(MICULA_BUILD_TESTS)
    enable_language(RC)
    micula_test(localization-controls localization/controls.cpp)
    micula_test(win32-drawing win32_drawing.cpp)
    micula_test(control-borders control_borders.cpp)
    micula_test(card-group card_group.cpp)
    micula_test(page-transition page_transition.cpp)
    micula_test(toggle-switch toggle_switch.cpp)
    micula_test(pointer pointer.cpp)
    micula_test(local-drag local_drag.cpp)
    micula_test(drop-down drop_down.cpp)
    micula_test(drag-drop drag_drop.cpp)
    micula_test(image-view image_view.cpp tests/image_view.rc)
    micula_test(app-loop app_loop.cpp)
    micula_test(shortcut shortcut.cpp)
    micula_test(dialog dialog.cpp)
    micula_test(caption-buttons caption_buttons.cpp)
    micula_test(color-picker color_picker.cpp)
    micula_test(text-styling text_styling.cpp)
    micula_test(text-integration text_integration.cpp)
    micula_test(markdown markdown.cpp tests/image_view.rc)
    micula_test(scroll-render scroll_render.cpp)
    micula_test(tree tree_view.cpp)
    micula_test(list list_view.cpp)
    micula_test(icon-verify vector_icon/verify.cpp)
    micula_test(icon-damage vector_icon/damage.cpp)
    micula_test(icon-navigation vector_icon/navigation.cpp)
    micula_test(tabs tab_strip.cpp)
    micula_test(chart chart.cpp)
    micula_test(radial radial.cpp)
    if(MSVC)
        add_executable(micula-viewport-test tests/viewport.cpp)
        target_compile_options(micula-viewport-test PRIVATE /utf-8)
        target_link_libraries(micula-viewport-test PRIVATE micula::micula)
        add_test(NAME micula-viewport3d COMMAND micula-viewport-test --render viewport-regression.png)
    endif()
endif()

if(MICULA_BUILD_BENCHMARKS)
    foreach(name IN ITEMS chart tree)
        add_executable(micula-${name}-benchmark benchmarks/${name}.cpp)
        target_link_libraries(micula-${name}-benchmark PRIVATE micula::micula)
    endforeach()
    target_link_libraries(micula-tree-benchmark PRIVATE psapi)
    foreach(mode IN ITEMS baseline unused used)
        add_executable(micula-icon-${mode} benchmarks/icon_size.cpp)
        target_compile_definitions(micula-icon-${mode} PRIVATE PROBE_${mode})
        target_link_libraries(micula-icon-${mode} PRIVATE micula::micula)
        if(MSVC)
            target_compile_options(micula-icon-${mode} PRIVATE /Gy /Gw)
            target_link_options(micula-icon-${mode} PRIVATE /OPT:REF /OPT:ICF)
        endif()
    endforeach()
    if(MSVC)
        add_executable(micula-viewport-benchmark benchmarks/viewport.cpp)
        target_link_libraries(micula-viewport-benchmark PRIVATE micula::micula)
        target_compile_options(micula-viewport-benchmark PRIVATE /utf-8)
    endif()
endif()

if(MICULA_BUILD_GLB_PREVIEW)
    add_subdirectory(examples/glb)
endif()
