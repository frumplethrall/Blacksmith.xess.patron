/*
 * xess.patron/wine/p_xess_pe.c
 * Thin Windows PE (ARM64EC / x64) Intel XeSS shim (libxess.dll).
 *
 * Clean-room pure-C23 implementation matching MIT Intel XeSS SDK C ABI.
 * Bridges into xess.patron via Blacksmith SDK bs_wine_patron_bridge ("guest.rpc.xess")
 * and splices MetalFX commands via vulkan-1.dll interop. ZERO CRT mem/heap relocs.
 */
#include "bs_wine_patron_bridge.h"
#include "bs_abi_gpu_wire.h"
#include "p_xess_rpc.h"

#include <stdint.h>

#define XESS_RESULT_SUCCESS                  0
#define XESS_RESULT_ERROR_INVALID_ARGUMENT   (-1)
#define XESS_RESULT_ERROR_UNSUPPORTED_DEVICE (-3)
#define XESS_RESULT_ERROR_UNKNOWN            (-1000)
#define XESS_VK_API_VERSION_1_1              ((1u << 22) | (1u << 12))

typedef int32_t  xess_result_t;
typedef void    *xess_vk_handle_t;
typedef uint64_t xess_vk_nd_handle_t; /* 64-bit Vulkan non-dispatchable handle */
typedef struct { uint16_t major, minor, patch, reserved; } xess_version_t;
typedef struct { uint32_t x, y; } xess_2d_t;

typedef struct xess_vk_subresource_range {
    uint32_t aspectMask;
    uint32_t baseMipLevel;
    uint32_t levelCount;
    uint32_t baseArrayLayer;
    uint32_t layerCount;
} xess_vk_subresource_range_t;
_Static_assert(sizeof(xess_vk_subresource_range_t) == 20u, "VkImageSubresourceRange ABI size");

typedef struct xess_properties {
    uint32_t requiredDescriptorCount;
    uint64_t tempBufferHeapSize;
    uint64_t tempTextureHeapSize;
} xess_properties_t;

typedef struct xess_vk_image_view_info {
    xess_vk_nd_handle_t         imageView;
    xess_vk_nd_handle_t         image;
    xess_vk_subresource_range_t subresourceRange;
    uint32_t                    format;
    uint32_t                    width;
    uint32_t                    height;
} xess_vk_image_view_info_t;

typedef struct xess_vk_init_params {
    xess_2d_t           outputResolution;
    uint32_t            qualitySetting;
    uint32_t            initFlags;
    uint32_t            creationNodeMask;
    uint32_t            visibleNodeMask;
    xess_vk_nd_handle_t tempBufferHeap;
    uint64_t            bufferHeapOffset;
    xess_vk_nd_handle_t tempTextureHeap;
    uint64_t            textureHeapOffset;
    xess_vk_nd_handle_t pipelineCache;
} xess_vk_init_params_t;

typedef struct xess_vk_execute_params {
    xess_vk_image_view_info_t colorTexture;
    xess_vk_image_view_info_t velocityTexture;
    xess_vk_image_view_info_t depthTexture;
    xess_vk_image_view_info_t exposureScaleTexture;
    xess_vk_image_view_info_t responsivePixelMaskTexture;
    xess_vk_image_view_info_t outputTexture;
    float                     jitterOffsetX;
    float                     jitterOffsetY;
    float                     exposureScale;
    uint32_t                  resetHistory;
    xess_2d_t                 inputWidthHeight;
    xess_2d_t                 inputColorBase;
    xess_2d_t                 inputMotionVectorBase;
    xess_2d_t                 inputDepthBase;
    xess_2d_t                 inputResponsiveMaskBase;
    xess_2d_t                 outputColorBase;
} xess_vk_execute_params_t;

typedef struct p_xess_pe_ctx {
    uint32_t forge_handle;
    float    exposure_mult;
} p_xess_pe_ctx_t;

static bs_wine_patron_client_t g_client;

static int xess_ensure_bound(int need_vk) {
    if (bs_wine_patron_bind(&g_client, P_XESS_RPC_CAP_NAME) != BS_WPB_OK) return 0;
    if (need_vk && (!g_client.p_vk_resolve_image || !g_client.p_vk_record_fx)) {
        if (bs_wine_patron_bind_vk_interop(&g_client) != BS_WPB_OK) return 0;
    }
    return 1;
}

