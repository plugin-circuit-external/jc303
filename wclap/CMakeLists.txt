# JC303 as a WCLAP, see circuit-forge/cmake/circuit-forge.cmake for the two configurations.
cmake_minimum_required(VERSION 3.25)
project(jc303-wclap VERSION 0.14.1 LANGUAGES C CXX ASM)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CIRCUIT_FORGE "${CMAKE_CURRENT_LIST_DIR}/../../circuit-forge" CACHE PATH "circuit-forge checkout")

set(CIRCUIT_FORGE_JUCE_DEFINITIONS
    JucePlugin_Name="JC303" JucePlugin_Desc="JC303" JucePlugin_Manufacturer="midilab"
    JucePlugin_VersionString="${PROJECT_VERSION}" JucePlugin_IsSynth=1 JucePlugin_WantsMidiInput=1
    JucePlugin_ProducesMidiOutput=1 JucePlugin_IsMidiEffect=0 JucePlugin_EditorRequiresKeyboardFocus=1)
include("${CIRCUIT_FORGE}/cmake/circuit-forge-juce.cmake")

set(ROOT "${CMAKE_CURRENT_LIST_DIR}/..")
set(SRC "${ROOT}/src")
set(BYOD "${SRC}/dsp/guitarml-byod")
set(MODULES_DIR "${ROOT}/modules")
set(CHOWDSP "${MODULES_DIR}/chowdsp_utils/modules")
set(BUNDLE "${CMAKE_BINARY_DIR}/jc303.wclap")

# The original's list of files
file(READ "${SRC}/CMakeLists.txt" list)
string(REGEX MATCHALL "dsp/[A-Za-z0-9_/]*\\.cpp" SOURCES "${list}")
list(TRANSFORM SOURCES PREPEND "${SRC}/")
list(APPEND SOURCES "${SRC}/JC303.cpp" "${SRC}/Presets.cpp")

# As in the original the factory presets are files, which the editor's half writes into the preset folder
file(GLOB PRESETS CONFIGURE_DEPENDS "${SRC}/presets/factory/*.json")
circuit_forge_binary_data(PRESET_DATA FactoryPresetData ${PRESETS})

if(CIRCUIT_FORGE_VARIANT STREQUAL "editor")
    set(GUI "${SRC}/gui/midilabv2")
    file(READ "${GUI}/CMakeLists.txt" list)
    string(REGEX MATCHALL "\n    resources/[A-Za-z0-9_-]*\\.(png|ttf)" RESOURCES "${list}")
    list(TRANSFORM RESOURCES REPLACE "\n    " "${GUI}/")
    circuit_forge_binary_data(BINARY_DATA BinaryData ${RESOURCES})
    circuit_forge_binary_data(WEB_FONTS WebFonts "${CIRCUIT_FORGE}/.toolchains/fonts/DejaVuSans.ttf")
    add_executable(plugin_editor editor.cpp ${SOURCES} "${GUI}/Gui.cpp" ${BINARY_DATA} ${PRESET_DATA} ${WEB_FONTS})
    set(TARGET plugin_editor)
    target_compile_definitions(plugin_editor PRIVATE JC303_PAGE=1 GUI_THEME_HEADER="gui/midilabv2/Gui.h")
    circuit_forge_editor(plugin_editor BUNDLE "${BUNDLE}" PAGE "${CMAKE_CURRENT_LIST_DIR}/index.html")
