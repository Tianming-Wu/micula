enable_language(C)
set(deps "${CMAKE_BINARY_DIR}/glb-deps")
file(MAKE_DIRECTORY "${deps}")
function(glb_source repo name hash)
    file(DOWNLOAD "https://raw.githubusercontent.com/${repo}/${name}" "${deps}/${name}"
         EXPECTED_HASH SHA256=${hash} TLS_VERIFY ON TIMEOUT 60)
endfunction()
glb_source(jkuhlmann/cgltf/85cd62382dfea638278962690cf515023f33ed00 cgltf.h efb169dee911696b5d35fc8e3f7ea0c56d679debc529eba9ca6aa6443ba9d5e9)
set(mikk mmikk/MikkTSpace/3e895b49d05ea07e4c2133156cfa94369e19e409)
glb_source(${mikk} mikktspace.h 17fc433894f24c73753d548086cc4d8c5c0379f4a6edfb98b5da243e4f0bc3d0)
glb_source(${mikk} mikktspace.c de87e74107df766ce68108801262bd8d53899414236b59810509a8fc2a51e288)

add_library(micula-glb-reader STATIC glb.cpp "${deps}/mikktspace.c")
add_library(micula::glb ALIAS micula-glb-reader)
set_target_properties(micula-glb-reader PROPERTIES EXPORT_NAME glb)
target_compile_features(micula-glb-reader PUBLIC cxx_std_17)
target_include_directories(micula-glb-reader
    PUBLIC $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/../../include>
           $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
    PRIVATE "${deps}")
install(TARGETS micula-glb-reader EXPORT micula-targets ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})
install(FILES "${deps}/cgltf.h" "${deps}/mikktspace.h"
        DESTINATION "${CMAKE_INSTALL_DATADIR}/micula/licenses/glb")
install(FILES ../../include/micula/glb.h DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}/micula")
