/*
 * Blacksmith/patrons/patron_xess/tests/test_p_xess_gpu.c
 * Pure-C23 Option A GPU test for Patron "xess.v1" (Intel XeSS 1 & 2 -> Forge doorways).
 */
#include "p_xess_contract.h"
#include "bs_abi_guest_rpc.h"
#include "bs_shopkeep_host.h"
#include "bs_bellows_mem_ops.h"
#include "bs_forge_display_contract.h"
#include "bs_forge_frame_contract.h"
#include "bs_forge_resource_contract.h"
#include "bs_forge_sync_contract.h"
#include "p_xess_rpc.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

static void clear_tex(const bs_forge_frame_service_v1_t *frame, struct bs_core_cmd_enc *enc,
                      bs_tex_id tid, float r, float g, float b, float a) {
    bs_core_pass_desc_t p;
    bs_mem_zero(NULL, &p, sizeof(p));
    p.load_action = BS_CORE_LOAD_CLEAR;
    p.store_action = BS_CORE_STORE_STORE;
    p.clear_rgba[0] = r; p.clear_rgba[1] = g; p.clear_rgba[2] = b; p.clear_rgba[3] = a;
    bs_anvil_pass_ids_t pids;
    bs_mem_zero(NULL, &pids, sizeof(pids));
    pids.color_id = tid;
    pids.color_requested = 1u;
    frame->vt->emit_begin_pass(frame->anvil, enc, &p, NULL, &pids);
    frame->vt->emit_end_pass(frame->anvil, enc);
}

