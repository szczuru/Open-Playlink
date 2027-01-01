// What a platform backend has to provide besides ICanvas, IUdp and IFiles.
#pragma once
#include "../core/ui.hpp"

namespace kip {

// Asset roots used by byo-apk
constexpr const char* kSwitchRoot = "sdmc:/switch/" KIP_DATA "/";
constexpr const char* kVitaRoot = "ux0:data/" KIP_DATA "/";
constexpr const char* kVitaPackageRoot = "app0:" KIP_DATA "/";      // assets inside the VPK, as the web page packs them
constexpr const char* kN3dsRoot = "sdmc:/3ds/" KIP_DATA "/";

} // namespace kip
