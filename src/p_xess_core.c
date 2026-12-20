/*
 * Blacksmith/patrons/patron_xess/src/p_xess_core.c
 * Sealed Pure-C23 Tier-1 Forge Patron "xess.v1" (Intel XeSS 1 & XeSS 2).
 *
 * Encapsulation: ZERO Metal, MetalFX, ObjC, AppKit, Vulkan, or Win32 headers.
 * Calls Forge doorways ONLY: "forge.polish.v1" (lifecycle, caps, math, normalize)
 * and "forge.frame.v1" (Anvil emit_polish_fx for direct execution [A1]).
 * Rule 6: ZERO mutable globals.
 */
#include "p_xess_contract.h"
#include "bs_abi_guest_rpc.h"
#include "bs_forge_runtime_contract.h"
#include "bs_bellows_lock.h"
#include "bs_bellows_mem_ops.h"
#include "bs_forge_display_contract.h"
#include "bs_forge_frame_contract.h"
#include "bs_forge_polish_contract.h"
#include "bs_forge_resource_contract.h"
#include "bs_forge_sync_contract.h"
#include "bs_forge_temper_contract.h"
#include "bs_nibbler.h"
#include "p_xess_rpc.h"
#include "p_xess_selftest.h"

#include <string.h>

#define P_XESS_MAX_CTXS 16u

typedef struct xess_fx_handle {
    bs_fx_id              fx_id;
    bs_core_polish_norm_t norm;
} xess_fx_handle_t;

typedef struct xess_ctx_slot {
    uint8_t          in_use;
    xess_fx_handle_t sr;
    xess_fx_handle_t fg;
    float            jitter_scale_x;
    float            jitter_scale_y;
    float            vel_scale_x;
    float            vel_scale_y;
    uint32_t         init_flags;
    uint32_t         out_w;
    uint32_t         out_h;
} xess_ctx_slot_t;

typedef struct xess_patron_ctx {
    bs_forge_services_v1_t                svc;
    const bs_forge_polish_service_v1_t   *polish;
    const bs_forge_frame_service_v1_t    *frame;
    const bs_forge_resource_service_v1_t *res;
    const bs_forge_display_service_v1_t  *disp;
    const bs_forge_sync_service_v1_t     *sync;
    const bs_forge_temper_service_v1_t   *temper;
    bs_nibbler_t                         *nib;
    uint32_t                              live_scalers;
    bs_lock_t                             lock;
    xess_ctx_slot_t                       ctxs[P_XESS_MAX_CTXS];
    p_xess_service_v1_t                   service;
    bs_guest_rpc_service_v1_t             rpc_service;
    p_xess_selftest_t                     selftest;
} xess_patron_ctx_t;

static uint32_t xess_map_quality(uint32_t q) {
    switch (q) {
        case P_XESS_QUALITY_ULTRA_PERFORMANCE:  return BS_POLISH_QUAL_ULTRA_PERFORMANCE;
        case P_XESS_QUALITY_PERFORMANCE:        return BS_POLISH_QUAL_PERFORMANCE;
        case P_XESS_QUALITY_BALANCED:           return BS_POLISH_QUAL_BALANCED;
        case P_XESS_QUALITY_QUALITY:            return BS_POLISH_QUAL_QUALITY;
        case P_XESS_QUALITY_ULTRA_QUALITY:
        case P_XESS_QUALITY_ULTRA_QUALITY_PLUS: return BS_POLISH_QUAL_ULTRA_QUALITY;
        case P_XESS_QUALITY_AA:                 return BS_POLISH_QUAL_NATIVE_AA;
        default:                                 return BS_POLISH_QUAL_QUALITY;
    }
}

static uint32_t xess_map_flags(uint32_t xf) {
    uint32_t uf = 0u;
    if (xf & P_XESS_INIT_FLAG_INVERTED_DEPTH)      uf |= BS_POLISH_FLAG_DEPTH_REVERSED;
    if (xf & P_XESS_INIT_FLAG_USE_NDC_VELOCITY)    uf |= BS_POLISH_FLAG_MV_NDC;
    if (xf & P_XESS_INIT_FLAG_ENABLE_AUTOEXPOSURE) uf |= BS_POLISH_FLAG_AUTO_EXPOSURE;
    if (!(xf & P_XESS_INIT_FLAG_LDR_INPUT_COLOR))  uf |= BS_POLISH_FLAG_HDR;
    return uf;
}

