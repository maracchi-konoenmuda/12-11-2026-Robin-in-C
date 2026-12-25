/* gpu_profile.h: Runtime GPU capability probing, mobile/WebView guardrails & adaptive quality tiers. */
#ifndef ROBIN_GPU_PROFILE_H
#define ROBIN_GPU_PROFILE_H

#include <ctype.h>
#include <stdint.h>
#include <string.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum RobinGpuTier {
    ROBIN_GPU_AUTO = 0, ROBIN_GPU_ULTRA = 1, ROBIN_GPU_HIGH = 2,
    ROBIN_GPU_MEDIUM = 3, ROBIN_GPU_LOW = 4, ROBIN_GPU_ECO = 5
} RobinGpuTier;

enum {
    ROBIN_HOST_MOBILE     = 1 << 0, /* Mobile/tablet touch host (catches masked GL_RENDERER) */
    ROBIN_HOST_LOW_SPEC   = 1 << 1, /* <=4 GB RAM, <=4 cores, Save-Data, or reduced motion */
    ROBIN_HOST_SEVERE_MEM = 1 << 2, /* <=3 GB RAM or post-WebGL-context-loss recovery */
    ROBIN_HOST_CN_WEBVIEW = 1 << 3, /* In-app WebView (WeChat/QQ/Bilibili/Douyin/Quark/UC/etc.) */
    ROBIN_HOST_SOFTWARE   = 1 << 4  /* Pre-probed software WebGL2 renderer (disables backbuffer MSAA) */
};

typedef struct RobinGpuCaps {
    char vendor[128], renderer[256];
    int max_samples, max_tex_size;
    int has_r11f_rt;    /* 32-bit GL_R11F_G11F_B10F HDR target (half VRAM/BW of RGBA16F) */
    int has_rgba16f_rt; /* 64-bit GL_RGBA16F HDR target */
    int has_aniso;
    float max_aniso;
    int is_mobile, is_budget_mobile, is_flagship_mobile, is_integrated, is_software;
    int host_flags;
} RobinGpuCaps;

typedef struct RobinGpuProfile {
    RobinGpuTier tier;
    int msaa_samples, use_hdr_f16, shadow_size, shadow_taps, film_radius_px;
    int draw_outline, draw_floor, use_fast_vb, use_direct_fb, shadow_interval;
    int max_tex_dim, target_fps, max_pixels;
    float max_dpr;
} RobinGpuProfile;

static inline int robin_stristr(const char *h, const char *n)
{
    if (!h || !n || !n[0]) return 0;
    size_t nl = strlen(n);
    int no_digit_after = 0;
    if (nl > 1 && n[nl - 1] == '$') { no_digit_after = 1; nl--; }
    for (; *h; h++) {
        size_t i = 0;
        while (i < nl && h[i] && tolower((unsigned char)h[i]) == tolower((unsigned char)n[i])) i++;
        if (i == nl && (!no_digit_after || !isdigit((unsigned char)h[i]))) return 1;
    }
    return 0;
}

static inline int robin_has_any(const char *s, const char *const *k)
{
    for (int i = 0; k[i]; i++) if (robin_stristr(s, k[i])) return 1;
    return 0;
}

