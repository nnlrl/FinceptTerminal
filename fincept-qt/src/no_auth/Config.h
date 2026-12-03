#pragma once

namespace fincept::no_auth {

#if defined(FINCEPT_NO_AUTH)
inline constexpr bool kNoAuth = FINCEPT_NO_AUTH != 0;
#else
inline constexpr bool kNoAuth = false;
#endif

} // namespace fincept::no_auth