xess_result_t xessGetVersion(xess_version_t *pVersion) {
    if (!pVersion) return XESS_RESULT_ERROR_INVALID_ARGUMENT;
    pVersion->major    = 2u;
    pVersion->minor    = 0u;
    pVersion->patch    = 1u;
    pVersion->reserved = 0u;
    return XESS_RESULT_SUCCESS;
}

xess_result_t xessGetIntelXeFXVersion(void *hContext, xess_version_t *pVersion) {
    (void)hContext;
    return xessGetVersion(pVersion);
}

xess_result_t xessIsOptimalDriver(void *hContext) {
    (void)hContext;
    return XESS_RESULT_SUCCESS;
}

xess_result_t xessVKGetRequiredInstanceExtensions(uint32_t *instanceExtensionsCount,
                                                  const char *const **instanceExtensions,
                                                  uint32_t *minVkApiVersion) {
    if (instanceExtensionsCount) *instanceExtensionsCount = 0u;
    if (instanceExtensions)      *instanceExtensions      = NULL;
    if (minVkApiVersion)         *minVkApiVersion         = XESS_VK_API_VERSION_1_1;
    return XESS_RESULT_SUCCESS;
}

xess_result_t xessVKGetRequiredDeviceExtensions(xess_vk_handle_t instance,
                                                xess_vk_handle_t physicalDevice,
                                                uint32_t *deviceExtensionsCount,
                                                const char *const **deviceExtensions) {
    (void)instance; (void)physicalDevice;
    if (deviceExtensionsCount) *deviceExtensionsCount = 0u;
    if (deviceExtensions)      *deviceExtensions      = NULL;
    return XESS_RESULT_SUCCESS;
}

xess_result_t xessVKGetRequiredDeviceFeatures(xess_vk_handle_t instance,
                                              xess_vk_handle_t physicalDevice,
                                              void **features) {
    (void)instance; (void)physicalDevice; (void)features;
    return XESS_RESULT_SUCCESS;
}

xess_result_t xessVKCreateContext(xess_vk_handle_t instance, xess_vk_handle_t physicalDevice,
                                  xess_vk_handle_t device, void **phContext) {
    (void)instance; (void)physicalDevice; (void)device;
    if (!phContext) return XESS_RESULT_ERROR_INVALID_ARGUMENT;
    *phContext = NULL;
    if (!xess_ensure_bound(1)) return XESS_RESULT_ERROR_UNSUPPORTED_DEVICE;

    p_xess_pe_ctx_t *c = (p_xess_pe_ctx_t *)bs_wine_patron_calloc(1u, sizeof(*c));
    if (!c) return XESS_RESULT_ERROR_UNKNOWN;
    c->exposure_mult = 1.0f;

    p_xess_rpc_handle_t out_h;
    bs_wine_patron_zero(&out_h, sizeof(out_h));
    uint32_t out_len = 0u;
    if (bs_wine_patron_call(&g_client, P_XESS_RPC_OP_CREATE_CTX, NULL, 0u,
                            &out_h, (uint32_t)sizeof(out_h), &out_len, 0u) != BS_WPB_OK ||
        out_len < (uint32_t)sizeof(out_h) || out_h.handle == 0u) {
        bs_wine_patron_free(c);
        return XESS_RESULT_ERROR_UNSUPPORTED_DEVICE;
    }
    c->forge_handle = out_h.handle;
    *phContext      = c;
    return XESS_RESULT_SUCCESS;
}

xess_result_t xessDestroyContext(void *hContext) {
    p_xess_pe_ctx_t *c = (p_xess_pe_ctx_t *)hContext;
    if (!c) return XESS_RESULT_ERROR_INVALID_ARGUMENT;
    if (c->forge_handle && xess_ensure_bound(0)) {
        p_xess_rpc_handle_t in_h = { c->forge_handle };
        (void)bs_wine_patron_call(&g_client, P_XESS_RPC_OP_DESTROY_CTX,
                                  &in_h, (uint32_t)sizeof(in_h), NULL, 0u, NULL, 0u);
    }
    bs_wine_patron_free(c);
    return XESS_RESULT_SUCCESS;
}