static void xess_destroy_fx_locked(xess_patron_ctx_t *s, xess_fx_handle_t *h) {
    if (BS_FX_ID_IS_VALID(h->fx_id)) {
        s->polish->vt->fx_destroy(s->polish->polish, h->fx_id, 0ull);
        h->fx_id = (bs_fx_id){ 0ull };
        if (s->live_scalers > 0u) s->live_scalers--;
    }
}

static int xess_get_caps(void *ctx, uint32_t *out_sr, uint32_t *out_fg) {
    xess_patron_ctx_t *s = (xess_patron_ctx_t *)ctx;
    if (!s || !s->polish) return BS_FORGE_ERR_INVALID;
    uint32_t cf = s->polish->vt->fx_get_caps(s->polish->polish);
    if (out_sr) *out_sr = (cf & BS_CORE_CAP_METALFX_TEMPORAL) ? 1u : 0u;
    if (out_fg) *out_fg = (cf & BS_CORE_CAP_METALFX_FRAME_INTERP) ? 1u : 0u;
    return BS_FORGE_OK;
}

static int xess_get_optimal_input_res(void *ctx, uint32_t out_w, uint32_t out_h, uint32_t quality,
                                      uint32_t *out_in_w, uint32_t *out_in_h) {
    xess_patron_ctx_t *s = (xess_patron_ctx_t *)ctx;
    if (!s || !s->polish) return BS_FORGE_ERR_INVALID;
    return (s->polish->vt->calc_render_size(out_w, out_h, xess_map_quality(quality),
                                            out_in_w, out_in_h) == BS_CORE_OK)
               ? BS_FORGE_OK : BS_FORGE_ERR_INVALID;
}

static int xess_create_ctx(void *ctx, uint32_t *out_handle) {
    xess_patron_ctx_t *s = (xess_patron_ctx_t *)ctx;
    if (!s || !out_handle) return BS_FORGE_ERR_INVALID;
    *out_handle = 0u;
    bs_lock_lock(&s->lock);
    for (uint32_t i = 0u; i < P_XESS_MAX_CTXS; i++) {
        if (!s->ctxs[i].in_use) {
            (void)bs_mem_zero(NULL, &s->ctxs[i], sizeof(s->ctxs[i]));
            s->ctxs[i].in_use         = 1u;
            s->ctxs[i].jitter_scale_x = 1.0f;
            s->ctxs[i].jitter_scale_y = 1.0f;
            s->ctxs[i].vel_scale_x    = 1.0f;
            s->ctxs[i].vel_scale_y    = 1.0f;
            *out_handle               = i + 1u;
            bs_lock_unlock(&s->lock);
            return BS_FORGE_OK;
        }
    }
    bs_lock_unlock(&s->lock);
    return BS_FORGE_ERR_FULL;
}

static void xess_destroy_ctx(void *ctx, uint32_t h) {
    xess_patron_ctx_t *s = (xess_patron_ctx_t *)ctx;
    if (!s || !s->polish || h == 0u || h > P_XESS_MAX_CTXS) return;
    bs_lock_lock(&s->lock);
    xess_ctx_slot_t *c = &s->ctxs[h - 1u];
    if (c->in_use) {
        xess_destroy_fx_locked(s, &c->sr);
        xess_destroy_fx_locked(s, &c->fg);
        (void)bs_mem_zero(NULL, c, sizeof(*c));
    }
    bs_lock_unlock(&s->lock);
}

static int xess_set_jitter_scale(void *ctx, uint32_t h, float x, float y) {
    xess_patron_ctx_t *s = (xess_patron_ctx_t *)ctx;
    if (!s || h == 0u || h > P_XESS_MAX_CTXS) return BS_FORGE_ERR_INVALID;
    bs_lock_lock(&s->lock);
    int rc = BS_FORGE_ERR_INVALID;
    if (s->ctxs[h - 1u].in_use) {
        s->ctxs[h - 1u].jitter_scale_x = x;
        s->ctxs[h - 1u].jitter_scale_y = y;
        rc = BS_FORGE_OK;
    }
    bs_lock_unlock(&s->lock);
    return rc;
}

