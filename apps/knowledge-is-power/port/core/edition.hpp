// The two games that share this port. KIP_DECADES selects the sequel, "Knowledge is Power: Decades".
#pragma once

namespace kip {

#ifdef KIP_DECADES
constexpr bool kDecades = true;
constexpr const char* kProgram = "decades";                     // of the folder with the assets
constexpr const char* kGameName = "Knowledge is Power: Decades";
constexpr const char* kInterfaceVersion = "KIP2_2018-06-08-1531";
#define KIP_DATA "decades"
#else
constexpr bool kDecades = false;
constexpr const char* kProgram = "kip";
constexpr const char* kGameName = "Knowledge is Power";
constexpr const char* kInterfaceVersion = "KIP_2016-11-14-1222";
#define KIP_DATA "kip"
#endif

} // namespace kip
