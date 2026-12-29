// What a platform backend has to provide besides ICanvas, IUdp and IFiles.
#pragma once
#include "../core/ui.hpp"

namespace kip {

// Asset roots used by byo-apk/kip_assets.py
constexpr const char* kSwitchRoot = "sdmc:/switch/kip/";
constexpr const char* kVitaRoot = "ux0:data/kip/";
constexpr const char* kVitaPackageRoot = "app0:kip/";      // assets inside the VPK, as the web page packs them

} // namespace kip
