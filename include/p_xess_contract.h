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

#include "bs_abi_gpu_wire.h"
#include "bs_forge_services_contract.h"

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

struct bs_core_cmd_enc;
struct bs_anvil_polish_fx_ids;

#define P_XESS_PATRON_ID    50u
#define P_XESS_SERVICE_NAME "xess.v1"

#define P_XESS_QUALITY_ULTRA_PERFORMANCE  100u
#define P_XESS_QUALITY_PERFORMANCE        101u
#define P_XESS_QUALITY_BALANCED           102u
#define P_XESS_QUALITY_QUALITY            103u
#define P_XESS_QUALITY_ULTRA_QUALITY      104u
#define P_XESS_QUALITY_ULTRA_QUALITY_PLUS 105u
#define P_XESS_QUALITY_AA                 106u

#define P_XESS_INIT_FLAG_NONE                  0u
#define P_XESS_INIT_FLAG_INVERTED_DEPTH        (1u << 0)
#define P_XESS_INIT_FLAG_ENABLE_AUTOEXPOSURE   (1u << 1)
#define P_XESS_INIT_FLAG_HIGH_RES_MV           (1u << 2)
#define P_XESS_INIT_FLAG_JITTERED_MV           (1u << 3)
#define P_XESS_INIT_FLAG_USE_NDC_VELOCITY      (1u << 4)
#define P_XESS_INIT_FLAG_LDR_INPUT_COLOR       (1u << 5)

typedef struct p_xess_init_sr_desc {
    uint32_t ctx_handle;      /* From create_ctx() */
    uint32_t input_w;         /* If 0, derived from output + quality_setting */
    uint32_t input_h;
    uint32_t output_w;
    uint32_t output_h;
    uint32_t quality_setting; /* P_XESS_QUALITY_* */
    uint32_t init_flags;      /* P_XESS_INIT_FLAG_* */
    uint32_t color_mtl_fmt;   /* 0 -> RGBA8_UNORM */
    uint32_t output_mtl_fmt;  /* 0 -> color_mtl_fmt */
    uint32_t depth_mtl_fmt;   /* 0 -> R32Float (55) */
    uint32_t motion_mtl_fmt;  /* 0 -> RG16Float (65) */
} p_xess_init_sr_desc_t;

typedef struct p_xess_init_fg_desc {
    uint32_t ctx_handle;
    uint32_t width;
    uint32_t height;
    uint32_t init_flags;      /* P_XESS_INIT_FLAG_* */
    uint32_t color_mtl_fmt;
    uint32_t output_mtl_fmt;
    uint32_t depth_mtl_fmt;
    uint32_t motion_mtl_fmt;
} p_xess_init_fg_desc_t;

typedef struct p_xess_exec_desc {
    uint32_t ctx_handle;
    uint32_t is_fg;           /* 0 = XeSS-SR, 1 = XeSS-FG */
    uint32_t color_slot;
    uint32_t color_gen;
    uint32_t prev_color_slot; /* For XeSS-FG */
    uint32_t prev_color_gen;
    uint32_t output_slot;
    uint32_t output_gen;
    uint32_t depth_slot;
    uint32_t depth_gen;
    uint32_t motion_slot;
    uint32_t motion_gen;
    float    jitter_x;
    float    jitter_y;
    float    exposure_scale;
    float    delta_time;
    float    near_plane;
    float    far_plane;
    float    fov_rad;
    uint32_t reset_history;
} p_xess_exec_desc_t;

typedef struct p_xess_service_v1 {
    uint32_t size;
    uint32_t abi_version;
    void    *ctx;

    int  (*get_caps)(void *ctx, uint32_t *out_sr_supported, uint32_t *out_fg_supported);
    int  (*get_optimal_input_res)(void *ctx, uint32_t out_w, uint32_t out_h, uint32_t quality,
                                  uint32_t *out_in_w, uint32_t *out_in_h);
    int  (*create_ctx)(void *ctx, uint32_t *out_ctx_handle);
    void (*destroy_ctx)(void *ctx, uint32_t ctx_handle);
    int  (*set_jitter_scale)(void *ctx, uint32_t ctx_handle, float x, float y);
    int  (*set_velocity_scale)(void *ctx, uint32_t ctx_handle, float x, float y);
    int  (*init_sr)(void *ctx, const p_xess_init_sr_desc_t *desc);
    int  (*init_fg)(void *ctx, const p_xess_init_fg_desc_t *desc);
    int  (*prepare_exec)(void *ctx, const p_xess_exec_desc_t *exec,
                         bs_core_fx_encode_t *out_fx_params);
    int  (*execute_direct)(void *ctx, struct bs_core_cmd_enc *enc_or_null,
                           const struct bs_anvil_polish_fx_ids *tex_ids,
                           const p_xess_exec_desc_t *exec);
} p_xess_service_v1_t;

const bs_forge_services_contract_v1_t *p_xess_get_contract_v1(void);

#ifdef __cplusplus
}
#endif

#endif /* P_XESS_CONTRACT_H */
