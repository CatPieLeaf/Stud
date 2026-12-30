# OpenFG's frame generation layer (MIT, github.com/sky-is-green/openfg), unmodified and built from
# its newest, installed beside Rosemary and loaded into Roblox only. Its tools aren't built.
include(FetchContent)
FetchContent_Declare(
    openfg
    GIT_REPOSITORY https://github.com/sky-is-green/openfg.git
    GIT_TAG        main
    GIT_SHALLOW    ON
    # No CMakeLists.txt there: it is added below, without its install rules.
    SOURCE_SUBDIR  docs
)
FetchContent_MakeAvailable(openfg)
add_subdirectory("${openfg_SOURCE_DIR}" "${openfg_BINARY_DIR}" EXCLUDE_FROM_ALL)
add_custom_target(stud-openfg ALL DEPENDS openfg-layer)

set(layer "${CMAKE_CURRENT_BINARY_DIR}/layer")
set_target_properties(openfg-layer PROPERTIES LIBRARY_OUTPUT_DIRECTORY "${layer}")
configure_file(layer.json "${layer}/layer.json" COPYONLY)
configure_file(conf.toml "${layer}/conf.toml" COPYONLY)

install(FILES "$<TARGET_FILE:openfg-layer>" layer.json conf.toml DESTINATION "${STUD_LIBEXEC_DIR}/openfg")
install(FILES "${openfg_SOURCE_DIR}/LICENSE"
        DESTINATION "${CMAKE_INSTALL_DATADIR}/licenses/stud/openfg" RENAME LICENSE-OpenFG.txt)
install(FILES "${openfg_SOURCE_DIR}/src/openfg/shaders/ffx/LICENSE.txt"
        DESTINATION "${CMAKE_INSTALL_DATADIR}/licenses/stud/openfg" RENAME LICENSE-FidelityFX.txt)
