# OpenFG's frame generation layer (MIT, see README.md), installed beside Rosemary and
# loaded into Roblox only.
find_program(STUD_GLSLC glslc REQUIRED)
find_path(STUD_VULKAN_HPP vulkan/vulkan.hpp REQUIRED DOC "Where the Vulkan headers are")

set(shaders "${CMAKE_CURRENT_SOURCE_DIR}/src/openfg/shaders")
set(compiled "${CMAKE_CURRENT_BINARY_DIR}/shaders")
file(MAKE_DIRECTORY "${compiled}")
file(GLOB_RECURSE includes CONFIGURE_DEPENDS "${shaders}/*.glsl" "${shaders}/*.h")
set(outputs)
set(arrays)
set(entries)
function(stud_openfg_shader name source)
    add_custom_command(OUTPUT "${compiled}/${name}.inc"
        COMMAND "${STUD_GLSLC}" ${ARGN} -mfmt=c -o "${compiled}/${name}.inc" "${source}"
        DEPENDS "${source}" ${includes}
        VERBATIM)
    set(outputs ${outputs} "${compiled}/${name}.inc" PARENT_SCOPE)
    set(arrays "${arrays}constexpr uint32_t ${name}[] =\n#include \"${name}.inc\"\n;\n" PARENT_SCOPE)
    set(entries "${entries}    {\"${name}\", ${name}},\n" PARENT_SCOPE)
endfunction()

file(GLOB sources CONFIGURE_DEPENDS "${shaders}/*.comp")
foreach(source ${sources})
    get_filename_component(name "${source}" NAME_WE)
    stud_openfg_shader(${name} "${source}" -O "-I${shaders}")
endforeach()
foreach(pass
        prepare_luma:prepare_luma_pass
        luminance_pyramid:compute_luminance_pyramid_pass
        search:compute_optical_flow_advanced_pass_v5
        filter:filter_optical_flow_pass_v5
        scale:scale_optical_flow_advanced_pass_v5
        scd_histogram:generate_scd_histogram_pass
        scd_divergence:compute_scd_divergence_pass)
    string(REPLACE ":" ";" pass "${pass}")
    list(GET pass 0 name)
    list(GET pass 1 file)
    stud_openfg_shader(ffx_${name} "${shaders}/ffx/passes/ffx_opticalflow_${file}.glsl"
        --target-env=vulkan1.1 -fshader-stage=compute
        -DFFX_GPU=1 -DFFX_GLSL=1 -DFFX_OPTICALFLOW_OPTION_HDR_COLOR_INPUT=0 "-I${shaders}/ffx")
endforeach()
file(CONFIGURE OUTPUT "${compiled}/shaders.cpp" @ONLY CONTENT [[
#include "openfg_shaders.hpp"

namespace {
@arrays@
struct Shader {
    std::string_view name;
    std::span<const uint32_t> code;
};
constexpr Shader kShaders[] = {
@entries@};
}

std::span<const uint32_t> openfg::embeddedShader(std::string_view name) {
    for (const Shader& shader : kShaders) {
        if (shader.name == name) return shader.code;
    }
    return {};
}
]])
set_source_files_properties("${compiled}/shaders.cpp" PROPERTIES OBJECT_DEPENDS "${outputs}")

add_library(stud-openfg MODULE
    src/layer/layer.cpp src/layer/fg.cpp src/layer/display.cpp src/layer/overlay.cpp
    src/layer/status.cpp
    src/openfg/openfg.cpp src/openfg/openfg_backend.cpp src/vkutil/vkutil.cpp src/config/config.cpp
    "${compiled}/shaders.cpp" ${outputs})
set_source_files_properties(${outputs} PROPERTIES HEADER_FILE_ONLY ON)
target_include_directories(stud-openfg PRIVATE src src/openfg "${compiled}")
target_include_directories(stud-openfg SYSTEM PRIVATE "${STUD_VULKAN_HPP}")
set_target_properties(stud-openfg PROPERTIES
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN ON
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/layer")
configure_file(layer.json "${CMAKE_CURRENT_BINARY_DIR}/layer/layer.json" COPYONLY)
configure_file(conf.toml "${CMAKE_CURRENT_BINARY_DIR}/layer/conf.toml" COPYONLY)

install(TARGETS stud-openfg LIBRARY DESTINATION "${STUD_LIBEXEC_DIR}/openfg")
install(FILES layer.json conf.toml DESTINATION "${STUD_LIBEXEC_DIR}/openfg")
install(FILES LICENSE DESTINATION "${CMAKE_INSTALL_DATADIR}/licenses/stud/openfg" RENAME LICENSE-OpenFG.txt)
install(FILES src/openfg/shaders/ffx/LICENSE.txt
        DESTINATION "${CMAKE_INSTALL_DATADIR}/licenses/stud/openfg" RENAME LICENSE-FidelityFX.txt)