static int xess_set_velocity_scale(void *ctx, uint32_t h, float x, float y) {
    xess_patron_ctx_t *s = (xess_patron_ctx_t *)ctx;
    if (!s || h == 0u || h > P_XESS_MAX_CTXS) return BS_FORGE_ERR_INVALID;
    bs_lock_lock(&s->lock);
    int rc = BS_FORGE_ERR_INVALID;
    if (s->ctxs[h - 1u].in_use) {
        s->ctxs[h - 1u].vel_scale_x = x;
        s->ctxs[h - 1u].vel_scale_y = y;
        rc = BS_FORGE_OK;
    }
    bs_lock_unlock(&s->lock);
    return rc;
}

static int xess_init_scaler(xess_patron_ctx_t *s, uint32_t ctx_handle, int is_fg,
                            const bs_core_fx_desc_t *fxd, uint32_t norm_flags, uint32_t init_flags) {
    if (s->temper && s->temper->vt && s->temper->vt->validate_tex_dims &&
        !s->temper->vt->validate_tex_dims(s->temper->temper, BS_TEMPER_TEX_DIM_2D,
                                          fxd->output_w, fxd->output_h, 1u)) {
        if (s->nib) bs_nibbler_fault(s->nib, "patron.xess", BS_NIB_LEVEL_ERROR, "temper_dim_oob",
                                     "xess_init_scaler", fxd->output_w, fxd->output_h, 0u, NULL, 0u);
        return BS_FORGE_ERR_INVALID;
    }
    bs_lock_lock(&s->lock);
    xess_ctx_slot_t *c = &s->ctxs[ctx_handle - 1u];
    if (!c->in_use) {
        bs_lock_unlock(&s->lock);
        return BS_FORGE_ERR_INVALID;
    }
    xess_fx_handle_t *dst = is_fg ? &c->fg : &c->sr;
    xess_destroy_fx_locked(s, dst);
    if (s->live_scalers >= P_XESS_MAX_CTXS) {
        bs_lock_unlock(&s->lock);
        return BS_FORGE_ERR_FULL;
    }
    bs_fx_id fid = s->polish->vt->fx_create(s->polish->polish, fxd);
    if (!BS_FX_ID_IS_VALID(fid)) {
        bs_lock_unlock(&s->lock);
        if (s->nib) bs_nibbler_fault(s->nib, "patron.xess", BS_NIB_LEVEL_ERROR, "fx_create_failed",
                                     "xess_init_scaler", fxd->output_w, fxd->output_h, 0u, NULL, (uint32_t)is_fg);
        return BS_FORGE_ERR_INVALID;
    }
    dst->fx_id         = fid;
    dst->norm.input_w  = fxd->input_w;
    dst->norm.input_h  = fxd->input_h;
    dst->norm.output_w = fxd->output_w;
    dst->norm.output_h = fxd->output_h;
    dst->norm.flags    = norm_flags;
    dst->norm.reserved = 0u;
    s->live_scalers++;
    if (!is_fg) c->init_flags = init_flags;
    c->out_w = fxd->output_w;
    c->out_h = fxd->output_h;
    bs_lock_unlock(&s->lock);
    return BS_FORGE_OK;
}

static int xess_init_sr(void *ctx, const p_xess_init_sr_desc_t *desc) {
    xess_patron_ctx_t *s = (xess_patron_ctx_t *)ctx;
    if (!s || !s->polish || !desc || desc->ctx_handle == 0u || desc->ctx_handle > P_XESS_MAX_CTXS ||
        desc->output_w == 0u || desc->output_h == 0u) {
        return BS_FORGE_ERR_INVALID;
    }
    uint32_t in_w = desc->input_w, in_h = desc->input_h;
    if (in_w == 0u || in_h == 0u) {
        (void)s->polish->vt->calc_render_size(desc->output_w, desc->output_h,
                                              xess_map_quality(desc->quality_setting), &in_w, &in_h);
    }
    uint32_t pf = xess_map_flags(desc->init_flags);
    bs_core_fx_desc_t fxd;
    (void)bs_mem_zero(NULL, &fxd, sizeof(fxd));
    fxd.kind                  = BS_CORE_FX_TEMPORAL;
    fxd.input_w               = in_w;
    fxd.input_h               = in_h;
    fxd.output_w              = desc->output_w;
    fxd.output_h              = desc->output_h;
    fxd.color_format          = desc->color_mtl_fmt;
    fxd.output_format         = desc->output_mtl_fmt;
    fxd.depth_format          = desc->depth_mtl_fmt;
    fxd.motion_format         = desc->motion_mtl_fmt;
    fxd.color_processing_mode = (pf & BS_POLISH_FLAG_HDR) ? 2u : 0u;
    fxd.auto_exposure         = (pf & BS_POLISH_FLAG_AUTO_EXPOSURE) ? 1u : 0u;
    fxd.sync_init             = 1u;
    return xess_init_scaler(s, desc->ctx_handle, 0, &fxd, pf, desc->init_flags);
}