else()
    # The amplifier models. xsimd 9 has no WebAssembly, but SSE. Emscripten has these intrinsics on WebAssembly's 128 bit, as plain
    # headers that wasi-sdk's clang takes as well. SSE4.1 is what the original is built for on Intel Macs.
    set(SSE "${CIRCUIT_FORGE_ROOT}/.toolchains/emsdk-7.0.0/upstream/emscripten/system/include/compat")
    foreach(header xmmintrin emmintrin pmmintrin tmmintrin smmintrin)
        file(CONFIGURE OUTPUT "${CMAKE_BINARY_DIR}/sse/${header}.h" CONTENT "#include \"${SSE}/${header}.h\"\n")
    endforeach()
    file(CONFIGURE OUTPUT "${CMAKE_BINARY_DIR}/sse/mmintrin.h" CONTENT "#include \"${SSE}/xmmintrin.h\"\n") # MMX: Eigen asks for it, uses SSE
    set(SIMD RTNEURAL_USE_XSIMD=1 RTNEURAL_DEFAULT_ALIGNMENT=16 __SSE__=1 __SSE2__=1 __SSE3__=1 __SSSE3__=1 __SSE4_1__=1)
    set(SIMD_INCLUDES "${CMAKE_BINARY_DIR}/sse" "${MODULES_DIR}/RTNeural" "${MODULES_DIR}/RTNeural/modules/xsimd/include"
        "${MODULES_DIR}/math_approx/include")

    set(CHOWDSP_MODULES common/chowdsp_core common/chowdsp_data_structures common/chowdsp_json common/chowdsp_listeners common/chowdsp_reflection
        dsp/chowdsp_buffers dsp/chowdsp_dsp_data_structures dsp/chowdsp_dsp_utils dsp/chowdsp_filters dsp/chowdsp_math dsp/chowdsp_simd
        plugin/chowdsp_parameters plugin/chowdsp_plugin_base)
    foreach(module IN LISTS CHOWDSP_MODULES)
        cmake_path(GET module FILENAME name)
        if(EXISTS "${CHOWDSP}/${module}/${name}.cpp")
            list(APPEND CHOWDSP_SOURCES "${CHOWDSP}/${module}/${name}.cpp")
        endif()
        list(APPEND AVAILABLE JUCE_MODULE_AVAILABLE_${name}=1)
    endforeach()

    file(READ "${BYOD}/CMakeLists.txt" list)
    string(REGEX MATCHALL "models/JC303/[A-Za-z0-9_]*\\.json" MODELS "${list}")
    list(TRANSFORM MODELS PREPEND "${BYOD}/")
    circuit_forge_binary_data(MODEL_DATA BinaryDataGuitarMLModels ${MODELS})

    # As in the original a library of its own: the neural networks with xsimd
    add_library(jc303_networks OBJECT "${BYOD}/processors/drive/neural_utils/RNNAccelerated.cpp")
    target_include_directories(jc303_networks PRIVATE ${SIMD_INCLUDES})
    target_compile_definitions(jc303_networks PRIVATE ${SIMD} RTNEURAL_NAMESPACE=RTNeural_sse_arm NDEBUG=1)
    target_compile_options(jc303_networks PRIVATE ${CIRCUIT_FORGE_COMPILE_OPTIONS} -w)

    add_executable(plugin_module module.cpp setjmp.c ${SOURCES} ${PRESET_DATA} ${MODEL_DATA} ${CHOWDSP_SOURCES}
        "${BYOD}/processors/BaseProcessor.cpp" "${BYOD}/processors/drive/GuitarMLAmp.cpp"
        "${CIRCUIT_FORGE}/modules/wclap_juce/plugin.cpp")
    set(TARGET plugin_module)
    set_source_files_properties(setjmp.c PROPERTIES COMPILE_OPTIONS "-fno-builtin")
    set_source_files_properties("${CIRCUIT_FORGE}/modules/wclap_juce/plugin.cpp" PROPERTIES COMPILE_DEFINITIONS createPluginFilter=createGuardedPlugin)
    target_compile_definitions(plugin_module PRIVATE JC303_HEADLESS=1 ${SIMD} ${AVAILABLE})
    target_include_directories(plugin_module PRIVATE ${SIMD_INCLUDES} "${CHOWDSP}/common" "${CHOWDSP}/dsp" "${CHOWDSP}/plugin" "${MODULES_DIR}/ea_variant")
    target_link_libraries(plugin_module PRIVATE jc303_networks)
    circuit_forge_module(plugin_module BUNDLE "${BUNDLE}")
    add_custom_command(TARGET plugin_module POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy "${ROOT}/LICENSE" "${BUNDLE}/LICENSE" VERBATIM)
endif()

target_include_directories(${TARGET} BEFORE PRIVATE "${CMAKE_CURRENT_LIST_DIR}/shim" "${CMAKE_CURRENT_LIST_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/generated"
    "${SRC}" "${MODULES_DIR}/math_approx/include")
target_compile_options(${TARGET} PRIVATE -w)
target_link_libraries(${TARGET} PRIVATE circuit_forge_juce)
