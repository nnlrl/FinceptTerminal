# Config.h is available in both builds. Other sources here are
# compiled only with FINCEPT_NO_AUTH; upstream call sites use if constexpr and
# any headers they include must remain usable with the option off.
target_compile_definitions(FinceptTerminal PRIVATE FINCEPT_NO_AUTH=1)

file(GLOB_RECURSE _no_auth_sources CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/src/no_auth/*.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/no_auth/*.cpp"
)
target_sources(FinceptTerminal PRIVATE
    ${_no_auth_sources}
    src/services/economics/PublicMacro.cpp
    src/services/rates/PublicYieldCurves.cpp
)
