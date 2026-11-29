#pragma once
// NoAuth.h — fork-owned (not upstream). PROTOTYPE for NNL-125.
//
// FINCEPT_NO_AUTH is set by CMake `option(FINCEPT_NO_AUTH ...)` (NNL-120). Seams
// test kNoAuth with `if constexpr` so both branches keep compiling upstream-style.

namespace fincept::config {

#ifdef FINCEPT_NO_AUTH
inline constexpr bool kNoAuth = true;
#else
inline constexpr bool kNoAuth = false;
#endif

} // namespace fincept::config
