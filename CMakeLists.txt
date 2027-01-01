# CMake build, used by the automatic build on GitHub (.github/workflows/build.yml).
# The Visual Studio solution (Thunderhead.slnx) stays the main build. Nothing here needs editing
# when the code changes:
#   - source files are found by folder (Source/, Tests/);
#   - plugin name, codes, version and JUCE settings are read from Thunderhead.props.
#
#   cmake -B build -DCMAKE_BUILD_TYPE=Release
#   cmake --build build --config Release
#
# Output: build/Thunderhead_artefacts/<Config>/ (VST3/, Standalone/)
#         build/Thunderhead_Tests_artefacts/<Config>/Thunderhead_Tests

cmake_minimum_required (VERSION 3.22)


# Release runtime linked in on Windows, as in Thunderhead.props
set (CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:DebugDLL>")

# ---- Settings from Thunderhead.props ------------------------------------------------------------
file (READ "${CMAKE_CURRENT_SOURCE_DIR}/Thunderhead.props" props)

# Value of a "Name=value;" line in the props file, without quotes
function (thunderhead_prop name outVar)
    if (NOT props MATCHES "[\r\n]${name}=\"?([^\";\r\n]*)\"?;")
        message (FATAL_ERROR "${name} not found in Thunderhead.props")
    endif()
    set (${outVar} "${CMAKE_MATCH_1}" PARENT_SCOPE)
endfunction()

# A code written as hex (0x4d73766e) back to the four characters JUCE's CMake expects ("Msvn")
function (thunderhead_code_prop name outVar)
    thunderhead_prop (${name} hex)
    set (chars "")
    foreach (shift 24 16 8 0)
        math (EXPR byte "(${hex} >> ${shift}) & 0xff")
        string (ASCII ${byte} char)
        string (APPEND chars "${char}")
    endforeach()
    set (${outVar} "${chars}" PARENT_SCOPE)
endfunction()

thunderhead_prop (JucePlugin_Name             pluginName)
thunderhead_prop (JucePlugin_Desc             pluginDesc)
thunderhead_prop (JucePlugin_Manufacturer     manufacturer)
thunderhead_prop (JucePlugin_VersionString    version)
thunderhead_prop (JucePlugin_CFBundleIdentifier bundleId)
thunderhead_code_prop (JucePlugin_ManufacturerCode manufacturerCode)
thunderhead_code_prop (JucePlugin_PluginCode       pluginCode)

# JUCE modules: every "JUCE_MODULE_AVAILABLE_<module>=1"
string (REGEX MATCHALL "JUCE_MODULE_AVAILABLE_juce_[a-z_]+=1" moduleLines "${props}")
set (juceModules "")
foreach (line IN LISTS moduleLines)
    string (REGEX REPLACE "JUCE_MODULE_AVAILABLE_(juce_[a-z_]+)=1" "juce::\\1" module "${line}")
    if (NOT module STREQUAL "juce::juce_audio_plugin_client")   # added by juce_add_plugin itself
        list (APPEND juceModules ${module})
    endif()
endforeach()

# JUCE options: every other "JUCE_<OPTION>=value" (JUCE_ASIO, JUCE_VST3_CAN_REPLACE_VST2, ...)
string (REGEX MATCHALL "[\r\n]JUCE_[A-Z0-9_]+=[^;\r\n]*" optionLines "${props}")
set (juceOptions "")
foreach (line IN LISTS optionLines)
    string (STRIP "${line}" line)
    if (NOT line MATCHES "^JUCE_(MODULE_AVAILABLE_|GLOBAL_MODULE_SETTINGS_INCLUDED)")
        list (APPEND juceOptions "${line}")
    endif()
endforeach()

message (STATUS "Thunderhead ${version}: codes ${manufacturerCode}/${pluginCode}, options: ${juceOptions}")

# ---- Project -----------------------------------------------------------------------------------
project (Thunderhead VERSION ${version} LANGUAGES C CXX)

set (CMAKE_CXX_STANDARD 17)
set (CMAKE_CXX_STANDARD_REQUIRED ON)

add_subdirectory (JUCE)

set (formats VST3 Standalone)

juce_add_plugin (Thunderhead
    PRODUCT_NAME "${pluginName}"
    DESCRIPTION "${pluginDesc}"
    COMPANY_NAME "${manufacturer}"
    BUNDLE_ID "${bundleId}"
    PLUGIN_MANUFACTURER_CODE "${manufacturerCode}"
    PLUGIN_CODE "${pluginCode}"
    VERSION "${version}"
    FORMATS ${formats}
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES Instrument Drum
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/docs/icon.png")

# The app's own icon file, which has more sizes than the one JUCE makes from icon.png
if (WIN32)
    get_target_property (iconFile Thunderhead_Standalone JUCE_ICON_FILE)
    configure_file ("${CMAKE_CURRENT_SOURCE_DIR}/Resources/Thunderhead.ico" "${iconFile}" COPYONLY)
endif()

file (GLOB_RECURSE sources CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/Source/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Source/*.h")
target_sources (Thunderhead PRIVATE ${sources})
target_include_directories (Thunderhead PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/Source")
target_compile_definitions (Thunderhead PUBLIC ${juceOptions})

target_link_libraries (Thunderhead
    PRIVATE
        ${juceModules}
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

if (MSVC)
    target_compile_options (Thunderhead PUBLIC /utf-8)
endif()

# ---- Unit tests --------------------------------------------------------------------------------
# Links the same code as the plugin (like Thunderhead_Tests.vcxproj): same headers and settings.
# A plain executable, not juce_add_console_app: that sets JUCE_STANDALONE_APPLICATION=1, which clashes with
# the plugin code's JUCE_STANDALONE_APPLICATION=JucePlugin_Build_Standalone.
add_executable (Thunderhead_Tests)
set_target_properties (Thunderhead_Tests PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/Thunderhead_Tests_artefacts/$<CONFIG>")

file (GLOB testSources CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/Tests/*.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/Tests/*.h")
target_sources (Thunderhead_Tests PRIVATE ${testSources})
target_include_directories (Thunderhead_Tests PRIVATE $<TARGET_PROPERTY:Thunderhead,INCLUDE_DIRECTORIES>)
target_compile_definitions (Thunderhead_Tests PRIVATE $<TARGET_PROPERTY:Thunderhead,COMPILE_DEFINITIONS>)
target_link_libraries (Thunderhead_Tests PRIVATE Thunderhead)

enable_testing()
add_test (NAME Thunderhead_Tests COMMAND Thunderhead_Tests)