static int xess_init_fg(void *ctx, const p_xess_init_fg_desc_t *desc) {
    xess_patron_ctx_t *s = (xess_patron_ctx_t *)ctx;
    if (!s || !s->polish || !desc || desc->ctx_handle == 0u || desc->ctx_handle > P_XESS_MAX_CTXS ||
        desc->width == 0u || desc->height == 0u) {
        return BS_FORGE_ERR_INVALID;
    }
    uint32_t pf = xess_map_flags(desc->init_flags);
    bs_core_fx_desc_t fxd;
    (void)bs_mem_zero(NULL, &fxd, sizeof(fxd));
    fxd.kind                  = BS_CORE_FX_FRAME_INTERP;
    fxd.input_w               = desc->width;
    fxd.input_h               = desc->height;
    fxd.output_w              = desc->width;
    fxd.output_h              = desc->height;
    fxd.color_format          = desc->color_mtl_fmt;
    fxd.output_format         = desc->output_mtl_fmt;
    fxd.depth_format          = desc->depth_mtl_fmt;
    fxd.motion_format         = desc->motion_mtl_fmt;
    fxd.color_processing_mode = (pf & BS_POLISH_FLAG_HDR) ? 2u : 0u;
    fxd.auto_exposure         = (pf & BS_POLISH_FLAG_AUTO_EXPOSURE) ? 1u : 0u;
    fxd.sync_init             = 1u;
    return xess_init_scaler(s, desc->ctx_handle, 1, &fxd, pf, desc->init_flags);
}

static int xess_prepare_exec(void *ctx, const p_xess_exec_desc_t *exec,
                             bs_core_fx_encode_t *out_fx_params) {
    xess_patron_ctx_t *s = (xess_patron_ctx_t *)ctx;
    if (!s || !s->polish || !exec || !out_fx_params ||
        exec->ctx_handle == 0u || exec->ctx_handle > P_XESS_MAX_CTXS) {
        return BS_FORGE_ERR_INVALID;
    }
    bs_lock_lock(&s->lock);
    const xess_ctx_slot_t *c = &s->ctxs[exec->ctx_handle - 1u];
    if (!c->in_use) {
        bs_lock_unlock(&s->lock);
        return BS_FORGE_ERR_INVALID;
    }
    xess_fx_handle_t fh = exec->is_fg ? c->fg : c->sr;
    float jx_s = c->jitter_scale_x, jy_s = c->jitter_scale_y;
    float vx_s = c->vel_scale_x,    vy_s = c->vel_scale_y;
    bs_lock_unlock(&s->lock);
    if (!BS_FX_ID_IS_VALID(fh.fx_id)) return BS_FORGE_ERR_INVALID;

    (void)bs_mem_zero(NULL, out_fx_params, sizeof(*out_fx_params));
    out_fx_params->fx_slot         = BS_POLISH_FX_ID_TAG | (uint32_t)(fh.fx_id.raw & 0xFFFFFFFFull);
    out_fx_params->fx_gen          = (uint32_t)(fh.fx_id.raw >> 32);
    out_fx_params->color_slot      = exec->color_slot;
    out_fx_params->color_gen       = exec->color_gen;
    out_fx_params->prev_color_slot = exec->prev_color_slot;
    out_fx_params->prev_color_gen  = exec->prev_color_gen;
    out_fx_params->output_slot     = exec->output_slot;
    out_fx_params->output_gen      = exec->output_gen;
    out_fx_params->depth_slot      = exec->depth_slot;
    out_fx_params->depth_gen       = exec->depth_gen;
    out_fx_params->motion_slot     = exec->motion_slot;
    out_fx_params->motion_gen      = exec->motion_gen;
    out_fx_params->jitter_x        = exec->jitter_x * jx_s;
    out_fx_params->jitter_y        = exec->jitter_y * jy_s;
    out_fx_params->motion_scale_x  = vx_s;
    out_fx_params->motion_scale_y  = vy_s;
    out_fx_params->pre_exposure    = (exec->exposure_scale > 0.0f) ? exec->exposure_scale : 1.0f;
    out_fx_params->delta_time      = exec->delta_time;
    out_fx_params->near_plane      = exec->near_plane;
    out_fx_params->far_plane       = exec->far_plane;
    out_fx_params->fov_rad         = exec->fov_rad;
    out_fx_params->reset_history   = exec->reset_history;

    return (s->polish->vt->normalize_fx_encode(&fh.norm, out_fx_params) == BS_CORE_OK)
               ? BS_FORGE_OK : BS_FORGE_ERR_INVALID;
}