static inline void robin_gpu_classify(RobinGpuCaps *c)
{
    static const char *const SW[]   = { "swiftshader", "llvmpipe", "software", "basic render", "softpipe", "lavapipe", NULL };
    static const char *const MOBR[] = { "adreno", "mali", "immortalis", "maleoon", "powervr", "img ",
                                        "apple a", "apple gpu", "xclipse", "tegra", "videocore", NULL };
    static const char *const MOBV[] = { "huawei", "hisilicon", "qualcomm", "arm", "imagination", "unisoc", "mediatek", NULL };
    static const char *const MOB_HI[] = {
        "apple m", "immortalis-g715", "immortalis-g720", "immortalis-g925",
        "mali-g715", "mali-g720",
        "adreno (tm) 740", "adreno (tm) 750", "adreno (tm) 8", "adreno 740", "adreno 750", "adreno 8",
        "maleoon 910", "maleoon 920", NULL
    };
    static const char *const MOB_LO[] = {
        "mali-t", "mali-4", "mali-g3", "mali-g5", "mali-g68", "mali-g71$", "mali-g72$", "mali-g76", "mali-g610",
        "adreno (tm) 3", "adreno (tm) 4", "adreno (tm) 5", "adreno 3", "adreno 4", "adreno 5",
        "adreno (tm) 61", "adreno (tm) 62", "adreno (tm) 630", "adreno (tm) 64", "adreno (tm) 710", "adreno (tm) 720",
        "adreno 61", "adreno 62", "adreno 630", "adreno 64", "adreno 710", "adreno 720",
        "powervr", "img ", "ge8", "bxm", "videocore", NULL
    };
    static const char *const IGPU[] = { "intel", "uhd", "iris", "vega", "radeon(tm) graphics", "radeon graphics",
                                        "780m", "680m", "890m", "760m", "660m", "880m", "apple m", NULL };
    c->is_software        = robin_has_any(c->renderer, SW);
    c->is_mobile          = robin_has_any(c->renderer, MOBR) || robin_has_any(c->vendor, MOBV) ||
                            ((c->host_flags & ROBIN_HOST_MOBILE) != 0);
    c->is_flagship_mobile = c->is_mobile && robin_has_any(c->renderer, MOB_HI);
    c->is_budget_mobile   = c->is_mobile && !c->is_flagship_mobile && robin_has_any(c->renderer, MOB_LO);
    c->is_integrated      = robin_has_any(c->renderer, IGPU) || robin_stristr(c->vendor, "intel");
}

static inline RobinGpuTier robin_gpu_auto_tier(const RobinGpuCaps *c)
{
    static const char *const FAST[] = { "apple m", "iris", "arc", "780m", "680m", "890m", "760m", "880m", NULL };
    static const char *const DGPU[] = { "nvidia", "geforce", "rtx", "gtx", "quadro", "radeon rx", "radeon pro",
                                        "firepro", "arc(tm) a", "arc(tm) b", "arc a", "arc b", NULL };
    int hdr = c->has_r11f_rt || c->has_rgba16f_rt;
    if (c->is_software || (c->host_flags & ROBIN_HOST_SEVERE_MEM)) return ROBIN_GPU_ECO;
    if (c->is_mobile) {
        if (c->is_budget_mobile || (c->host_flags & ROBIN_HOST_LOW_SPEC) ||
            c->max_tex_size < 4096 || c->max_samples < 4)
            return ROBIN_GPU_ECO;
        if (c->is_flagship_mobile && hdr && !(c->host_flags & ROBIN_HOST_CN_WEBVIEW))
            return ROBIN_GPU_MEDIUM;
        return ROBIN_GPU_LOW;
    }
    if (c->host_flags & ROBIN_HOST_LOW_SPEC) return ROBIN_GPU_LOW;
    if (robin_has_any(c->renderer, DGPU))
        return (hdr && c->max_samples >= 4 && c->max_tex_size >= 4096) ? ROBIN_GPU_ULTRA : ROBIN_GPU_HIGH;
    if (c->is_integrated)
        return robin_has_any(c->renderer, FAST) ? ROBIN_GPU_HIGH : ROBIN_GPU_MEDIUM;
    return ROBIN_GPU_MEDIUM;
}

