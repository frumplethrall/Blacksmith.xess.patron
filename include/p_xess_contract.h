/*
 * Blacksmith/patrons/patron_xess/include/p_xess_contract.h
 * Sealed Pure-C23 API for Optional Patron Plugin "xess.v1" (Intel XeSS 1 & XeSS 2).
 *
 * Clean-room pure-C23 ABI matching MIT Intel XeSS SDK (xess.h / xess_vk.h / xess_fg.h)
 * semantics, backed by forge_polish + forge_frame (Anvil -> Core Lane 5 MetalFX & M5 Frame Interpolation).
 *
 * ZERO Metal, MetalFX, ObjC, AppKit, Vulkan, Core HAL, or Win32 headers.
 * ZERO static inline functions. ZERO mutable globals (Rule 6).
 * Exports strictly ONE Patron contract getter: p_xess_get_contract_v1().
 */
#ifndef P_XESS_CONTRACT_H
#define P_XESS_CONTRACT_H

#include "bs_abi_patron_services.h"
#include "bs_forge_services_contract.h"

#ifdef __cplusplus
extern "C" {
#endif

const bs_forge_services_contract_v1_t *p_xess_get_contract_v1(void);

#ifdef __cplusplus
}
#endif

#endif /* P_XESS_CONTRACT_H */