static int xess_execute_direct(void *ctx, struct bs_core_cmd_enc *enc_or_null,
                               const bs_anvil_polish_fx_ids_t *tex_ids,
                               const p_xess_exec_desc_t *exec) {
    xess_patron_ctx_t *s = (xess_patron_ctx_t *)ctx;
    if (!s || !s->polish || !s->frame || !s->frame->vt->emit_polish_fx || !s->frame->vt->enc_primary ||
        !tex_ids || !exec) {
        return BS_FORGE_ERR_INVALID;
    }
    const bs_forge_frame_service_v1_t *fs = s->frame;

    bs_core_fx_encode_t fxp;
    int rc = xess_prepare_exec(ctx, exec, &fxp);
    if (rc != BS_FORGE_OK) return rc;

    struct bs_core_cmd_enc *cenc = enc_or_null ? enc_or_null : fs->vt->enc_primary(fs->cmd);
    if (!cenc) return BS_FORGE_ERR_INVALID;

    bs_fx_id fid = { ((uint64_t)fxp.fx_gen << 32) | (uint64_t)(fxp.fx_slot & ~BS_POLISH_FX_ID_TAG) };
    return (fs->vt->emit_polish_fx(fs->anvil, cenc, fid, tex_ids, &fxp) == BS_ANVIL_OK)
               ? BS_FORGE_OK : BS_FORGE_ERR_INVALID;
}

typedef int (*xess_rpc_fn_t)(xess_patron_ctx_t *s, const void *in_buf, uint32_t in_len,
                             void *out_buf, uint32_t out_cap, uint32_t *out_len);

static int xess_rpc_get_caps(xess_patron_ctx_t *s, const void *in_buf, uint32_t in_len,
                             void *out_buf, uint32_t out_cap, uint32_t *out_len) {
    (void)in_buf; (void)in_len;
    if (!out_buf || out_cap < (uint32_t)sizeof(p_xess_rpc_caps_t)) return BS_FORGE_ERR_INVALID;
    p_xess_rpc_caps_t caps = { 0u, 0u };
    int rc = xess_get_caps(s, &caps.sr_supported, &caps.fg_supported);
    if (rc != BS_FORGE_OK) return rc;
    (void)bs_mem_copy(NULL, out_buf, out_cap, &caps, sizeof(caps));
    if (out_len) *out_len = (uint32_t)sizeof(caps);
    return BS_FORGE_OK;
}

static int xess_rpc_optimal_res(xess_patron_ctx_t *s, const void *in_buf, uint32_t in_len,
                                void *out_buf, uint32_t out_cap, uint32_t *out_len) {
    if (!in_buf || in_len < (uint32_t)sizeof(p_xess_rpc_opt_res_in_t) ||
        !out_buf || out_cap < (uint32_t)sizeof(p_xess_rpc_opt_res_out_t)) {
        return BS_FORGE_ERR_INVALID;
    }
    p_xess_rpc_opt_res_in_t req;
    (void)bs_mem_copy(NULL, &req, sizeof(req), in_buf, sizeof(req));
    p_xess_rpc_opt_res_out_t rep = { 0u, 0u };
    int rc = xess_get_optimal_input_res(s, req.out_w, req.out_h, req.quality, &rep.in_w, &rep.in_h);
    if (rc != BS_FORGE_OK) return rc;
    (void)bs_mem_copy(NULL, out_buf, out_cap, &rep, sizeof(rep));
    if (out_len) *out_len = (uint32_t)sizeof(rep);
    return BS_FORGE_OK;
}

