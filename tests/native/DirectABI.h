#pragma once
#include "../../host/EngineABI.h"
// Single version source: the current transport contract, never a literal ABI number.
namespace zpNative {
inline bool compatible(const ZPApi* a) noexcept {
 return a&&a->version==zpVersion&&a->size==sizeof(ZPApi)&&a->stateBytes>0&&a->stateBytes<=zpStateCapacity
    &&a->alignment>0&&zpAlignment%a->alignment==0&&a->name&&a->prepare&&a->process&&a->response;
}
}