xess_result_t xessGetOptimalInputResolution(void *hContext, const xess_2d_t *pOutputResolution,
                                            uint32_t qualitySettings,
                                            xess_2d_t *pInputResolutionOptimal,
                                            xess_2d_t *pInputResolutionMin,
                                            xess_2d_t *pInputResolutionMax) {
    p_xess_pe_ctx_t *c = (p_xess_pe_ctx_t *)hContext;
    if (!c || !pOutputResolution || !pInputResolutionOptimal || !xess_ensure_bound(0)) {
        return XESS_RESULT_ERROR_INVALID_ARGUMENT;
    }
    p_xess_rpc_opt_res_in_t req;
    bs_wine_patron_zero(&req, sizeof(req));
    req.out_w   = pOutputResolution->x;
    req.out_h   = pOutputResolution->y;
    req.quality = qualitySettings;

    p_xess_rpc_opt_res_out_t rep;
    bs_wine_patron_zero(&rep, sizeof(rep));
    uint32_t out_len = 0u;
    if (bs_wine_patron_call(&g_client, P_XESS_RPC_OP_OPTIMAL_RES, &req, (uint32_t)sizeof(req),
                            &rep, (uint32_t)sizeof(rep), &out_len, 0u) != BS_WPB_OK ||
        out_len < (uint32_t)sizeof(rep)) {
        return XESS_RESULT_ERROR_INVALID_ARGUMENT;
    }
    pInputResolutionOptimal->x = rep.in_w;
    pInputResolutionOptimal->y = rep.in_h;
    if (pInputResolutionMin) {
        pInputResolutionMin->x = (rep.in_w > 64u) ? (rep.in_w / 2u) : rep.in_w;
        pInputResolutionMin->y = (rep.in_h > 64u) ? (rep.in_h / 2u) : rep.in_h;
    }
    if (pInputResolutionMax) {
        pInputResolutionMax->x = pOutputResolution->x;
        pInputResolutionMax->y = pOutputResolution->y;
    }
    return XESS_RESULT_SUCCESS;
}

xess_result_t xessGetInputResolution(void *hContext, const xess_2d_t *pOutputResolution,
                                     uint32_t qualitySettings, xess_2d_t *pInputResolution) {
    return xessGetOptimalInputResolution(hContext, pOutputResolution, qualitySettings,
                                         pInputResolution, NULL, NULL);
}

xess_result_t xessGetProperties(void *hContext, const xess_2d_t *pOutputResolution,
                                xess_properties_t *pBindingProperties) {
    (void)hContext; (void)pOutputResolution;
    if (!pBindingProperties) return XESS_RESULT_ERROR_INVALID_ARGUMENT;
    pBindingProperties->requiredDescriptorCount = 0u;
    pBindingProperties->tempBufferHeapSize      = 0ull;
    pBindingProperties->tempTextureHeapSize     = 0ull;
    return XESS_RESULT_SUCCESS;
}

xess_result_t xessSetJitterScale(void *hContext, float x, float y) {
    p_xess_pe_ctx_t *c = (p_xess_pe_ctx_t *)hContext;
    if (!c || !xess_ensure_bound(0)) return XESS_RESULT_ERROR_INVALID_ARGUMENT;
    p_xess_rpc_scales_t sc = { c->forge_handle, 0u, x, y };
    return (bs_wine_patron_call(&g_client, P_XESS_RPC_OP_SET_SCALES, &sc, (uint32_t)sizeof(sc),
                                NULL, 0u, NULL, 0u) == BS_WPB_OK)
               ? XESS_RESULT_SUCCESS : XESS_RESULT_ERROR_INVALID_ARGUMENT;
}

xess_result_t xessSetVelocityScale(void *hContext, float x, float y) {
    p_xess_pe_ctx_t *c = (p_xess_pe_ctx_t *)hContext;
    if (!c || !xess_ensure_bound(0)) return XESS_RESULT_ERROR_INVALID_ARGUMENT;
    p_xess_rpc_scales_t sc = { c->forge_handle, 1u, x, y };
    return (bs_wine_patron_call(&g_client, P_XESS_RPC_OP_SET_SCALES, &sc, (uint32_t)sizeof(sc),
                                NULL, 0u, NULL, 0u) == BS_WPB_OK)
               ? XESS_RESULT_SUCCESS : XESS_RESULT_ERROR_INVALID_ARGUMENT;
}

xess_result_t xessSetExposureMultiplier(void *hContext, float scale) {
    p_xess_pe_ctx_t *c = (p_xess_pe_ctx_t *)hContext;
    if (!c) return XESS_RESULT_ERROR_INVALID_ARGUMENT;
    c->exposure_mult = (scale > 0.0f) ? scale : 1.0f;
    return XESS_RESULT_SUCCESS;
}

xess_result_t xessSetMaxResponsiveMaskValue(void *hContext, float value) {
    (void)hContext; (void)value;
    return XESS_RESULT_SUCCESS;
}