static inline RobinGpuProfile robin_gpu_build_profile(const RobinGpuCaps *c, RobinGpuTier req)
{
    /* tier, msaa, hdr, shadow, taps, film, outl, floor, fast_vb, direct_fb, sh_int, max_tex, fps, max_px, dpr */
    static const RobinGpuProfile TIER_PRESETS[6] = {
        { ROBIN_GPU_AUTO,   0, 0,  512,  4, 0, 1, 1, 1, 1, 2, 1024, 60,  850000, 1.0f },
        { ROBIN_GPU_ULTRA,  8, 1, 4096, 16, 2, 1, 1, 0, 0, 1, 4096,  0,       0, 2.0f },
        { ROBIN_GPU_HIGH,   4, 1, 2048, 16, 1, 1, 1, 0, 0, 1, 4096,  0,       0, 2.0f },
        { ROBIN_GPU_MEDIUM, 2, 1, 1024,  8, 1, 1, 1, 1, 0, 1, 2048,  0, 2200000, 1.5f },
        { ROBIN_GPU_LOW,    0, 0,  512,  4, 0, 1, 1, 1, 1, 2, 1024, 60,  850000, 1.0f },
        { ROBIN_GPU_ECO,    0, 0,    0,  0, 0, 1, 1, 1, 1, 0, 1024, 60,  520000, 1.0f }
    };
    RobinGpuTier t = (req == ROBIN_GPU_AUTO) ? robin_gpu_auto_tier(c) : req;
    if (t < ROBIN_GPU_ULTRA || t > ROBIN_GPU_ECO) t = ROBIN_GPU_ECO;
    RobinGpuProfile p = TIER_PRESETS[t];

    if (c->is_mobile) {
        if (p.target_fps == 0 || p.target_fps > 60) p.target_fps = 60;
        if (t == ROBIN_GPU_MEDIUM) {
            /* Mobile TBDR: direct-to-backbuffer avoids offscreen MSAA/resolve tile DRAM flushes */
            p.msaa_samples = 0;
            p.use_hdr_f16 = 0;
            p.film_radius_px = 0;
            p.use_direct_fb = 1;
            p.shadow_interval = 2;
            p.max_dpr = 1.35f;
            p.max_pixels = 1300000;
        } else if (t <= ROBIN_GPU_HIGH) {
            if (p.msaa_samples > 4) p.msaa_samples = 4;
            p.max_pixels = (t == ROBIN_GPU_ULTRA) ? 2400000 : 1800000;
            p.max_tex_dim = (c->host_flags & (ROBIN_HOST_LOW_SPEC | ROBIN_HOST_SEVERE_MEM | ROBIN_HOST_CN_WEBVIEW)) ? 1024 : 2048;
            if (p.shadow_size > 2048) p.shadow_size = 2048;
        }
    }
    if (c->host_flags & (ROBIN_HOST_LOW_SPEC | ROBIN_HOST_CN_WEBVIEW)) {
        if (p.max_tex_dim > 1024 && c->is_mobile) p.max_tex_dim = 1024;
    }
    if (c->is_software && t >= ROBIN_GPU_LOW) {
        /* CPU-only software WebGL (SwiftShader/llvmpipe): cap initial pixel count so 60 FPS is reachable immediately */
        if (p.max_pixels == 0 || p.max_pixels > 260000) p.max_pixels = 260000;
        if (p.max_tex_dim > 512) p.max_tex_dim = 512;
    }
    if (c->host_flags & ROBIN_HOST_SEVERE_MEM) {
        if (p.max_tex_dim > 512) p.max_tex_dim = 512;
        p.msaa_samples = 0;
        p.use_hdr_f16 = 0;
        p.film_radius_px = 0;
    }
    if (t == ROBIN_GPU_ULTRA && c->max_samples < 8) p.msaa_samples = 4;
    if (!c->has_r11f_rt && !c->has_rgba16f_rt) p.use_hdr_f16 = 0;
    if (p.msaa_samples > c->max_samples) p.msaa_samples = c->max_samples;
    if (p.msaa_samples == 1) p.msaa_samples = 0;
    /* Any single-sample LDR non-filtered profile renders directly to backbuffer (zero resolve pass!) */
    p.use_direct_fb = (p.msaa_samples < 2 && !p.use_hdr_f16 && p.film_radius_px <= 0) ? 1 : 0;
    if (p.max_tex_dim > c->max_tex_size) p.max_tex_dim = c->max_tex_size;
    if (p.shadow_size > 0) {
        if (p.shadow_size > c->max_tex_size) p.shadow_size = c->max_tex_size;
        if (p.shadow_size < 256) p.shadow_size = 256;
    } else {
        p.shadow_size = 0;
        p.shadow_taps = 0;
        p.shadow_interval = 0;
    }
    return p;
}

static inline const char *robin_gpu_tier_name(RobinGpuTier t)
{
    static const char *const N[6] = { "Auto", "Ultra", "High", "Medium", "Low", "Eco" };
    return (t >= ROBIN_GPU_AUTO && t <= ROBIN_GPU_ECO) ? N[t] : "Auto";
}

#ifdef __cplusplus
}
#endif
#endif /* ROBIN_GPU_PROFILE_H */