static int xess_rpc_create_ctx(xess_patron_ctx_t *s, const void *in_buf, uint32_t in_len,
                               void *out_buf, uint32_t out_cap, uint32_t *out_len) {
    (void)in_buf; (void)in_len;
    if (!out_buf || out_cap < (uint32_t)sizeof(p_xess_rpc_handle_t)) return BS_FORGE_ERR_INVALID;
    p_xess_rpc_handle_t rep = { 0u };
    int rc = xess_create_ctx(s, &rep.handle);
    if (rc != BS_FORGE_OK) return rc;
    (void)bs_mem_copy(NULL, out_buf, out_cap, &rep, sizeof(rep));
    if (out_len) *out_len = (uint32_t)sizeof(rep);
    return BS_FORGE_OK;
}

static int xess_rpc_destroy_ctx(xess_patron_ctx_t *s, const void *in_buf, uint32_t in_len,
                                void *out_buf, uint32_t out_cap, uint32_t *out_len) {
    (void)out_buf; (void)out_cap; (void)out_len;
    if (!in_buf || in_len < (uint32_t)sizeof(p_xess_rpc_handle_t)) return BS_FORGE_ERR_INVALID;
    p_xess_rpc_handle_t req;
    (void)bs_mem_copy(NULL, &req, sizeof(req), in_buf, sizeof(req));
    xess_destroy_ctx(s, req.handle);
    return BS_FORGE_OK;
}

static int xess_rpc_set_scales(xess_patron_ctx_t *s, const void *in_buf, uint32_t in_len,
                               void *out_buf, uint32_t out_cap, uint32_t *out_len) {
    (void)out_buf; (void)out_cap; (void)out_len;
    if (!in_buf || in_len < (uint32_t)sizeof(p_xess_rpc_scales_t)) return BS_FORGE_ERR_INVALID;
    p_xess_rpc_scales_t req;
    (void)bs_mem_copy(NULL, &req, sizeof(req), in_buf, sizeof(req));
    return req.is_velocity ? xess_set_velocity_scale(s, req.ctx_handle, req.x, req.y)
                           : xess_set_jitter_scale(s, req.ctx_handle, req.x, req.y);
}

static int xess_rpc_init_sr(xess_patron_ctx_t *s, const void *in_buf, uint32_t in_len,
                            void *out_buf, uint32_t out_cap, uint32_t *out_len) {
    (void)out_buf; (void)out_cap; (void)out_len;
    if (!in_buf || in_len < (uint32_t)sizeof(p_xess_rpc_init_sr_t)) return BS_FORGE_ERR_INVALID;
    p_xess_rpc_init_sr_t req;
    (void)bs_mem_copy(NULL, &req, sizeof(req), in_buf, sizeof(req));
    p_xess_init_sr_desc_t d = {
        req.ctx_handle, req.input_w, req.input_h, req.output_w, req.output_h,
        req.quality_setting, req.init_flags, req.color_mtl_fmt, req.output_mtl_fmt,
        req.depth_mtl_fmt, req.motion_mtl_fmt
    };
    return xess_init_sr(s, &d);
}

static int xess_rpc_init_fg(xess_patron_ctx_t *s, const void *in_buf, uint32_t in_len,
                            void *out_buf, uint32_t out_cap, uint32_t *out_len) {
    (void)out_buf; (void)out_cap; (void)out_len;
    if (!in_buf || in_len < (uint32_t)sizeof(p_xess_rpc_init_fg_t)) return BS_FORGE_ERR_INVALID;
    p_xess_rpc_init_fg_t req;
    (void)bs_mem_copy(NULL, &req, sizeof(req), in_buf, sizeof(req));
    p_xess_init_fg_desc_t d = {
        req.ctx_handle, req.width, req.height, req.init_flags,
        req.color_mtl_fmt, req.output_mtl_fmt, req.depth_mtl_fmt, req.motion_mtl_fmt
    };
    return xess_init_fg(s, &d);
}