xess_result_t xessSetLoggingCallback(void *hContext, uint32_t level, void *cb) {
    (void)hContext; (void)level; (void)cb;
    return XESS_RESULT_SUCCESS;
}

xess_result_t xessSetContextParameterF(void *hContext, uint32_t param, float value) {
    (void)hContext; (void)param; (void)value;
    return XESS_RESULT_SUCCESS;
}

xess_result_t xessVKBuildPipelines(void *hContext, xess_vk_nd_handle_t cache,
                                   uint32_t blocking, uint32_t initFlags) {
    (void)hContext; (void)cache; (void)blocking; (void)initFlags;
    return XESS_RESULT_SUCCESS;
}

xess_result_t xessVKInit(void *hContext, const xess_vk_init_params_t *pInitParams) {
    p_xess_pe_ctx_t *c = (p_xess_pe_ctx_t *)hContext;
    if (!c || !pInitParams || !xess_ensure_bound(0)) return XESS_RESULT_ERROR_INVALID_ARGUMENT;

    p_xess_rpc_init_sr_t d;
    bs_wine_patron_zero(&d, sizeof(d));
    d.ctx_handle      = c->forge_handle;
    d.output_w        = pInitParams->outputResolution.x;
    d.output_h        = pInitParams->outputResolution.y;
    d.quality_setting = pInitParams->qualitySetting;
    d.init_flags      = pInitParams->initFlags;
    return (bs_wine_patron_call(&g_client, P_XESS_RPC_OP_INIT_SR, &d, (uint32_t)sizeof(d),
                                NULL, 0u, NULL, 0u) == BS_WPB_OK)
               ? XESS_RESULT_SUCCESS : XESS_RESULT_ERROR_INVALID_ARGUMENT;
}

xess_result_t xessVKExecute(void *hContext, xess_vk_handle_t commandBuffer,
                            const xess_vk_execute_params_t *pExecParams) {
    p_xess_pe_ctx_t *c = (p_xess_pe_ctx_t *)hContext;
    if (!c || !commandBuffer || !pExecParams || !xess_ensure_bound(1)) {
        return XESS_RESULT_ERROR_INVALID_ARGUMENT;
    }

    p_xess_rpc_exec_t ed;
    bs_wine_patron_zero(&ed, sizeof(ed));
    ed.ctx_handle = c->forge_handle;
    ed.is_fg      = 0u;
    uint64_t col_h = pExecParams->colorTexture.image ? pExecParams->colorTexture.image
                                                     : pExecParams->colorTexture.imageView;
    uint64_t out_h = pExecParams->outputTexture.image ? pExecParams->outputTexture.image
                                                      : pExecParams->outputTexture.imageView;
    uint64_t dep_h = pExecParams->depthTexture.image ? pExecParams->depthTexture.image
                                                     : pExecParams->depthTexture.imageView;
    uint64_t vel_h = pExecParams->velocityTexture.image ? pExecParams->velocityTexture.image
                                                        : pExecParams->velocityTexture.imageView;

    g_client.p_vk_resolve_image(col_h, &ed.color_slot, &ed.color_gen);
    g_client.p_vk_resolve_image(out_h, &ed.output_slot, &ed.output_gen);
    if (dep_h) g_client.p_vk_resolve_image(dep_h, &ed.depth_slot, &ed.depth_gen);
    if (vel_h) g_client.p_vk_resolve_image(vel_h, &ed.motion_slot, &ed.motion_gen);

    ed.jitter_x       = pExecParams->jitterOffsetX;
    ed.jitter_y       = pExecParams->jitterOffsetY;
    ed.exposure_scale = (pExecParams->exposureScale > 0.0f)
                            ? (pExecParams->exposureScale * c->exposure_mult)
                            : c->exposure_mult;
    ed.reset_history  = pExecParams->resetHistory ? 1u : 0u;

    bs_core_fx_encode_t fxp;
    bs_wine_patron_zero(&fxp, sizeof(fxp));
    uint32_t out_len = 0u;
    if (bs_wine_patron_call(&g_client, P_XESS_RPC_OP_PREPARE_EXEC, &ed, (uint32_t)sizeof(ed),
                            &fxp, (uint32_t)sizeof(fxp), &out_len, 0u) != BS_WPB_OK ||
        out_len < (uint32_t)sizeof(fxp)) {
        return XESS_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return (g_client.p_vk_record_fx(commandBuffer, &fxp) == 0)
               ? XESS_RESULT_SUCCESS : XESS_RESULT_ERROR_UNKNOWN;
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
