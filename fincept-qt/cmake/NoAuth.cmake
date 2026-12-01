# Config.h is available in both builds. Other sources and resources here are
# compiled only with FINCEPT_NO_AUTH; upstream call sites use if constexpr and
# any headers they include must remain usable with the option off.
target_compile_definitions(FinceptTerminal PRIVATE FINCEPT_NO_AUTH=1)

file(GLOB_RECURSE _no_auth_sources CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/src/no_auth/*.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/no_auth/*.cpp"
)
target_sources(FinceptTerminal PRIVATE ${_no_auth_sources})

file(GLOB_RECURSE _no_auth_resources RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}" CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/resources/no_auth/*.qrc"
)
if(NOT QT_FEATURE_zstd)
    set(_no_auth_rcc_options --no-zstd)
endif()
foreach(_qrc IN LISTS _no_auth_resources)
    # Include the relative path in the name so nested QRCs can share a basename.
    get_filename_component(_name "${_qrc}" NAME_WE)
    string(SHA1 _path_hash "${_qrc}")
    set(_name "${_name}_${_path_hash}")
    set(_input "${CMAKE_CURRENT_SOURCE_DIR}/${_qrc}")
    set(_output "${CMAKE_CURRENT_BINARY_DIR}/qrc_${_name}.cpp")
    add_custom_command(OUTPUT "${_output}"
        COMMAND Qt6::rcc ${_no_auth_rcc_options} --name "${_name}" --output "${_output}"
            --depfile "${_output}.d" "${_input}"
        DEPFILE "${_output}.d"
        MAIN_DEPENDENCY "${_input}"
        DEPENDS Qt6::rcc
        VERBATIM
    )
    set_source_files_properties("${_output}"
        PROPERTIES SKIP_UNITY_BUILD_INCLUSION ON SKIP_AUTOGEN ON SKIP_PRECOMPILE_HEADERS ON
    )
    target_sources(FinceptTerminal PRIVATE "${_output}")
endforeach()