static int xess_rpc_prepare_exec(xess_patron_ctx_t *s, const void *in_buf, uint32_t in_len,
                                 void *out_buf, uint32_t out_cap, uint32_t *out_len) {
    if (!in_buf || in_len < (uint32_t)sizeof(p_xess_rpc_exec_t) ||
        !out_buf || out_cap < (uint32_t)sizeof(bs_core_fx_encode_t)) {
        return BS_FORGE_ERR_INVALID;
    }
    p_xess_rpc_exec_t req;
    (void)bs_mem_copy(NULL, &req, sizeof(req), in_buf, sizeof(req));
    p_xess_exec_desc_t ed = {
        req.ctx_handle, req.is_fg, req.color_slot, req.color_gen,
        req.prev_color_slot, req.prev_color_gen, req.output_slot, req.output_gen,
        req.depth_slot, req.depth_gen, req.motion_slot, req.motion_gen,
        req.jitter_x, req.jitter_y, req.exposure_scale, req.delta_time,
        req.near_plane, req.far_plane, req.fov_rad, req.reset_history
    };
    bs_core_fx_encode_t fxp;
    int rc = xess_prepare_exec(s, &ed, &fxp);
    if (rc != BS_FORGE_OK) return rc;
    (void)bs_mem_copy(NULL, out_buf, out_cap, &fxp, sizeof(fxp));
    if (out_len) *out_len = (uint32_t)sizeof(fxp);
    return BS_FORGE_OK;
}

static const xess_rpc_fn_t kXessRpcOps[P_XESS_RPC_OP_COUNT] = {
    [P_XESS_RPC_OP_GET_CAPS]     = xess_rpc_get_caps,
    [P_XESS_RPC_OP_OPTIMAL_RES]  = xess_rpc_optimal_res,
    [P_XESS_RPC_OP_CREATE_CTX]   = xess_rpc_create_ctx,
    [P_XESS_RPC_OP_DESTROY_CTX]  = xess_rpc_destroy_ctx,
    [P_XESS_RPC_OP_SET_SCALES]   = xess_rpc_set_scales,
    [P_XESS_RPC_OP_INIT_SR]      = xess_rpc_init_sr,
    [P_XESS_RPC_OP_INIT_FG]      = xess_rpc_init_fg,
    [P_XESS_RPC_OP_PREPARE_EXEC] = xess_rpc_prepare_exec,
};

static int xess_rpc_call(void *ctx, uint32_t sub_op, const void *in_buf, uint32_t in_len,
                         void *out_buf, uint32_t out_cap, uint32_t *out_len) {
    xess_patron_ctx_t *s = (xess_patron_ctx_t *)ctx;
    if (out_len) *out_len = 0u;
    if (!s || sub_op >= P_XESS_RPC_OP_COUNT || !kXessRpcOps[sub_op]) return BS_FORGE_ERR_INVALID;
    return kXessRpcOps[sub_op](s, in_buf, in_len, out_buf, out_cap, out_len);
}