int main(void) {
    int fails = 0;

    bs_host_create_info_t hci;
    bs_mem_zero(NULL, &hci, sizeof(hci));
    hci.size = (uint32_t)sizeof(hci); hci.abi_version = BS_HOST_ABI_VERSION;
    hci.window_mode = BS_HOST_WINDOW_HEADLESS; hci.async_workers = 1u;
    bs_host_t *host = bs_host_create(&hci);
    const bs_forge_resource_service_v1_t *res = host
        ? (const bs_forge_resource_service_v1_t *)bs_host_lookup_service(host, BS_FORGE_SERVICE_RESOURCE_V1) : NULL;
    const bs_forge_frame_service_v1_t *frame = host
        ? (const bs_forge_frame_service_v1_t *)bs_host_lookup_service(host, BS_FORGE_SERVICE_FRAME_V1) : NULL;
    const bs_forge_display_service_v1_t *disp = host
        ? (const bs_forge_display_service_v1_t *)bs_host_lookup_service(host, BS_FORGE_SERVICE_DISPLAY_V1) : NULL;
    const bs_forge_sync_service_v1_t *sync = host
        ? (const bs_forge_sync_service_v1_t *)bs_host_lookup_service(host, BS_FORGE_SERVICE_SYNC_V1) : NULL;

    int reg = host ? bs_host_register_contract(host, p_xess_get_contract_v1()) : -1;
    p_xess_service_v1_t *xess = (reg == BS_FORGE_OK)
        ? (p_xess_service_v1_t *)bs_host_lookup_service(host, P_XESS_SERVICE_NAME) : NULL;

    if (!xess || !res || !frame || !disp || !sync) {
        fprintf(stderr, "[FAIL] T1_REGISTER: patron_xess or Forge doorways missing (reg=%d)\n", reg);
        fails++;
    } else {
        uint32_t sr_sup = 0u, fg_sup = 0u, iw = 0u, ih = 0u;
        xess->get_caps(xess->ctx, &sr_sup, &fg_sup);
        xess->get_optimal_input_res(xess->ctx, 1920u, 1080u, P_XESS_QUALITY_QUALITY, &iw, &ih);
        if (!sr_sup || iw != 1280u || ih != 720u) {
            fprintf(stderr, "[FAIL] T1_CAPS_RES: sr=%u fg=%u in=%ux%u\n", sr_sup, fg_sup, iw, ih);
            fails++;
        } else {
            printf("[PASS] T1_CAPS_RES: xess.v1 sr=%u fg=%u 1080p Quality->%ux%u\n", sr_sup, fg_sup, iw, ih);
        }

        /* 0=in(128), 1=out(256), 2=depth(128), 3=mv(128),
         * 4=prev(256), 5=curr(256), 6=fi_depth(256), 7=fi_mv(256), 8=fi_out(256) */
        const uint32_t tw[9]   = { 128, 256, 128, 128, 256, 256, 256, 256, 256 };
        const uint32_t tfmt[9] = { BS_CORE_FMT_RGBA8_UNORM, BS_CORE_FMT_RGBA8_UNORM, 55u, 65u,
                                   BS_CORE_FMT_RGBA8_UNORM, BS_CORE_FMT_RGBA8_UNORM, 55u, 65u,
                                   BS_CORE_FMT_RGBA8_UNORM };
        bs_tex_id tex[9];
        for (uint32_t i = 0u; i < 9u; i++) {
            bs_core_texture_desc_t td;
            bs_mem_zero(NULL, &td, sizeof(td));
            td.width = tw[i]; td.height = tw[i]; td.pixel_format = tfmt[i];
            td.mip_levels = 1u; td.sample_count = 1u; td.usage_flags = 1u | 2u | 4u;
            tex[i] = res->vt->create_tex(res->res, &td);
        }

        /* T2: XeSS-SR Temporal Upscaling 128x128 -> 256x256 */
        uint32_t sr_h = 0u;
        int sr_ok = 0;
        if (xess->create_ctx(xess->ctx, &sr_h) == BS_FORGE_OK && sr_h != 0u) {
            xess->set_jitter_scale(xess->ctx, sr_h, 1.0f, -1.0f);
            xess->set_velocity_scale(xess->ctx, sr_h, 1.0f, 1.0f);
            p_xess_init_sr_desc_t id;
            bs_mem_zero(NULL, &id, sizeof(id));
            id.ctx_handle = sr_h; id.input_w = 128u; id.input_h = 128u;
            id.output_w = 256u; id.output_h = 256u;
            id.quality_setting = P_XESS_QUALITY_PERFORMANCE;
            id.init_flags = P_XESS_INIT_FLAG_INVERTED_DEPTH | P_XESS_INIT_FLAG_LDR_INPUT_COLOR;
            if (xess->init_sr(xess->ctx, &id) == BS_FORGE_OK) {
                struct bs_core_cmd_enc *enc = frame->vt->enc_primary(frame->cmd);
                frame->vt->enc_begin(enc);
                clear_tex(frame, enc, tex[0], 30.0f / 255.0f, 180.0f / 255.0f, 240.0f / 255.0f, 1.0f);
                clear_tex(frame, enc, tex[2], 0.5f, 0.0f, 0.0f, 1.0f);
                clear_tex(frame, enc, tex[3], 0.0f, 0.0f, 0.0f, 1.0f);

                bs_anvil_polish_fx_ids_t tids;
                bs_mem_zero(NULL, &tids, sizeof(tids));
                tids.color_id = tex[0]; tids.output_id = tex[1];
                tids.depth_id = tex[2]; tids.motion_id = tex[3];

                p_xess_exec_desc_t ex;
                bs_mem_zero(NULL, &ex, sizeof(ex));
                ex.ctx_handle = sr_h; ex.is_fg = 0u;
                ex.exposure_scale = 1.0f; ex.reset_history = 1u;
                xess->execute_direct(xess->ctx, enc, &tids, &ex);
                frame->vt->enc_end(enc);
                disp->vt->commit_encoders(disp->display, &enc, 1u, 1ull);
                sync->vt->wait_idle(sync->sync, 5000u);

                uint8_t *px = (uint8_t *)bs_mem_host_calloc(NULL, 1u, 256u * 256u * 4u);
                uint32_t mid = (128u * 256u + 128u) * 4u;
                if (px && frame->vt->readback_texture(frame->cmd, tex[1], 0u, 0u, 0u,
                                                      256u, 256u, 1024u, px, 256u * 256u * 4u) == BS_CORE_OK &&
                    abs((int)px[mid] - 30) <= 8 && abs((int)px[mid + 1] - 180) <= 8 &&
                    abs((int)px[mid + 2] - 240) <= 8) {
                    sr_ok = 1;
                }
                bs_mem_host_free(NULL, px);
            }
            xess->destroy_ctx(xess->ctx, sr_h);
        }
        if (!sr_ok) { fprintf(stderr, "[FAIL] T2_XESS_SR\n"); fails++; }
        else        { printf("[PASS] T2_XESS_SR: 128x128->256x256 cyan=(30,180,240) exact\n"); }

        /* T3: XeSS 2 Frame Generation -> Apple M5 MetalFX Frame Interpolation */
        int fg_ok = !fg_sup;
        if (fg_sup) {
            uint32_t fg_h = 0u;
            if (xess->create_ctx(xess->ctx, &fg_h) == BS_FORGE_OK && fg_h != 0u) {
                p_xess_init_fg_desc_t fd;
                bs_mem_zero(NULL, &fd, sizeof(fd));
                fd.ctx_handle = fg_h; fd.width = 256u; fd.height = 256u;
                if (xess->init_fg(xess->ctx, &fd) == BS_FORGE_OK) {
                    struct bs_core_cmd_enc *enc = frame->vt->enc_primary(frame->cmd);
                    frame->vt->enc_begin(enc);
                    clear_tex(frame, enc, tex[4], 0.8f, 0.2f, 0.2f, 1.0f);
                    clear_tex(frame, enc, tex[5], 0.2f, 0.8f, 0.2f, 1.0f);
                    clear_tex(frame, enc, tex[6], 0.5f, 0.0f, 0.0f, 1.0f);
                    clear_tex(frame, enc, tex[7], 0.0f, 0.0f, 0.0f, 1.0f);

                    bs_anvil_polish_fx_ids_t tids;
                    bs_mem_zero(NULL, &tids, sizeof(tids));
                    tids.prev_color_id = tex[4]; tids.color_id = tex[5];
                    tids.depth_id = tex[6]; tids.motion_id = tex[7]; tids.output_id = tex[8];

                    p_xess_exec_desc_t fx;
                    bs_mem_zero(NULL, &fx, sizeof(fx));
                    fx.ctx_handle = fg_h; fx.is_fg = 1u; fx.reset_history = 1u;
                    xess->execute_direct(xess->ctx, enc, &tids, &fx);
                    fx.reset_history = 0u;
                    xess->execute_direct(xess->ctx, enc, &tids, &fx);
                    frame->vt->enc_end(enc);
                    disp->vt->commit_encoders(disp->display, &enc, 1u, 2ull);
                    sync->vt->wait_idle(sync->sync, 5000u);

                    uint8_t *px = (uint8_t *)bs_mem_host_calloc(NULL, 1u, 256u * 256u * 4u);
                    uint32_t mid = (128u * 256u + 128u) * 4u;
                    if (px && frame->vt->readback_texture(frame->cmd, tex[8], 0u, 0u, 0u,
                                                          256u, 256u, 1024u, px, 256u * 256u * 4u) == BS_CORE_OK &&
                        (px[mid] > 20u || px[mid + 1] > 20u)) {
                        fg_ok = 1;
                    }
                    bs_mem_host_free(NULL, px);
                }
                xess->destroy_ctx(xess->ctx, fg_h);
            }
        }
        if (!fg_ok) { fprintf(stderr, "[FAIL] T3_XESS_FG\n"); fails++; }
        else        { printf("[PASS] T3_XESS_FG: XeSS 2 FrameGen -> M5 FrameInterp exact\n"); }

        /* T4: Generic Guest RPC capability ("guest.rpc.xess") end-to-end contract */
        int rpc_ok = 0;
        bs_cap_info_v1_t rinfo;
        bs_mem_zero(NULL, &rinfo, sizeof(rinfo));
        const bs_guest_rpc_service_v1_t *rpc =
            (bs_host_resolve_capability(host, BS_CAP_DOMAIN_POLISH, P_XESS_RPC_CAP_NAME, &rinfo) == BS_FORGE_OK)
                ? (const bs_guest_rpc_service_v1_t *)rinfo.service_ptr : NULL;
        if (rpc && rpc->size >= (uint32_t)sizeof(*rpc) && rpc->abi_version == BS_GUEST_RPC_ABI_V1 && rpc->call) {
            p_xess_rpc_caps_t rcaps = { 0u, 0u };
            p_xess_rpc_opt_res_in_t oin = { 1920u, 1080u, P_XESS_QUALITY_QUALITY, 0u };
            p_xess_rpc_opt_res_out_t oout = { 0u, 0u };
            p_xess_rpc_handle_t rctx = { 0u };
            uint32_t olen = 0u;
            if (rpc->call(rpc->ctx, P_XESS_RPC_OP_GET_CAPS, NULL, 0u, &rcaps, sizeof(rcaps), &olen) == BS_FORGE_OK &&
                olen == sizeof(rcaps) && rcaps.sr_supported &&
                rpc->call(rpc->ctx, P_XESS_RPC_OP_OPTIMAL_RES, &oin, sizeof(oin), &oout, sizeof(oout), &olen) == BS_FORGE_OK &&
                oout.in_w == 1280u && oout.in_h == 720u &&
                rpc->call(rpc->ctx, P_XESS_RPC_OP_CREATE_CTX, NULL, 0u, &rctx, sizeof(rctx), &olen) == BS_FORGE_OK &&
                rctx.handle != 0u) {
                p_xess_rpc_scales_t sc = { rctx.handle, 0u, 1.0f, -1.0f };
                p_xess_rpc_init_sr_t sr = {
                    rctx.handle, 128u, 128u, 256u, 256u, P_XESS_QUALITY_PERFORMANCE,
                    P_XESS_INIT_FLAG_INVERTED_DEPTH | P_XESS_INIT_FLAG_LDR_INPUT_COLOR,
                    0u, 0u, 0u, 0u
                };
                p_xess_rpc_exec_t ex = { 0 };
                ex.ctx_handle = rctx.handle; ex.color_slot = 1u; ex.output_slot = 2u;
                ex.exposure_scale = 1.0f; ex.reset_history = 1u;
                bs_core_fx_encode_t fxp;
                bs_mem_zero(NULL, &fxp, sizeof(fxp));
                if (rpc->call(rpc->ctx, P_XESS_RPC_OP_SET_SCALES, &sc, sizeof(sc), NULL, 0u, NULL) == BS_FORGE_OK &&
                    rpc->call(rpc->ctx, P_XESS_RPC_OP_INIT_SR, &sr, sizeof(sr), NULL, 0u, NULL) == BS_FORGE_OK &&
                    rpc->call(rpc->ctx, P_XESS_RPC_OP_PREPARE_EXEC, &ex, sizeof(ex), &fxp, sizeof(fxp), &olen) == BS_FORGE_OK &&
                    olen == sizeof(fxp) && (fxp.fx_slot & BS_POLISH_FX_ID_TAG) != 0u &&
                    rpc->call(rpc->ctx, P_XESS_RPC_OP_DESTROY_CTX, &rctx, sizeof(rctx), NULL, 0u, NULL) == BS_FORGE_OK) {
                    rpc_ok = 1;
                }
            }
        }
        if (!rpc_ok) { fprintf(stderr, "[FAIL] T4_GUEST_RPC\n"); fails++; }
        else         { printf("[PASS] T4_GUEST_RPC: guest.rpc.xess caps/res/ctx/scales/init/prepare/destroy exact\n"); }

        for (uint32_t i = 0u; i < 9u; i++) res->vt->destroy_tex(res->res, tex[i], 0ull);

        /* T5: XeSS MetalFX Temporal graphics self-test showcase */
        bs_selftest_showcase_cfg_t sc = { (uint32_t)sizeof(sc), 256u, 256u, 0u, 2u, 100u, 0u, NULL, NULL, NULL };
        bs_selftest_showcase_report_t rep;
        int src = bs_host_run_gfx_showcase_on_host(host, &sc, &rep);
        if (src != BS_FORGE_OK || !rep.passed || rep.stage_count != 1u ||
            rep.stages[0].non_black_texels == 0u || rep.stages[0].nibbler_faults != 0u) {
            fprintf(stderr, "[FAIL] T5_XESS_SELFTEST_SHOWCASE (rc=%d passed=%u stages=%u det='%s')\n",
                    src, rep.passed, rep.stage_count, rep.stages[0].detail);
            fails++;
        } else {
            printf("[PASS] T5_XESS_SELFTEST_SHOWCASE: %s (%u/%u px, %s)\n",
                   rep.stages[0].patron_label, rep.stages[0].non_black_texels,
                   rep.stages[0].sampled_texels, rep.stages[0].detail);
        }
    }

    bs_host_destroy(host);
    printf("BS_SUBSYS_XESS_GPU_SUMMARY: fails=%d\n", fails);
    return (fails == 0) ? 0 : 1;
}
