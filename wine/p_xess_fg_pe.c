/*
 * xess.patron/wine/p_xess_fg_pe.c
 * Thin Windows PE (ARM64EC / x64) Intel XeSS 2 Frame Generation shim (libxess_fg.dll).
 * Bridges into xess.patron via Blacksmith SDK bs_wine_patron_bridge ("guest.rpc.xess").
 */
#include "bs_wine_patron_bridge.h"
#include "bs_abi_gpu_wire.h"
#include "p_xess_rpc.h"

#include <stdint.h>

typedef struct p_xess_fg_pe_ctx {
    uint32_t forge_handle;
} p_xess_fg_pe_ctx_t;

typedef struct p_xess_fg_vk_exec {
    uint64_t prevColor;
    uint64_t currColor;
    uint64_t depth;
    uint64_t motionVectors;
    uint64_t output;
    float    deltaTime;
    float    nearPlane;
    float    farPlane;
    float    fovRad;
    uint32_t resetHistory;
} p_xess_fg_vk_exec_t;

static bs_wine_patron_client_t g_client;

static int xess_fg_ensure_bound(int need_vk) {
    if (bs_wine_patron_bind(&g_client, P_XESS_RPC_CAP_NAME) != BS_WPB_OK) return 0;
    if (need_vk && (!g_client.p_vk_resolve_image || !g_client.p_vk_record_fx)) {
        if (bs_wine_patron_bind_vk_interop(&g_client) != BS_WPB_OK) return 0;
    }
    return 1;
}

int32_t xessFGGetVersion(uint16_t out_ver[4]) {
    if (!out_ver) return -1;
    out_ver[0] = 2u; out_ver[1] = 0u; out_ver[2] = 1u; out_ver[3] = 0u;
    return 0;
}

int32_t xessFGVKCreateContext(void *device, void **phContext) {
    (void)device;
    if (!phContext) return -1;
    *phContext = NULL;
    if (!xess_fg_ensure_bound(1)) return -3;

    p_xess_fg_pe_ctx_t *c = (p_xess_fg_pe_ctx_t *)bs_wine_patron_calloc(1u, sizeof(*c));
    if (!c) return -1;

    p_xess_rpc_handle_t out_h;
    bs_wine_patron_zero(&out_h, sizeof(out_h));
    uint32_t out_len = 0u;
    if (bs_wine_patron_call(&g_client, P_XESS_RPC_OP_CREATE_CTX, NULL, 0u,
                            &out_h, (uint32_t)sizeof(out_h), &out_len, 0u) != BS_WPB_OK ||
        out_len < (uint32_t)sizeof(out_h) || out_h.handle == 0u) {
        bs_wine_patron_free(c);
        return -3;
    }
    c->forge_handle = out_h.handle;
    *phContext      = c;
    return 0;
}

int32_t xessFGDestroyContext(void *hContext) {
    p_xess_fg_pe_ctx_t *c = (p_xess_fg_pe_ctx_t *)hContext;
    if (!c) return -1;
    if (c->forge_handle && xess_fg_ensure_bound(0)) {
        p_xess_rpc_handle_t in_h = { c->forge_handle };
        (void)bs_wine_patron_call(&g_client, P_XESS_RPC_OP_DESTROY_CTX,
                                  &in_h, (uint32_t)sizeof(in_h), NULL, 0u, NULL, 0u);
    }
    bs_wine_patron_free(c);
    return 0;
}

int32_t xessFGVKInit(void *hContext, uint32_t width, uint32_t height, uint32_t initFlags) {
    p_xess_fg_pe_ctx_t *c = (p_xess_fg_pe_ctx_t *)hContext;
    if (!c || !xess_fg_ensure_bound(0)) return -1;
    p_xess_rpc_init_fg_t fd;
    bs_wine_patron_zero(&fd, sizeof(fd));
    fd.ctx_handle = c->forge_handle;
    fd.width      = width;
    fd.height     = height;
    fd.init_flags = initFlags;
    return (bs_wine_patron_call(&g_client, P_XESS_RPC_OP_INIT_FG, &fd, (uint32_t)sizeof(fd),
                                NULL, 0u, NULL, 0u) == BS_WPB_OK) ? 0 : -1;
}

int32_t xessFGVKExecute(void *hContext, void *commandBuffer, const p_xess_fg_vk_exec_t *pExec) {
    p_xess_fg_pe_ctx_t *c = (p_xess_fg_pe_ctx_t *)hContext;
    if (!c || !commandBuffer || !pExec || !xess_fg_ensure_bound(1)) return -1;

    p_xess_rpc_exec_t ed;
    bs_wine_patron_zero(&ed, sizeof(ed));
    ed.ctx_handle = c->forge_handle;
    ed.is_fg      = 1u;
    g_client.p_vk_resolve_image(pExec->prevColor,     &ed.prev_color_slot, &ed.prev_color_gen);
    g_client.p_vk_resolve_image(pExec->currColor,     &ed.color_slot,      &ed.color_gen);
    g_client.p_vk_resolve_image(pExec->depth,         &ed.depth_slot,      &ed.depth_gen);
    g_client.p_vk_resolve_image(pExec->motionVectors, &ed.motion_slot,     &ed.motion_gen);
    g_client.p_vk_resolve_image(pExec->output,        &ed.output_slot,     &ed.output_gen);
    ed.delta_time    = pExec->deltaTime;
    ed.near_plane    = pExec->nearPlane;
    ed.far_plane     = pExec->farPlane;
    ed.fov_rad       = pExec->fovRad;
    ed.reset_history = pExec->resetHistory ? 1u : 0u;

    bs_core_fx_encode_t fxp;
    bs_wine_patron_zero(&fxp, sizeof(fxp));
    uint32_t out_len = 0u;
    if (bs_wine_patron_call(&g_client, P_XESS_RPC_OP_PREPARE_EXEC, &ed, (uint32_t)sizeof(ed),
                            &fxp, (uint32_t)sizeof(fxp), &out_len, 0u) != BS_WPB_OK ||
        out_len < (uint32_t)sizeof(fxp)) {
        return -1;
    }
    return (g_client.p_vk_record_fx(commandBuffer, &fxp) == 0) ? 0 : -1;
}

BOOL WINAPI DllMain(HINSTANCE hinst, DWORD reason, LPVOID reserved) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(hinst);
        bs_wine_patron_init(&g_client);
        return TRUE;
    }
    if (reason == DLL_PROCESS_DETACH) {
        bs_wine_patron_shutdown(&g_client, reserved != NULL ? 1 : 0);
    }
    return TRUE;
}