static int xess_patron_init(const bs_forge_services_v1_t *svc, void **out_ctx) {
    if (!svc || !out_ctx || !svc->lookup_service) return BS_FORGE_ERR_INVALID;
    const bs_forge_polish_service_v1_t *ps = bs_forge_lookup_polish_v1(svc);
    if (!ps || !ps->vt->fx_create || !ps->vt->fx_destroy || !ps->vt->fx_get_caps ||
        !ps->vt->calc_render_size || !ps->vt->normalize_fx_encode) {
        return BS_FORGE_ERR_NOENT;
    }

    xess_patron_ctx_t *s = (xess_patron_ctx_t *)bs_mem_host_calloc(NULL, 1u, sizeof(*s));
    if (!s) return BS_FORGE_ERR_NOMEM;
    s->svc    = *svc;
    s->polish = ps;
    s->frame  = bs_forge_lookup_frame_v1(svc);
    s->res    = bs_forge_lookup_resource_v1(svc);
    s->disp   = bs_forge_lookup_display_v1(svc);
    s->sync   = bs_forge_lookup_sync_v1(svc);
    s->temper = bs_forge_lookup_temper_v1(svc);
    s->nib    = bs_forge_lookup_nibbler_v1(svc);
    s->lock   = (bs_lock_t)BS_LOCK_INIT;

    s->service.size                  = (uint32_t)sizeof(s->service);
    s->service.abi_version           = BS_FORGE_ABI_VERSION;
    s->service.ctx                   = s;
    s->service.get_caps              = xess_get_caps;
    s->service.get_optimal_input_res = xess_get_optimal_input_res;
    s->service.create_ctx            = xess_create_ctx;
    s->service.destroy_ctx           = xess_destroy_ctx;
    s->service.set_jitter_scale      = xess_set_jitter_scale;
    s->service.set_velocity_scale    = xess_set_velocity_scale;
    s->service.init_sr               = xess_init_sr;
    s->service.init_fg               = xess_init_fg;
    s->service.prepare_exec          = xess_prepare_exec;
    s->service.execute_direct        = xess_execute_direct;

    s->rpc_service.size        = (uint32_t)sizeof(s->rpc_service);
    s->rpc_service.abi_version = BS_GUEST_RPC_ABI_V1;
    s->rpc_service.ctx         = s;
    s->rpc_service.call        = xess_rpc_call;
    s->rpc_service.exec_batch  = NULL;

    if (svc->size >= (uint32_t)sizeof(bs_forge_services_v1_t) && svc->register_capability) {
        bs_cap_desc_v1_t cap = {
            (uint32_t)sizeof(bs_cap_desc_v1_t), BS_CAP_DOMAIN_POLISH,
            "polish.xess", "xess.patron.2.0", BS_CAP_VERSION(2u, 0u, 0u),
            BS_CAP_PRIO_DROPIN, BS_FORGE_ABI_VERSION, 0u, &s->service
        };
        (void)svc->register_capability(svc->host_ctx, svc->self_service_id, &cap);
        bs_cap_desc_v1_t rpc_cap = {
            (uint32_t)sizeof(bs_cap_desc_v1_t), BS_CAP_DOMAIN_POLISH,
            P_XESS_RPC_CAP_NAME, "xess.rpc.2.0", BS_CAP_VERSION(2u, 0u, 0u),
            BS_CAP_PRIO_DROPIN, BS_GUEST_RPC_ABI_V1, 0u, &s->rpc_service
        };
        (void)svc->register_capability(svc->host_ctx, svc->self_service_id, &rpc_cap);
        p_xess_selftest_register(&s->selftest, svc, &s->service, s->frame, s->res, s->disp, s->sync);
    }

    *out_ctx = s;
    return BS_FORGE_OK;
}

static void xess_patron_shutdown(void *ctx) {
    xess_patron_ctx_t *s = (xess_patron_ctx_t *)ctx;
    if (!s) return;
    p_xess_selftest_cleanup(&s->selftest);
    if (s->polish) {
        bs_lock_lock(&s->lock);
        for (uint32_t i = 0u; i < P_XESS_MAX_CTXS; i++) {
            if (s->ctxs[i].in_use) {
                xess_destroy_fx_locked(s, &s->ctxs[i].sr);
                xess_destroy_fx_locked(s, &s->ctxs[i].fg);
                s->ctxs[i].in_use = 0u;
            }
        }
        bs_lock_unlock(&s->lock);
    }
    bs_mem_host_free(NULL, s);
}

static void *xess_patron_query_service(void *ctx, const char *service_name) {
    xess_patron_ctx_t *s = (xess_patron_ctx_t *)ctx;
    if (!s || !service_name) return NULL;
    if (strcmp(service_name, P_XESS_SERVICE_NAME) == 0) return &s->service;
    if (strcmp(service_name, P_XESS_RPC_CAP_NAME) == 0) return &s->rpc_service;
    return NULL;
}

const bs_forge_services_contract_v1_t *p_xess_get_contract_v1(void) {
    static const bs_forge_services_contract_v1_t kAbi = {
        (uint32_t)sizeof(bs_forge_services_contract_v1_t),
        BS_FORGE_ABI_VERSION,
        P_XESS_PATRON_ID,
        P_XESS_SERVICE_NAME,
        xess_patron_init,
        xess_patron_shutdown,
        NULL,
        NULL,
        xess_patron_query_service,
        BS_FORGE_PRIO_NORMAL,
        0u,
        "Intel XeSS Upscaler Patron"
    };
    return &kAbi;
}
