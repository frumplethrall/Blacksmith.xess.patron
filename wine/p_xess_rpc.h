/*
 * xess.patron/wine/p_xess_rpc.h
 * Pure-C23 fixed-width Guest RPC wire contract for "guest.rpc.xess".
 * Shared strictly between xess.patron (macOS arm64) and its bundled Windows PE DLLs
 * (libxess.dll, libxess_fg.dll). ZERO static inline, ZERO Blacksmith repo internals.
 */
#ifndef P_XESS_RPC_H
#define P_XESS_RPC_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define P_XESS_RPC_CAP_NAME "guest.rpc.xess"

enum p_xess_rpc_op {
    P_XESS_RPC_OP_GET_CAPS     = 1u,
    P_XESS_RPC_OP_OPTIMAL_RES  = 2u,
    P_XESS_RPC_OP_CREATE_CTX   = 3u,
    P_XESS_RPC_OP_DESTROY_CTX  = 4u,
    P_XESS_RPC_OP_SET_SCALES   = 5u,
    P_XESS_RPC_OP_INIT_SR      = 6u,
    P_XESS_RPC_OP_INIT_FG      = 7u,
    P_XESS_RPC_OP_PREPARE_EXEC = 8u,
    P_XESS_RPC_OP_COUNT        = 9u,
};

typedef struct p_xess_rpc_caps {
    uint32_t sr_supported;
    uint32_t fg_supported;
} p_xess_rpc_caps_t;
_Static_assert(sizeof(p_xess_rpc_caps_t) == 8u, "p_xess_rpc_caps_t ABI size");

typedef struct p_xess_rpc_opt_res_in {
    uint32_t out_w;
    uint32_t out_h;
    uint32_t quality;
    uint32_t reserved;
} p_xess_rpc_opt_res_in_t;
_Static_assert(sizeof(p_xess_rpc_opt_res_in_t) == 16u, "p_xess_rpc_opt_res_in_t ABI size");

typedef struct p_xess_rpc_opt_res_out {
    uint32_t in_w;
    uint32_t in_h;
} p_xess_rpc_opt_res_out_t;
_Static_assert(sizeof(p_xess_rpc_opt_res_out_t) == 8u, "p_xess_rpc_opt_res_out_t ABI size");

typedef struct p_xess_rpc_handle {
    uint32_t handle;
} p_xess_rpc_handle_t;
_Static_assert(sizeof(p_xess_rpc_handle_t) == 4u, "p_xess_rpc_handle_t ABI size");

typedef struct p_xess_rpc_scales {
    uint32_t ctx_handle;
    uint32_t is_velocity; /* 0 = jitter scale, 1 = velocity scale */
    float    x;
    float    y;
} p_xess_rpc_scales_t;
_Static_assert(sizeof(p_xess_rpc_scales_t) == 16u, "p_xess_rpc_scales_t ABI size");

typedef struct p_xess_rpc_init_sr {
    uint32_t ctx_handle;
    uint32_t input_w;
    uint32_t input_h;
    uint32_t output_w;
    uint32_t output_h;
    uint32_t quality_setting;
    uint32_t init_flags;
    uint32_t color_mtl_fmt;
    uint32_t output_mtl_fmt;
    uint32_t depth_mtl_fmt;
    uint32_t motion_mtl_fmt;
} p_xess_rpc_init_sr_t;
_Static_assert(sizeof(p_xess_rpc_init_sr_t) == 44u, "p_xess_rpc_init_sr_t ABI size");

typedef struct p_xess_rpc_init_fg {
    uint32_t ctx_handle;
    uint32_t width;
    uint32_t height;
    uint32_t init_flags;
    uint32_t color_mtl_fmt;
    uint32_t output_mtl_fmt;
    uint32_t depth_mtl_fmt;
    uint32_t motion_mtl_fmt;
} p_xess_rpc_init_fg_t;
_Static_assert(sizeof(p_xess_rpc_init_fg_t) == 32u, "p_xess_rpc_init_fg_t ABI size");

typedef struct p_xess_rpc_exec {
    uint32_t ctx_handle;
    uint32_t is_fg;
    uint32_t color_slot;
    uint32_t color_gen;
    uint32_t prev_color_slot;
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
} p_xess_rpc_exec_t;
_Static_assert(sizeof(p_xess_rpc_exec_t) == 80u, "p_xess_rpc_exec_t ABI size");

#ifdef __cplusplus
}
#endif

#endif /* P_XESS_RPC_H */
