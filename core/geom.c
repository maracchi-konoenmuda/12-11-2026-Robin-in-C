/* geom.c: portable pure-C11 CPU geometry, material/slot packing, FrameCB/shadow math, orbit camera. */
#include <stdarg.h>
#include <stdio.h>
#ifdef __wasm_simd128__
#include <wasm_simd128.h>
#endif
#include "geom.h"
#include "rmath.h"

#define MAX_TEX 64
#define MAX_MAT 16
#define MAX_SLOT 32
#define EE_SHADOW_MAP_MAX_RES 8192.0f
#define EE_SUN_MAX_RES 0.001f
#define ORBIT_FILL 0.9
#define ORBIT_FACE_HALF 0.16
#define ORBIT_PITCH_MAX 1.4835298641951802

static void set_err(char *err, size_t n, const char *fmt, ...) {
    if (!err || !n) return;
    va_list ap; va_start(ap, fmt); vsnprintf(err, n, fmt, ap); va_end(ap);
}

static const void *attr_data(const BodyPack *pk, int m, const char *nm, uint32_t dom, uint32_t ty, uint32_t c) {
    const BodyAttr *a = body_find_attr(pk, m, nm);
    return (a && a->domain == dom && a->type == ty && a->comps == c) ? (const void *)(pk->attr_data + a->offset) : NULL;
}

static const BodyParam *param_find(const BodyPack *pk, uint32_t mi, const char *nm) {
    const BodyMaterial *m = &pk->materials[mi];
    for (uint32_t i = 0; i < m->n_params; i++) {
        const BodyParam *p = &pk->params[m->param0 + i];
        if (strcmp(body_str(pk, p->name), nm) == 0) return p;
    }
    return NULL;
}

static float pf(const BodyPack *pk, uint32_t mi, const char *nm, float def) {
    const BodyParam *p = param_find(pk, mi, nm);
    return p ? p->v[0] : def;
}

static void pc(const BodyPack *pk, uint32_t mi, const char *nm, const float def[4], float out[4]) {
    const BodyParam *p = param_find(pk, mi, nm);
    memcpy(out, p ? p->v : def, 4 * sizeof(float));
}

static int mat_tex(const BodyPack *pk, uint32_t mi, const char *prop) {
    const BodyMaterial *m = &pk->materials[mi];
    for (uint32_t i = 0; i < m->n_tex; i++) {
        const BodyMatTex *t = &pk->mat_tex[m->tex0 + i];
        if (strcmp(body_str(pk, t->prop), prop) == 0) return t->texture;
    }
    return -1;
}

static const char *zname(char buf[64], const char *base, int z) {
    if (z == 0) snprintf(buf, 64, "%s", base);
    else snprintf(buf, 64, "%s%d", base, z + 1);
    return buf;
}

/* ------------------------------------------------------------------------------------------ */
/* Geometry & matrix helpers */

static void m_inv_affine(float out[16], const float m[16]) {
    float a = m[0], b = m[4], c = m[8], d = m[1], e = m[5], f = m[9], g = m[2], h = m[6], i = m[10];
    float A = e*i - f*h, B = -(d*i - f*g), C = d*h - e*g;
    float det = a*A + b*B + c*C, r = det != 0.0f ? 1.0f / det : 0.0f;
    float inv[9] = { A*r, B*r, C*r, -(b*i-c*h)*r, (a*i-c*g)*r, -(a*h-b*g)*r, (b*f-c*e)*r, -(a*f-c*d)*r, (a*e-b*d)*r };
    memset(out, 0, 16 * sizeof(float));
    out[15] = 1.0f;
    for (int rr = 0; rr < 3; rr++) {
        for (int cc = 0; cc < 3; cc++) out[cc*4 + rr] = inv[cc*3 + rr];
        out[12 + rr] = -(out[rr]*m[12] + out[4 + rr]*m[13] + out[8 + rr]*m[14]);
    }
}

static inline float acos_approx(float x) {
    float f = fabsf(x), om = (f < 1.0f) ? (1.0f - f) : 0.0f;
    float m = 1.0f - om;
    float a = sqrtf(om) * (1.5707963267f + m * (-0.213300989f + m * (0.077980478f + m * -0.02164095f)));
    return x < 0.0f ? (float)M_PI - a : a;
}

#ifdef __wasm_simd128__
/* 4-wide SIMD128 simultaneous arccos polynomial: evaluates 4 corner angles in 1 vector sqrt + 3 FMAs */
static inline v128_t acos_approx_x4(v128_t x) {
    v128_t one = wasm_f32x4_splat(1.0f), zero = wasm_f32x4_splat(0.0f);
    v128_t f = wasm_f32x4_abs(x);
    v128_t m = wasm_f32x4_pmin(f, one);
    v128_t s = wasm_f32x4_sqrt(wasm_f32x4_pmax(wasm_f32x4_sub(one, m), zero));
    v128_t p = wasm_f32x4_add(wasm_f32x4_splat(0.077980478f), wasm_f32x4_mul(m, wasm_f32x4_splat(-0.02164095f)));
    p = wasm_f32x4_add(wasm_f32x4_splat(-0.213300989f), wasm_f32x4_mul(m, p));
    p = wasm_f32x4_add(wasm_f32x4_splat(1.5707963267f), wasm_f32x4_mul(m, p));
    v128_t a = wasm_f32x4_mul(s, p);
    v128_t neg = wasm_f32x4_lt(x, zero);
    return wasm_v128_bitselect(wasm_f32x4_sub(wasm_f32x4_splat((float)M_PI), a), a, neg);
}
#endif

static void pos_aabb(const float *P, uint32_t n, float lo[3], float hi[3]) {
    lo[0] = lo[1] = lo[2] = 1e30f; hi[0] = hi[1] = hi[2] = -1e30f;
    for (uint32_t q = 0; q < n; q++)
        for (int k = 0; k < 3; k++) { float x = P[3*q + k]; if (x < lo[k]) lo[k] = x; if (x > hi[k]) hi[k] = x; }
}

/* ------------------------------------------------------------------------------------------ */
/* Frame geometry */

static void geom_free(Geom *g) {
    free(g->poly_off); free(g->poly_pt); free(g->poly_vt);
    free(g->onb); free(g->ref); free(g->pt_rigid_bone); free(g->poly_rigid);
    free(g->oc); free(g->rest_fc); free(g->rest_rig); free(g->rest_tan_w);
    free(g->pc_off); free(g->pc_c); free(g->pv_off); free(g->pv_v); free(g->cw); free(g->vf);
    memset(g, 0, sizeof *g);
}

/* Direct cache-local polygon corner-angle scatter into g->vf[3 * n_points].
 * Uses Cauchy-Schwarz unnormalized dot products + bit-level r_rsqrtf (zero sqrtf / zero fdiv),
 * and skips polygons whose entire vertex neighborhood is SO(3)-rigidly bound to one bone. */
static void geom_accum_vf(Geom *g, const float *P, const uint8_t *bone_rigid) {
    float edge[64 * 3];
    float *vf = g->vf;
    memset(vf, 0, (size_t)g->n_points * 3 * sizeof(float));
    for (uint32_t p = 0; p < g->n_polys; p++) {
        uint32_t o = g->poly_off[p], n = g->poly_off[p + 1] - o;
        const uint32_t *pt = g->poly_pt + o;
        if (bone_rigid && g->poly_rigid && g->poly_rigid[p]) {
            int b = g->pt_rigid_bone[pt[0]];
            if (b >= 0 && bone_rigid[b]) continue;
        }
        float fn[3];
        if (n == 3) {
            uint32_t p0 = pt[0], p1 = pt[1], p2 = pt[2];
            const float *a = P + 3*p0, *b = P + 3*p1, *c = P + 3*p2;
            float e0[3] = {b[0]-a[0], b[1]-a[1], b[2]-a[2]};
            float e1[3] = {c[0]-b[0], c[1]-b[1], c[2]-b[2]};
            float e2[3] = {a[0]-c[0], a[1]-c[1], a[2]-c[2]};
            v3f_cross(fn, e0, e1);
            float fn2 = v3f_dot(fn, fn);
            float l0 = v3f_dot(e0, e0), l1 = v3f_dot(e1, e1), l2 = v3f_dot(e2, e2);
            float p20 = l2 * l0, p01 = l0 * l1;
#ifdef __wasm_simd128__
            v128_t sq = wasm_f32x4_sqrt(wasm_f32x4_make(
                fn2 > 1e-35f ? fn2 : 1.0f, p20 > 1e-35f ? p20 : 1.0f, p01 > 1e-35f ? p01 : 1.0f, 1.0f));
            v128_t rcp = wasm_f32x4_div(wasm_f32x4_splat(1.0f), sq);
            if (fn2 > 1e-35f) {
                float inv = wasm_f32x4_extract_lane(rcp, 0);
                fn[0] *= inv; fn[1] *= inv; fn[2] *= inv;
            } else { fn[0] = fn[1] = 0.0f; fn[2] = 1.0f; }
            float c0 = p20 > 1e-35f ? -v3f_dot(e2, e0) * wasm_f32x4_extract_lane(rcp, 1) : 1.0f;
            float c1 = p01 > 1e-35f ? -v3f_dot(e0, e1) * wasm_f32x4_extract_lane(rcp, 2) : 1.0f;
            v128_t ang = acos_approx_x4(wasm_f32x4_make(c0, c1, 1.0f, 1.0f));
            float f0 = wasm_f32x4_extract_lane(ang, 0), f1 = wasm_f32x4_extract_lane(ang, 1);
#else
            if (fn2 > 1e-35f) { float inv = 1.0f / sqrtf(fn2); fn[0] *= inv; fn[1] *= inv; fn[2] *= inv; }
            else { fn[0] = fn[1] = 0.0f; fn[2] = 1.0f; }
            float c0 = p20 > 1e-35f ? -v3f_dot(e2, e0) / sqrtf(p20) : 1.0f;
            float c1 = p01 > 1e-35f ? -v3f_dot(e0, e1) / sqrtf(p01) : 1.0f;
            float f0 = acos_approx(c0), f1 = acos_approx(c1);
#endif
            float f2 = (float)M_PI - f0 - f1;
            if (f2 < 0.0f) f2 = 0.0f;
            vf[3*p0] += fn[0]*f0; vf[3*p0+1] += fn[1]*f0; vf[3*p0+2] += fn[2]*f0;
            vf[3*p1] += fn[0]*f1; vf[3*p1+1] += fn[1]*f1; vf[3*p1+2] += fn[2]*f1;
            vf[3*p2] += fn[0]*f2; vf[3*p2+1] += fn[1]*f2; vf[3*p2+2] += fn[2]*f2;
            continue;
        } else if (n == 4) {
            uint32_t p0 = pt[0], p1 = pt[1], p2 = pt[2], p3 = pt[3];
            const float *a = P + 3*p0, *b = P + 3*p1, *c = P + 3*p2, *e = P + 3*p3;
            float d1[3] = {a[0]-c[0], a[1]-c[1], a[2]-c[2]}, d2[3] = {b[0]-e[0], b[1]-e[1], b[2]-e[2]};
            v3f_cross(fn, d1, d2);
            float fn2 = v3f_dot(fn, fn);
            if (fn2 > 1e-35f) { float inv = 1.0f / sqrtf(fn2); fn[0] *= inv; fn[1] *= inv; fn[2] *= inv; }
            else { fn[0] = fn[1] = 0.0f; fn[2] = 1.0f; }
            float e0[3] = {b[0]-a[0], b[1]-a[1], b[2]-a[2]};
            float e1[3] = {c[0]-b[0], c[1]-b[1], c[2]-b[2]};
            float e2[3] = {e[0]-c[0], e[1]-c[1], e[2]-c[2]};
            float e3[3] = {a[0]-e[0], a[1]-e[1], a[2]-e[2]};
            float q0 = v3f_dot(e0, e0), q1 = v3f_dot(e1, e1), q2 = v3f_dot(e2, e2), q3 = v3f_dot(e3, e3);
#ifdef __wasm_simd128__
            v128_t qv = wasm_f32x4_make(q0, q1, q2, q3);
            v128_t valid = wasm_f32x4_gt(qv, wasm_f32x4_splat(1e-35f));
            v128_t safe_q = wasm_v128_bitselect(qv, wasm_f32x4_splat(1.0f), valid);
            v128_t iv = wasm_v128_and(wasm_f32x4_div(wasm_f32x4_splat(1.0f), wasm_f32x4_sqrt(safe_q)), valid);
            v128_t iv_prev = wasm_i32x4_shuffle(iv, iv, 3, 0, 1, 2);
            v128_t dots = wasm_f32x4_make(-v3f_dot(e3, e0), -v3f_dot(e0, e1), -v3f_dot(e1, e2), -v3f_dot(e2, e3));
            v128_t ang = acos_approx_x4(wasm_f32x4_mul(dots, wasm_f32x4_mul(iv_prev, iv)));
            float f0 = wasm_f32x4_extract_lane(ang, 0), f1 = wasm_f32x4_extract_lane(ang, 1);
            float f2 = wasm_f32x4_extract_lane(ang, 2), f3 = wasm_f32x4_extract_lane(ang, 3);
#else
            float i0 = q0 > 1e-35f ? 1.0f / sqrtf(q0) : 0.0f, i1 = q1 > 1e-35f ? 1.0f / sqrtf(q1) : 0.0f;
            float i2 = q2 > 1e-35f ? 1.0f / sqrtf(q2) : 0.0f, i3 = q3 > 1e-35f ? 1.0f / sqrtf(q3) : 0.0f;
            float f0 = acos_approx(-v3f_dot(e3, e0) * (i3 * i0));
            float f1 = acos_approx(-v3f_dot(e0, e1) * (i0 * i1));
            float f2 = acos_approx(-v3f_dot(e1, e2) * (i1 * i2));
            float f3 = acos_approx(-v3f_dot(e2, e3) * (i2 * i3));
#endif
            vf[3*p0] += fn[0]*f0; vf[3*p0+1] += fn[1]*f0; vf[3*p0+2] += fn[2]*f0;
            vf[3*p1] += fn[0]*f1; vf[3*p1+1] += fn[1]*f1; vf[3*p1+2] += fn[2]*f1;
            vf[3*p2] += fn[0]*f2; vf[3*p2+1] += fn[1]*f2; vf[3*p2+2] += fn[2]*f2;
            vf[3*p3] += fn[0]*f3; vf[3*p3+1] += fn[1]*f3; vf[3*p3+2] += fn[2]*f3;
            continue;
        } else {
            fn[0] = fn[1] = fn[2] = 0.0f;
            const float *vp = P + 3*pt[n - 1];
            for (uint32_t i = 0; i < n; i++) {
                const float *vc = P + 3*pt[i];
                fn[0] += (vp[1]-vc[1])*(vp[2]+vc[2]); fn[1] += (vp[2]-vc[2])*(vp[0]+vc[0]); fn[2] += (vp[0]-vc[0])*(vp[1]+vc[1]);
                vp = vc;
            }
            v3f_norm(fn);
        }
        if (fn[0] == 0.0f && fn[1] == 0.0f && fn[2] == 0.0f) fn[2] = 1.0f;
        if (n > 64) n = 64;
        for (uint32_t i = 0; i < n; i++) {
            const float *a = P + 3*pt[i], *b = P + 3*pt[(i + 1) % n];
            float *e = edge + 3*i;
            e[0] = b[0] - a[0]; e[1] = b[1] - a[1]; e[2] = b[2] - a[2];
            v3f_norm(e);
        }
        for (uint32_t i = 0; i < n; i++) {
            const float *en = edge + 3*i, *ep = edge + 3*((i + n - 1) % n);
            float f = acos_approx(-v3f_dot(ep, en));
            uint32_t qi = pt[i];
            vf[3*qi] += fn[0]*f; vf[3*qi+1] += fn[1]*f; vf[3*qi+2] += fn[2]*f;
        }
    }
}

static inline void geom_norm_vf(const Geom *g, const float *P, uint32_t q, float v[3]) {
    const float *s = g->vf + 3 * (size_t)q;
    float tmp[3] = { s[0], s[1], s[2] };
    if (v3f_norm(tmp) <= 1e-35f) { memcpy(tmp, P + 3*q, 12); v3f_norm(tmp); }
    memcpy(v, tmp, 12);
}

static inline void v3f_renorm_near1(float v[3]) {
    float s = v[0]*v[0] + v[1]*v[1] + v[2]*v[2];
    if (fabsf(s - 1.0f) < 0.02f) {
        float inv = 1.5f - 0.5f * s;
        v[0] *= inv; v[1] *= inv; v[2] *= inv;
    } else {
        v3f_norm(v);
    }
}

static inline void frame_edge(const float *P, const float *N, uint32_t q, int32_t nb, float *E) {
    if (nb < 0) { E[0] = E[1] = E[2] = 0.0f; return; }
    float e[3] = { P[3*nb] - P[3*q], P[3*nb + 1] - P[3*q + 1], P[3*nb + 2] - P[3*q + 2] };
    float k = v3f_dot(e, N);
    E[0] = e[0] - N[0]*k; E[1] = e[1] - N[1]*k; E[2] = e[2] - N[2]*k;
    v3f_norm(E);
}

static int read_look_side(const BodyPack *pk, float *rest_tan, const uint8_t *buf, size_t len, char *err, size_t errlen) {
    uint8_t hdr[64]; FILE *f = NULL; char path[600];
    const char *label = "look.side (memory)";
    size_t tan_bytes = (size_t)pk->n_verts * 4 * sizeof(float);
    size_t need = 64 + tan_bytes + (size_t)pk->n_points * 3 * sizeof(float);
    if (buf) {
        if (len < 64) { set_err(err, errlen, "%s is short", label); return -1; }
        memcpy(hdr, buf, 64);
    } else {
        snprintf(path, sizeof path, "%s/look.side", pk->dir); label = path;
        if (!(f = fopen(path, "rb"))) { set_err(err, errlen, "cannot open %s", path); return -1; }
        if (fread(hdr, 1, 64, f) != 64) { fclose(f); set_err(err, errlen, "%s is short", path); return -1; }
    }
    uint32_t ver = 0, nv = 0, np = 0, nm = 0;
    memcpy(&ver, hdr+8, 4); memcpy(&nv, hdr+12, 4); memcpy(&np, hdr+16, 4); memcpy(&nm, hdr+20, 4);
    if (memcmp(hdr, "ROBINLK\0", 8) != 0 || ver != 1 || nv != pk->n_verts || np != pk->n_points || nm != pk->n_meshes ||
        memcmp(hdr + 24, pk->header->sha256, 32) != 0) {
        if (f) fclose(f);
        set_err(err, errlen, "%s does not match pack", label);
        return -1;
    }
    if (buf) {
        if (len < need) { set_err(err, errlen, "%s is short", label); return -1; }
        memcpy(rest_tan, buf + 64, tan_bytes);
    } else {
        int ok = fread(rest_tan, 1, tan_bytes, f) == tan_bytes && fseek(f, 0, SEEK_END) == 0;
        long fsz = ok ? ftell(f) : -1L;
        fclose(f);
        if (!ok || fsz < 0 || (size_t)fsz < need) { set_err(err, errlen, "%s is short", path); return -1; }
    }
    return 0;
}

static int geom_init(Geom *g, const BodyPack *pk, const uint8_t *buf, size_t len, char *err, size_t errlen) {
    memset(g, 0, sizeof *g);
    g->n_points = pk->n_points; g->n_verts = pk->n_verts;
    size_t np = g->n_points, nv = g->n_verts;

    uint32_t *vt_gp = malloc(nv * sizeof(uint32_t));
    float *rest_cn = calloc(nv * 3, sizeof(float)), *rest_tan = calloc(nv * 4, sizeof(float));
    float *rest_vf = malloc(np * 3 * sizeof(float)), *tmp_e = malloc(np * 3 * sizeof(float));

    g->poly_off = malloc((pk->n_tris + 1) * sizeof(uint32_t));
    g->poly_pt  = malloc((size_t)pk->n_tris * 3 * sizeof(uint32_t));
    g->poly_vt  = malloc((size_t)pk->n_tris * 3 * sizeof(uint32_t));
    g->onb = malloc(np * sizeof(int32_t)); g->ref = malloc(np * sizeof(int32_t));
    g->oc = calloc(np * 3, sizeof(float));
    g->rest_fc = malloc(nv * 6 * sizeof(float)); g->rest_tan_w = malloc(nv * sizeof(int8_t));

    if (!vt_gp || !rest_cn || !rest_tan || !rest_vf || !tmp_e || !g->poly_off || !g->poly_pt ||
        !g->poly_vt || !g->onb || !g->ref || !g->oc || !g->rest_fc || !g->rest_tan_w) {
        set_err(err, errlen, "out of memory"); goto fail;
    }
    for (size_t q = 0; q < np; q++) g->onb[q] = g->ref[q] = -1;

    uint32_t npoly = 0, ncorner = 0; g->poly_off[0] = 0;
    for (uint32_t m = 0; m < pk->n_meshes; m++) {
        const BodyMesh *me = &pk->meshes[m];
        for (uint32_t v = 0; v < me->n_verts; v++) vt_gp[me->vert0 + v] = me->point0 + pk->vt_point[me->vert0 + v];
        const float *nrm = attr_data(pk, (int)m, "normal", BODY_DOMAIN_VERTEX, BODY_TYPE_F32, 3);
        if (!nrm) { set_err(err, errlen, "mesh %u has no corner normals", m); goto fail; }
        memcpy(rest_cn + 3 * (size_t)me->vert0, nrm, (size_t)me->n_verts * 3 * sizeof(float));
        const int32_t *onb = attr_data(pk, (int)m, "u_onb", BODY_DOMAIN_POINT, BODY_TYPE_I32, 1);
        const float *oc = attr_data(pk, (int)m, "u_oc", BODY_DOMAIN_POINT, BODY_TYPE_F32, 3);
        if (onb && oc) for (uint32_t q = 0; q < me->n_points; q++) {
            int32_t o = onb[q];
            g->onb[me->point0 + q] = (o >= 0 && (uint32_t)o < me->n_points) ? (int32_t)(me->point0 + o) : -1;
            memcpy(g->oc + 3 * (size_t)(me->point0 + q), oc + 3 * (size_t)q, 12);
        }
        const uint32_t *bf = attr_data(pk, (int)m, "blender_face", BODY_DOMAIN_TRI, BODY_TYPE_U32, 1);
        const uint32_t *T = pk->tris + 3 * (size_t)me->tri0;
        for (uint32_t t = 0; t < me->n_tris; ) {
            uint32_t t1 = t + 1;
            if (bf) while (t1 < me->n_tris && bf[t1] == bf[t]) t1++;
            uint32_t k = t1 - t, nloop = k + 2, ea[96], eb[96], ne = 0, loop[64];
            int ok = k <= 32;
            for (uint32_t i = t; ok && i < t1; i++)
                for (int j = 0; j < 3; j++) { ea[ne] = T[3*i + j]; eb[ne++] = T[3*i + (j + 1) % 3]; }
            if (ok) {
                uint32_t ba[96], bb[96], nb = 0;
                for (uint32_t i = 0; i < ne; i++) {
                    int inner = 0;
                    for (uint32_t j = 0; j < ne && !inner; j++) inner = ea[j] == eb[i] && eb[j] == ea[i];
                    if (!inner) { ba[nb] = ea[i]; bb[nb++] = eb[i]; }
                }
                ok = nb == nloop;
                uint32_t cur = nb ? ba[0] : 0;
                for (uint32_t s = 0; ok && s < nloop; s++) {
                    loop[s] = cur; uint32_t j = 0;
                    while (j < nb && ba[j] != cur) j++;
                    if (j == nb) { ok = 0; break; }
                    cur = bb[j];
                }
                ok = ok && cur == ba[0];
            }
            if (ok) {
                for (uint32_t s = 0; s < nloop; s++) {
                    g->poly_vt[ncorner] = me->vert0 + loop[s];
                    g->poly_pt[ncorner++] = me->point0 + pk->vt_point[me->vert0 + loop[s]];
                }
                g->poly_off[++npoly] = ncorner;
            } else {
                for (uint32_t i = t; i < t1; i++) {
                    for (int j = 0; j < 3; j++) {
                        g->poly_vt[ncorner] = me->vert0 + T[3*i + j];
                        g->poly_pt[ncorner++] = me->point0 + pk->vt_point[me->vert0 + T[3*i + j]];
                    }
                    g->poly_off[++npoly] = ncorner;
                }
            }
            t = t1;
        }
    }
    g->n_polys = npoly; g->n_corners = ncorner;
    g->vf = calloc(np * 3 + 1, sizeof(float));
    g->pc_off = calloc(np + 1, sizeof(uint32_t)); g->pc_c = malloc(((size_t)ncorner + 1) * sizeof(uint32_t));
    g->pv_off = calloc(np + 1, sizeof(uint32_t)); g->pv_v = malloc((nv + 1) * sizeof(uint32_t));
    g->pt_rigid_bone = malloc((np + 1) * sizeof(int32_t));
    g->poly_rigid = calloc((size_t)npoly + 1, 1);
    g->rest_rig = calloc(nv * 9 + 1, sizeof(float));
    uint32_t *fill = malloc((np + 1) * sizeof(uint32_t));
    if (!g->vf || !g->pc_off || !g->pc_c || !g->pv_off || !g->pv_v ||
        !g->pt_rigid_bone || !g->poly_rigid || !g->rest_rig || !fill) {
        free(fill); set_err(err, errlen, "out of memory"); goto fail;
    }
    for (size_t q = 0; q < np; q++) g->pt_rigid_bone[q] = -1;
    for (uint32_t c = 0; c < ncorner; c++) g->pc_off[g->poly_pt[c] + 1]++;
    for (size_t v = 0; v < nv; v++) g->pv_off[vt_gp[v] + 1]++;
    for (size_t q = 0; q < np; q++) { g->pc_off[q + 1] += g->pc_off[q]; g->pv_off[q + 1] += g->pv_off[q]; }
    memcpy(fill, g->pc_off, np * sizeof(uint32_t));
    for (uint32_t c = 0; c < ncorner; c++) g->pc_c[fill[g->poly_pt[c]]++] = c;
    memcpy(fill, g->pv_off, np * sizeof(uint32_t));
    for (size_t v = 0; v < nv; v++) g->pv_v[fill[vt_gp[v]]++] = (uint32_t)v;
    free(fill);

    if (read_look_side(pk, rest_tan, buf, len, err, errlen) != 0) goto fail;
    const float *P = pk->pt_pos;
    geom_accum_vf(g, P, NULL);
    for (uint32_t q = 0; q < g->n_points; q++) geom_norm_vf(g, P, q, rest_vf + 3*q);

    float *best = tmp_e;
    for (size_t q = 0; q < np; q++) best[q] = -1.0f;
    for (uint32_t p = 0; p < g->n_polys; p++) {
        uint32_t o = g->poly_off[p], n = g->poly_off[p + 1] - o;
        for (uint32_t i = 0; i < n; i++) {
            uint32_t q = g->poly_pt[o + i], nbs[2] = { g->poly_pt[o + (i + 1) % n], g->poly_pt[o + (i + n - 1) % n] };
            for (int j = 0; j < 2; j++) {
                uint32_t b = nbs[j];
                if (b == q) continue;
                float e[3] = { P[3*b]-P[3*q], P[3*b+1]-P[3*q+1], P[3*b+2]-P[3*q+2] }, l = sqrtf(v3f_dot(e, e));
                if (l <= 0.0f) continue;
                float k = v3f_dot(e, rest_vf + 3*q) / l, side = 1.0f - k*k;
                if (side > best[q]) { best[q] = side; g->ref[q] = (int32_t)b; }
            }
        }
    }
    for (size_t q = 0; q < np; q++) frame_edge(P, rest_vf + 3*q, (uint32_t)q, g->ref[q], tmp_e + 3*q);
    for (uint32_t v = 0; v < g->n_verts; v++) {
        uint32_t q = vt_gp[v];
        const float *N = rest_vf + 3*q, *E = tmp_e + 3*q, *c = rest_cn + 3*v, *t = rest_tan + 4*v;
        float B[3], *k = g->rest_fc + 6 * (size_t)v;
        v3f_cross(B, N, E);
        k[0] = v3f_dot(c, N); k[1] = v3f_dot(c, E); k[2] = v3f_dot(c, B);
        k[3] = v3f_dot(t, N); k[4] = v3f_dot(t, E); k[5] = v3f_dot(t, B);
        if (v3f_dot(E, E) > 0.5f) {
            v3f_norm(k);
            float kd = v3f_dot(k + 3, k);
            k[3] -= k[0]*kd; k[4] -= k[1]*kd; k[5] -= k[2]*kd;
            v3f_norm(k + 3);
        }
        g->rest_tan_w[v] = (t[3] > 0.0f) ? 1 : (t[3] < 0.0f ? -1 : 0);
    }

    /* Precompute exact SO(3) rigid 1-ring invariance map + rest (cn, tan, sdir) frames */
    int32_t *sb = malloc((np + 1) * sizeof(int32_t));
    uint8_t *hd = calloc(np + 1, 1);
    if (sb && hd) {
        uint32_t K = pk->max_infl;
        for (uint32_t s = 0; s < pk->n_shapes; s++) {
            uint32_t p0 = pk->meshes[pk->shapes[s].mesh].point0;
            const BodyDelta *dl = pk->deltas + pk->shapes[s].delta0;
            for (uint32_t i = 0; i < pk->shapes[s].n_delta; i++) hd[p0 + dl[i].point] = 1;
        }
        for (size_t q = 0; q < np; q++) {
            sb[q] = -1;
            if (hd[q]) continue;
            const uint16_t *bi = pk->pt_bone + q * K;
            const float *wi = pk->pt_wgt + q * K;
            int b = -1, cnt = 0;
            for (uint32_t k = 0; k < K; k++) {
                if (bi[k] != BODY_NO_BONE && wi[k] > 0.0001f) { b = (int)bi[k]; cnt++; }
            }
            if (cnt == 1) sb[q] = b;
        }
        int32_t *poly_b = malloc(((size_t)npoly + 1) * sizeof(int32_t));
        if (poly_b) {
            for (uint32_t p = 0; p < npoly; p++) {
                uint32_t o = g->poly_off[p], n = g->poly_off[p + 1] - o;
                int32_t b = n > 0 ? sb[g->poly_pt[o]] : -1;
                for (uint32_t i = 1; b >= 0 && i < n; i++) if (sb[g->poly_pt[o + i]] != b) b = -1;
                poly_b[p] = b;
            }
            /* Map each corner to its polygon index to verify 1-ring bone uniformity */
            uint32_t *c_poly = malloc(((size_t)ncorner + 1) * sizeof(uint32_t));
            if (c_poly) {
                for (uint32_t p = 0; p < npoly; p++)
                    for (uint32_t c = g->poly_off[p]; c < g->poly_off[p + 1]; c++) c_poly[c] = p;
                for (size_t q = 0; q < np; q++) {
                    int32_t b = sb[q];
                    if (b < 0) continue;
                    if (g->ref[q] >= 0 && sb[g->ref[q]] != b) continue;
                    if (g->onb[q] >= 0 && sb[g->onb[q]] != b) continue;
                    int ok = 1;
                    for (uint32_t k = g->pc_off[q]; ok && k < g->pc_off[q + 1]; k++)
                        if (poly_b[c_poly[g->pc_c[k]]] != b) ok = 0;
                    if (ok) g->pt_rigid_bone[q] = b;
                }
                for (uint32_t p = 0; p < npoly; p++) {
                    uint32_t o = g->poly_off[p], n = g->poly_off[p + 1] - o;
                    int all_rig = n > 0;
                    for (uint32_t i = 0; all_rig && i < n; i++)
                        if (g->pt_rigid_bone[g->poly_pt[o + i]] < 0) all_rig = 0;
                    g->poly_rigid[p] = (uint8_t)all_rig;
                }
                free(c_poly);
            }
            free(poly_b);
        }
        /* Store exact rest-pose corner (c, t, sdir) for all vertices (used by SO(3) rigid path and fast LBS path) */
        for (uint32_t q = 0; q < g->n_points; q++) {
            const float *N = rest_vf + 3*q, *E = tmp_e + 3*q;
            float B[3], Es[3], Bs[3], s[3] = {0, 0, 0};
            v3f_cross(B, N, E);
            int ortho = v3f_dot(E, E) > 0.5f;
            uint32_t j0 = g->pv_off[q], j1 = g->pv_off[q + 1];
            for (uint32_t j = j0; j < j1; j++) {
                uint32_t v = g->pv_v[j];
                const float *k = g->rest_fc + 6 * (size_t)v;
                float *rr = g->rest_rig + 9 * (size_t)v, *c = rr, *t = rr + 3;
                for (int i = 0; i < 3; i++) {
                    c[i] = k[0]*N[i] + k[1]*E[i] + k[2]*B[i];
                    t[i] = k[3]*N[i] + k[4]*E[i] + k[5]*B[i];
                }
                if (ortho) {
                    v3f_renorm_near1(c);
                    float d = v3f_dot(t, c);
                    t[0] -= c[0]*d; t[1] -= c[1]*d; t[2] -= c[2]*d;
                    v3f_renorm_near1(t);
                } else {
                    v3f_norm(c);
                    float d = v3f_dot(t, c);
                    t[0] -= c[0]*d; t[1] -= c[1]*d; t[2] -= c[2]*d;
                    v3f_norm(t);
                }
            }
            if (j1 - j0 == 1 && g->pc_off[q + 1] > g->pc_off[q]) {
                memcpy(s, g->rest_rig + 9 * (size_t)g->pv_v[j0], 12);
            } else {
                for (uint32_t k = g->pc_off[q]; k < g->pc_off[q + 1]; k++) {
                    const float *n = g->rest_rig + 9 * (size_t)g->poly_vt[g->pc_c[k]];
                    s[0] += n[0]; s[1] += n[1]; s[2] += n[2];
                }
                if (v3f_norm(s) <= 1e-35f) memcpy(s, N, sizeof s);
            }
            frame_edge(P, s, q, g->onb[q], Es);
            v3f_cross(Bs, s, Es);
            const float *oc = g->oc + 3 * (size_t)q;
            float sdir[3] = { oc[0]*s[0] + oc[1]*Es[0] + oc[2]*Bs[0],
                              oc[0]*s[1] + oc[1]*Es[1] + oc[2]*Bs[1],
                              oc[0]*s[2] + oc[1]*Es[2] + oc[2]*Bs[2] };
            v3f_renorm_near1(sdir);
            for (uint32_t j = j0; j < j1; j++) memcpy(g->rest_rig + 9 * (size_t)g->pv_v[j] + 6, sdir, 12);
        }
    }
    free(sb); free(hd);
    free(vt_gp); free(rest_cn); free(rest_tan); free(rest_vf); free(tmp_e);
    return 0;
fail:
    free(vt_gp); free(rest_cn); free(rest_tan); free(rest_vf); free(tmp_e);
    return -1;
}

/* ------------------------------------------------------------------------------------------ */
/* Materials & slots */

static void mat_fill(const BodyPack *pk, uint32_t mi, MatCB *c) {
    static const float ONE[4] = {1,1,1,1}, ZERO[4] = {0,0,0,0}, RP[4] = {5,5,0,0};
    char nm[64];
    memset(c, 0, sizeof *c);
    pc(pk, mi, "_Color", ONE, c->color);
    c->f0[0] = pf(pk, mi, "_BumpScale", 1.0f);        c->f0[1] = pf(pk, mi, "_Metallic", 0.0f);
    c->f0[2] = pf(pk, mi, "_Glossiness", 1.0f);       c->f0[3] = pf(pk, mi, "_SpecIntensity", 0.1f);
    c->f1[0] = pf(pk, mi, "_SkinMatId", 5.0f);        c->f1[1] = pf(pk, mi, "_DoubleSided", 0.0f);
    c->f1[2] = pf(pk, mi, "_Emission", 0.0f);         c->f1[3] = pf(pk, mi, "_UseMatCapMask", 0.0f);
    c->f2[0] = pf(pk, mi, "_MatCap", 0.0f);           c->f2[1] = pf(pk, mi, "_NoseLineLkDnDisp", 0.62f);
    c->f2[2] = pf(pk, mi, "_NoseLineHoriDisp", 0.92f); c->f2[3] = pf(pk, mi, "_AlbedoSmoothness", 0.05f);
    for (int z = 0; z < 5; z++) {
        pc(pk, mi, zname(nm, "_ShallowColor", z), ONE, c->shallow[z]);
        pc(pk, mi, zname(nm, "_ShadowColor", z), ONE, c->shadow[z]);
        pc(pk, mi, zname(nm, "_SpecularColor", z), ZERO, c->spec[z]);
        c->spec[z][3] = pf(pk, mi, zname(nm, "_SpecularRange", z), 1.0f);
        pc(pk, mi, zname(nm, "_EmissionColor", z), ZERO, c->emis[z]); c->emis[z][3] = 0.0f;
        pc(pk, mi, zname(nm, "_OutlineColor", z), ONE, c->outline[z]);
        c->p1[z][0] = pf(pk, mi, zname(nm, "_AlbedoSmoothness", z), 0.05f);
        c->p1[z][1] = pf(pk, mi, zname(nm, "_ToonSpecular", z), 0.01f);
        c->p1[z][2] = pf(pk, mi, zname(nm, "_ModelSize", z), 1.0f);
        c->p1[z][3] = pf(pk, mi, zname(nm, "_HighlightShape", z), 0.0f);
        c->p2[z][0] = pf(pk, mi, zname(nm, "_ShapeSoftness", z), 0.1f);
        int mt = mat_tex(pk, mi, zname(nm, "_MatCapTex", z));
        c->p2[z][1] = (mt >= 0 && pf(pk, mi, zname(nm, "_MatCapTexID", z), 100.0f) < 50.0f) ? 1.0f : 0.0f;
        c->p2[z][2] = roundf(pf(pk, mi, zname(nm, "_MatCapBlendMode", z), 0.0f));
        c->p2[z][3] = pf(pk, mi, zname(nm, "_MatCapColorBurst", z), 1.0f);
        pc(pk, mi, zname(nm, "_MatCapColorTint", z), ONE, c->mct[z]);
        c->mct[z][3] = pf(pk, mi, zname(nm, "_MatCapAlphaBurst", z), 1.0f);
        pc(pk, mi, zname(nm, "_RefractParam", z), RP, c->mcr[z]);
        c->mcp[z][0] = pf(pk, mi, zname(nm, "_MatCapRefract", z), 0.0f);
        c->mcp[z][1] = pf(pk, mi, zname(nm, "_RefractDepth", z), 0.5f);
        c->mcp[z][2] = pf(pk, mi, zname(nm, "_MatCapUSpeed", z), 0.0f);
        c->mcp[z][3] = pf(pk, mi, zname(nm, "_MatCapVSpeed", z), 0.0f);
    }
    memcpy(c->face_hl, c->shallow[0], sizeof c->face_hl);
}

static int slots_init(GeomScene *sc, const BodyPack *pk, char *err, size_t errlen) {
    if (pk->n_slots > MAX_SLOT || pk->n_materials > MAX_MAT || pk->n_textures > MAX_TEX) {
        set_err(err, errlen, "pack too large (%u slots, %u mats, %u tex)", pk->n_slots, pk->n_materials, pk->n_textures);
        return -1;
    }
    sc->n_mats = (int)pk->n_materials;
    for (uint32_t mi = 0; mi < pk->n_materials; mi++) mat_fill(pk, mi, &sc->mats[mi]);
    sc->n_slots = (int)pk->n_slots;
    uint32_t shell = 0;
    for (uint32_t s = 0; s < pk->n_slots; s++) {
        const BodySlot *bs = &pk->slots[s];
        const BodyMesh *me = &pk->meshes[bs->mesh];
        const BodyMaterial *ma = &pk->materials[bs->material];
        SlotDraw *sd = &sc->slots[s];
        memset(sd, 0, sizeof *sd);
        sd->mesh = (int)bs->mesh; sd->material = (int)bs->material;
        sd->pass = (int)bs->pass; sd->shader = (int)ma->shader;
        sd->base_vertex = (int32_t)me->vert0;
        for (int i = 0; i < 9; i++) sd->tex[i] = -1;
        uint32_t mi = bs->material;
        sd->tex[0] = mat_tex(pk, mi, "_MainTex");       sd->tex[1] = mat_tex(pk, mi, "_LightTex");
        sd->tex[2] = mat_tex(pk, mi, "_OtherDataTex");  sd->tex[3] = mat_tex(pk, mi, "_OtherDataTex2");
        for (int z = 0; z < 5; z++) {
            char nm[64];
            if (sc->mats[mi].p2[z][1] > 0.5f) sd->tex[4 + z] = mat_tex(pk, mi, zname(nm, "_MatCapTex", z));
        }
        if (bs->pass == 0) {
            sd->index_start = (me->tri0 + bs->tri0) * 3; sd->index_count = bs->n_tris * 3;
            sd->cull = pf(pk, mi, "_Cull", 0.0f) == 2.0f ? CULL_BACK : CULL_NONE;
            sd->eye = ma->shader == BODY_SHADER_EYE;
        } else {
            sd->cull = CULL_FRONT; sd->index_start = shell * 3;
            const uint8_t *ol = attr_data(pk, (int)bs->mesh, "u_ol", BODY_DOMAIN_TRI, BODY_TYPE_U8, 1);
            uint32_t n = 0;
            if (me->outline && ol)
                for (uint32_t t = bs->tri0; t < bs->tri0 + bs->n_tris && t < me->n_tris; t++) n += ol[t] != 0;
            sd->index_count = n * 3; shell += n;
        }
    }
    return 0;
}

/* ------------------------------------------------------------------------------------------ */
/* Public scene / VB / IB / FrameCB API */

int geom_scene_init(GeomScene *sc, const BodyPack *pk, const uint8_t *buf, size_t len, char *err, size_t errlen) {
    memset(sc, 0, sizeof *sc);
    sc->sun_tan_half = (float)tan(rsetting_num(pk, "light.ZZZ_KeyLight", "angle_rad", -1, 0.05235987901687622) * 0.5);
    sc->head_attach = body_find_attach(pk, "ZZZ_GameHead");
    if (pk->n_points > 0) {
        float lo[3], hi[3]; pos_aabb(pk->pt_pos, pk->n_points, lo, hi);
        float d[3] = {hi[0] - lo[0], hi[1] - lo[1], hi[2] - lo[2]};
        sc->shadow_radius = 0.5f * sqrtf(v3f_dot(d, d)) * 1.25f;
    } else sc->shadow_radius = 1.0f;
    if (geom_init(&sc->g, pk, buf, len, err, errlen) != 0 || slots_init(sc, pk, err, errlen) != 0) {
        geom_scene_free(sc); return -1;
    }
    return 0;
}

void geom_scene_free(GeomScene *sc) { if (!sc) return; geom_free(&sc->g); memset(sc, 0, sizeof *sc); }

void geom_scene_build_vb_ex(GeomScene *sc, const BodyPack *pk, const BodyFrame *fr,
                            float *out_13f_per_vert, int need_shell) {
    Geom *g = &sc->g;
    const float *P = fr->pos;
    uint8_t bone_rig[512];
    int use_rig = (pk && fr->deform && pk->n_bones <= sizeof(bone_rig) && g->pt_rigid_bone && g->rest_rig);
    if (use_rig) {
        for (uint32_t b = 0; b < pk->n_bones; b++) {
            const float *D = fr->deform + 16 * (size_t)b;
            float l0 = D[0]*D[0] + D[1]*D[1] + D[2]*D[2];
            float l1 = D[4]*D[4] + D[5]*D[5] + D[6]*D[6];
            float l2 = D[8]*D[8] + D[9]*D[9] + D[10]*D[10];
            float d01 = D[0]*D[4] + D[1]*D[5] + D[2]*D[6];
            float d02 = D[0]*D[8] + D[1]*D[9] + D[2]*D[10];
            float d12 = D[4]*D[8] + D[5]*D[9] + D[6]*D[10];
            bone_rig[b] = (uint8_t)(fabsf(l0 - 1.0f) < 1e-3f && fabsf(l1 - 1.0f) < 1e-3f &&
                                    fabsf(l2 - 1.0f) < 1e-3f && fabsf(d01) < 1e-3f &&
                                    fabsf(d02) < 1e-3f && fabsf(d12) < 1e-3f);
        }
    }
    geom_accum_vf(g, P, use_rig ? bone_rig : NULL);
    for (uint32_t q = 0; q < g->n_points; q++) {
        const float *pq = P + 3 * (size_t)q;
        uint32_t j0 = g->pv_off[q], j1 = g->pv_off[q + 1];
        int32_t rb = use_rig ? g->pt_rigid_bone[q] : -1;
        if (rb >= 0 && bone_rig[rb]) {
            /* Exact SO(3) rigid equivariance: rotate rest (c, t, sdir) directly by bone rotation */
            const float *D = fr->deform + 16 * (size_t)rb;
            for (uint32_t j = j0; j < j1; j++) {
                uint32_t v = g->pv_v[j];
                const float *rr = g->rest_rig + 9 * (size_t)v;
                float *o = out_13f_per_vert + 13 * (size_t)v;
                memcpy(o, pq, 12);
                m4f_vec(o + 3, D, rr);
                m4f_vec(o + 6, D, rr + 3);
                o[9] = (float)g->rest_tan_w[v];
                if (need_shell) m4f_vec(o + 10, D, rr + 6);
            }
            continue;
        }
        float N[3], E[3], B[3];
        geom_norm_vf(g, P, q, N);
        frame_edge(P, N, q, g->ref[q], E);
        v3f_cross(B, N, E);
        int ortho = (E[0]*E[0] + E[1]*E[1] + E[2]*E[2]) > 0.5f;
        for (uint32_t j = j0; j < j1; j++) {
            uint32_t v = g->pv_v[j];
            const float *k = g->rest_fc + 6 * (size_t)v;
            float *o = out_13f_per_vert + 13 * (size_t)v, *c = o + 3, *t = o + 6;
            memcpy(o, pq, 12);
            for (int i = 0; i < 3; i++) {
                c[i] = k[0]*N[i] + k[1]*E[i] + k[2]*B[i];
                t[i] = k[3]*N[i] + k[4]*E[i] + k[5]*B[i];
            }
            if (ortho) {
                v3f_renorm_near1(c);
                float d = v3f_dot(t, c);
                t[0] -= c[0]*d; t[1] -= c[1]*d; t[2] -= c[2]*d;
                v3f_renorm_near1(t);
            } else {
                v3f_norm(c);
                float d = v3f_dot(t, c);
                t[0] -= c[0]*d; t[1] -= c[1]*d; t[2] -= c[2]*d;
                v3f_norm(t);
            }
            o[9] = (float)g->rest_tan_w[v];
        }
        if (!need_shell) continue;
        float s[3] = {0, 0, 0};
        if (j1 - j0 == 1 && g->pc_off[q + 1] > g->pc_off[q]) {
            memcpy(s, out_13f_per_vert + 13 * (size_t)g->pv_v[j0] + 3, 12);
        } else {
            for (uint32_t k = g->pc_off[q]; k < g->pc_off[q + 1]; k++) {
                const float *n = out_13f_per_vert + 13 * (size_t)g->poly_vt[g->pc_c[k]] + 3;
                s[0] += n[0]; s[1] += n[1]; s[2] += n[2];
            }
            if (v3f_norm(s) <= 1e-35f) memcpy(s, N, sizeof s);
        }
        frame_edge(P, s, q, g->onb[q], E);
        v3f_cross(B, s, E);
        const float *oc = g->oc + 3 * (size_t)q;
        float sdir[3] = { oc[0]*s[0] + oc[1]*E[0] + oc[2]*B[0], oc[0]*s[1] + oc[1]*E[1] + oc[2]*B[1], oc[0]*s[2] + oc[1]*E[2] + oc[2]*B[2] };
        v3f_renorm_near1(sdir);
        for (uint32_t j = j0; j < j1; j++) memcpy(out_13f_per_vert + 13 * (size_t)g->pv_v[j] + 10, sdir, 12);
    }
}

void geom_scene_build_vb(GeomScene *sc, const BodyPack *pk, const BodyFrame *fr, float *out_13f_per_vert) {
    geom_scene_build_vb_ex(sc, pk, fr, out_13f_per_vert, 1);
}

#ifdef __wasm_simd128__
static inline v128_t simd_m3_vec(v128_t c0, v128_t c1, v128_t c2, const float v[3]) {
    v128_t r = wasm_f32x4_mul(c0, wasm_f32x4_splat(v[0]));
    r = wasm_f32x4_add(r, wasm_f32x4_mul(c1, wasm_f32x4_splat(v[1])));
    return wasm_f32x4_add(r, wasm_f32x4_mul(c2, wasm_f32x4_splat(v[2])));
}
static inline void simd_store3_renorm(float *dst, v128_t v, int need_norm) {
    float tmp[4];
    wasm_v128_store(tmp, v);
    if (need_norm) v3f_renorm_near1(tmp);
    dst[0] = tmp[0]; dst[1] = tmp[1]; dst[2] = tmp[2];
}
#endif

/* Ultra-fast covariant LBS normal/tangent/shell VB builder (zero polygon loops, zero acos).
 * Uses exact skinned/shape-keyed fr->pos and blends bone 3x3 rotations onto precomputed rest (c, t, sdir). */
void geom_scene_build_vb_fast(GeomScene *sc, const BodyPack *pk, const BodyFrame *fr,
                              float *out_13f_per_vert, int need_shell) {
    Geom *g = &sc->g;
    if (!pk || !fr->deform || !pk->pt_nbone || !pk->pt_bone_c || !pk->pt_wgt_c || !g->rest_rig) {
        geom_scene_build_vb_ex(sc, pk, fr, out_13f_per_vert, need_shell);
        return;
    }
    const float *P = fr->pos, *D = fr->deform;
    const uint8_t *nb = pk->pt_nbone;
    const uint16_t *bc = pk->pt_bone_c;
    const float *wc = pk->pt_wgt_c;

    for (uint32_t q = 0; q < g->n_points; q++, bc += 4, wc += 4) {
        const float *pq = P + 3 * (size_t)q;
        uint32_t j0 = g->pv_off[q], j1 = g->pv_off[q + 1];
        uint8_t n = nb[q];
#ifdef __wasm_simd128__
        v128_t c0, c1, c2;
        int need_norm = 0;
        if (n == 1) {
            const float *d = D + 16 * (size_t)bc[0];
            c0 = wasm_v128_load(d); c1 = wasm_v128_load(d + 4); c2 = wasm_v128_load(d + 8);
        } else if (n >= 2) {
            const float *d0 = D + 16 * (size_t)bc[0], *d1 = D + 16 * (size_t)bc[1];
            v128_t w0 = wasm_f32x4_splat(wc[0]), w1 = wasm_f32x4_splat(wc[1]);
            c0 = wasm_f32x4_add(wasm_f32x4_mul(wasm_v128_load(d0),     w0), wasm_f32x4_mul(wasm_v128_load(d1),     w1));
            c1 = wasm_f32x4_add(wasm_f32x4_mul(wasm_v128_load(d0 + 4), w0), wasm_f32x4_mul(wasm_v128_load(d1 + 4), w1));
            c2 = wasm_f32x4_add(wasm_f32x4_mul(wasm_v128_load(d0 + 8), w0), wasm_f32x4_mul(wasm_v128_load(d1 + 8), w1));
            if (n >= 3) {
                const float *d2 = D + 16 * (size_t)bc[2]; v128_t w2 = wasm_f32x4_splat(wc[2]);
                c0 = wasm_f32x4_add(c0, wasm_f32x4_mul(wasm_v128_load(d2),     w2));
                c1 = wasm_f32x4_add(c1, wasm_f32x4_mul(wasm_v128_load(d2 + 4), w2));
                c2 = wasm_f32x4_add(c2, wasm_f32x4_mul(wasm_v128_load(d2 + 8), w2));
                if (n >= 4) {
                    const float *d3 = D + 16 * (size_t)bc[3]; v128_t w3 = wasm_f32x4_splat(wc[3]);
                    c0 = wasm_f32x4_add(c0, wasm_f32x4_mul(wasm_v128_load(d3),     w3));
                    c1 = wasm_f32x4_add(c1, wasm_f32x4_mul(wasm_v128_load(d3 + 4), w3));
                    c2 = wasm_f32x4_add(c2, wasm_f32x4_mul(wasm_v128_load(d3 + 8), w3));
                }
            }
            need_norm = 1;
        } else {
            c0 = wasm_f32x4_make(1.0f, 0.0f, 0.0f, 0.0f);
            c1 = wasm_f32x4_make(0.0f, 1.0f, 0.0f, 0.0f);
            c2 = wasm_f32x4_make(0.0f, 0.0f, 1.0f, 0.0f);
        }
        for (uint32_t j = j0; j < j1; j++) {
            uint32_t v = g->pv_v[j];
            const float *rr = g->rest_rig + 9 * (size_t)v;
            float *o = out_13f_per_vert + 13 * (size_t)v;
            o[0] = pq[0]; o[1] = pq[1]; o[2] = pq[2];
            simd_store3_renorm(o + 3, simd_m3_vec(c0, c1, c2, rr), need_norm);
            simd_store3_renorm(o + 6, simd_m3_vec(c0, c1, c2, rr + 3), need_norm);
            o[9] = (float)g->rest_tan_w[v];
            if (need_shell) simd_store3_renorm(o + 10, simd_m3_vec(c0, c1, c2, rr + 6), need_norm);
        }
#else
        float m[12];
        int need_norm = 0;
        if (n == 1) {
            const float *d = D + 16 * (size_t)bc[0];
            memcpy(m, d, sizeof m);
        } else if (n >= 2) {
            const float *d0 = D + 16 * (size_t)bc[0], *d1 = D + 16 * (size_t)bc[1];
            float w0 = wc[0], w1 = wc[1];
            for (int k = 0; k < 12; k++) m[k] = w0 * d0[k] + w1 * d1[k];
            if (n >= 3) {
                const float *d2 = D + 16 * (size_t)bc[2]; float w2 = wc[2];
                for (int k = 0; k < 12; k++) m[k] += w2 * d2[k];
                if (n >= 4) {
                    const float *d3 = D + 16 * (size_t)bc[3]; float w3 = wc[3];
                    for (int k = 0; k < 12; k++) m[k] += w3 * d3[k];
                }
            }
            need_norm = 1;
        } else {
            memset(m, 0, sizeof m); m[0] = m[5] = m[10] = 1.0f;
        }
        for (uint32_t j = j0; j < j1; j++) {
            uint32_t v = g->pv_v[j];
            const float *rr = g->rest_rig + 9 * (size_t)v;
            float *o = out_13f_per_vert + 13 * (size_t)v;
            o[0] = pq[0]; o[1] = pq[1]; o[2] = pq[2];
            m4f_vec(o + 3, m, rr);
            m4f_vec(o + 6, m, rr + 3);
            if (need_norm) { v3f_renorm_near1(o + 3); v3f_renorm_near1(o + 6); }
            o[9] = (float)g->rest_tan_w[v];
            if (need_shell) {
                m4f_vec(o + 10, m, rr + 6);
                if (need_norm) v3f_renorm_near1(o + 10);
            }
        }
#endif
    }
}

void geom_pack_static_vb(const BodyPack *pk, float *out_16f_per_vert) {
    static const char *const MISC[5] = {"u_ca", "u_hair", "u_v7y", "u_f16", "u_v6z"};
    memset(out_16f_per_vert, 0, (size_t)pk->n_verts * 16 * sizeof(float));
    for (uint32_t m = 0; m < pk->n_meshes; m++) {
        const BodyMesh *me = &pk->meshes[m];
        const float *uv0 = attr_data(pk, (int)m, "UV0", BODY_DOMAIN_VERTEX, BODY_TYPE_F32, 2);
        const float *uv3 = attr_data(pk, (int)m, "u_uv3", BODY_DOMAIN_VERTEX, BODY_TYPE_F32, 2);
        const float *mv[5];
        for (int k = 0; k < 5; k++) mv[k] = attr_data(pk, (int)m, MISC[k], BODY_DOMAIN_VERTEX, BODY_TYPE_F32, 1);
        const float *ow = attr_data(pk, (int)m, "u_ow", BODY_DOMAIN_POINT, BODY_TYPE_F32, 1);
        const float *oz = attr_data(pk, (int)m, "u_oz", BODY_DOMAIN_POINT, BODY_TYPE_F32, 1);
        const float *et = attr_data(pk, (int)m, "u_etint", BODY_DOMAIN_VERTEX, BODY_TYPE_F32, 4);
        for (uint32_t v = 0; v < me->n_verts; v++) {
            float *o = out_16f_per_vert + 16 * (size_t)(me->vert0 + v);
            uint32_t q = pk->vt_point[me->vert0 + v];
            if (uv0) { o[0] = uv0[2*v]; o[1] = uv0[2*v + 1]; }
            if (uv3) { o[2] = uv3[2*v]; o[3] = uv3[2*v + 1]; }
            for (int k = 0; k < 4; k++) o[4 + k] = mv[k] ? mv[k][v] : 0.0f;
            o[8] = mv[4] ? mv[4][v] : 0.0f; o[9] = ow ? ow[q] : 0.0f; o[10] = oz ? oz[q] : 0.0f;
            for (int k = 0; k < 4; k++) o[12 + k] = et ? et[4*v + k] : 1.0f;
        }
    }
}

static uint32_t shell_indices(const BodyPack *pk, uint32_t *out) {
    uint32_t n = 0;
    for (uint32_t s = 0; s < pk->n_slots; s++) {
        const BodySlot *bs = &pk->slots[s];
        if (bs->pass == 0) continue;
        const BodyMesh *me = &pk->meshes[bs->mesh];
        const uint8_t *ol = attr_data(pk, (int)bs->mesh, "u_ol", BODY_DOMAIN_TRI, BODY_TYPE_U8, 1);
        if (!me->outline || !ol) continue;
        for (uint32_t t = bs->tri0; t < bs->tri0 + bs->n_tris && t < me->n_tris; t++)
            if (ol[t]) {
                if (out) for (int j = 0; j < 3; j++) out[n++] = pk->tris[3 * (size_t)(me->tri0 + t) + j];
                else n += 3;
            }
    }
    return n;
}

uint32_t geom_count_shell_indices(const BodyPack *pk) { return shell_indices(pk, NULL); }
void geom_pack_shell_ib(const BodyPack *pk, uint32_t *out_indices) { (void)shell_indices(pk, out_indices); }

void geom_fill_frame_cb(const GeomScene *sc, const BodyPack *pk, const BodyFrame *fr, const DrawView *v,
                        int width, int height, int shadow_size, int gl_clip_space, FrameCB *out) {
    (void)pk;
    memset(out, 0, sizeof *out);
    float cw[3] = {0, 0, 0};
    if (sc->g.n_points > 0) {
        float lo[3], hi[3]; pos_aabb(fr->pos, sc->g.n_points, lo, hi);
        float ca[3] = { 0.5f*(lo[0]+hi[0]), 0.5f*(lo[1]+hi[1]), 0.5f*(lo[2]+hi[2]) };
        m4f_pt(cw, fr->arm_world, ca);
    }
    float aspect = (width > 0 && height > 0) ? (float)width / (float)height : 1.0f;
    float th = v->tan_half_y > 0.0f ? v->tan_half_y : 0.2025f, n = v->clip_near > 0.0f ? v->clip_near : 0.1f;
    m_inv_affine(out->view, v->cam);
    out->proj[0] = 1.0f / (th * aspect); out->proj[5] = 1.0f / th; out->proj[11] = -1.0f;
    if (!gl_clip_space) out->proj[14] = n;
    else { float f = 100.0f; out->proj[10] = -(f + n) / (f - n); out->proj[14] = -(2.0f * f * n) / (f - n); }

    memcpy(out->arm, fr->arm_world, sizeof out->arm); memcpy(out->camw, v->cam, sizeof out->camw);
    memcpy(out->cam_pos, v->cam + 12, 12); out->cam_pos[3] = 1.0f;
    memcpy(out->cam_z, v->cam + 8, 12);
    float L[3] = { v->light[0], v->light[1], v->light[2] }; v3f_norm(L); memcpy(out->light, L, sizeof L);

    float hx[3] = {0, 0, -1}, hy[3] = {0, -1, 0}, hz[3] = {1, 0, 0};
    const float *hm = (fr->attach && sc->head_attach >= 0) ? (fr->attach + 16 * sc->head_attach) : NULL;
    if (hm) {
        for (int k = 0; k < 3; k++) { hx[k] = -hm[k]; hy[k] = hm[4 + k]; hz[k] = hm[8 + k]; }
        v3f_norm(hx); v3f_norm(hy); v3f_norm(hz);
    }
    memcpy(out->hx, hx, 12); memcpy(out->hy, hy, 12); memcpy(out->hz, hz, 12);
    float kk = 0.5f * fabsf(v3f_dot(hx, L)), Lf[3] = { L[0] + kk*hy[0], L[1] + kk*hy[1], 1e-5f };
    v3f_norm(Lf);
    out->misc[0] = (float)(atan2(-(double)v3f_dot(Lf, hz), (double)v3f_dot(Lf, hy)) / M_PI);
    out->misc[1] = th; out->misc[2] = v->time; out->misc[3] = shadow_size > 0 ? 1.0f : 0.0f;

    float r = sc->shadow_radius, ssz = shadow_size > 0 ? (float)shadow_size : 4096.0f, texel = 2.0f * r / ssz;
    float up[3] = {0, 0, 1}, lx[3], ly[3];
    if (fabsf(L[2]) > 0.99f) { up[1] = 1.0f; up[2] = 0.0f; }
    v3f_cross(lx, up, L); v3f_norm(lx); v3f_cross(ly, L, lx);
    float cu = floorf(v3f_dot(cw, lx) / texel) * texel, cv = floorf(v3f_dot(cw, ly) / texel) * texel;
    float cz = v3f_dot(cw, L), k2 = 1.0f / (2.0f * r), *S = out->shadow;
    for (int c = 0; c < 3; c++) { S[c*4] = lx[c]*k2; S[c*4 + 1] = -ly[c]*k2; S[c*4 + 2] = -L[c]*k2; }
    S[12] = -cu*k2 + 0.5f; S[13] = cv*k2 + 0.5f; S[14] = cz*k2 + 0.5f; S[15] = 1.0f;

    out->sh[0] = texel; out->sh[1] = sc->sun_tan_half; out->sh[2] = 2.0f * r;
    out->sh2[0] = 1.0f; out->sh2[1] = 1.41421356f / EE_SHADOW_MAP_MAX_RES;
    out->sh2[2] = EE_SUN_MAX_RES * EE_SHADOW_MAP_MAX_RES * 0.5f; out->sh2[3] = 1.0f;
    out->floor[0] = 0.95f; out->floor[1] = 0.95f; out->floor[2] = 0.96f; out->floor[3] = v->floor_z;
}

/* ------------------------------------------------------------------------------------------ */
/* Orbit camera */

static double orbit_tan_half(const BodyPack *pk, double aspect) {
    return rsetting_num(pk, "camera.ZZZ_Camera", "sensor_width_mm", -1, 36.0) / 2.0 /
           rsetting_num(pk, "camera.ZZZ_Camera", "lens_mm", -1, 50.0) * fmin(1.0, 1.0 / aspect);
}

int draw_orbit_fit(const BodyPack *pk, const BodyFrame *fr, double aspect, DrawOrbit *o) {
    int ic = body_find_attach(pk, "ZZZ_Camera"), hb = body_find_bone(pk, "Bip001 Head");
    if (ic < 0 || hb < 0 || !fr->attach || !fr->pos || aspect <= 0.0 || pk->n_points == 0) return -1;
    double th = orbit_tan_half(pk, aspect);
    const float *C = fr->attach + 16 * ic, *A = fr->arm_world;
    double base = atan2((double)C[9], (double)C[8]);
    double lo[3] = {1e30, 1e30, 1e30}, hi[3] = {-1e30, -1e30, -1e30};
    for (uint32_t q = 0; q < pk->n_points; q++) {
        const float *p = fr->pos + 3 * (size_t)q;
        for (int k = 0; k < 3; k++) {
            double w = (double)A[k]*p[0] + (double)A[4+k]*p[1] + (double)A[8+k]*p[2] + A[12+k];
            if (w < lo[k]) lo[k] = w; if (w > hi[k]) hi[k] = w;
        }
    }
    double c[3] = { 0.5*(lo[0]+hi[0]), 0.5*(lo[1]+hi[1]), 0.5*(lo[2]+hi[2]) };
    double b[2] = {cos(base), sin(base)}, r[2] = {-b[1], b[0]};
    double ky = 1.0 / (ORBIT_FILL * th), kx = ky / aspect, dist = 0.0;
    for (uint32_t q = 0; q < pk->n_points; q++) {
        const float *p = fr->pos + 3 * (size_t)q;
        double w[3];
        for (int k = 0; k < 3; k++) w[k] = (double)A[k]*p[0] + (double)A[4+k]*p[1] + (double)A[8+k]*p[2] + A[12+k] - c[k];
        double zb = w[0]*b[0] + w[1]*b[1], xr = w[0]*r[0] + w[1]*r[1];
        double need = fmax(zb + fabs(w[2])*ky, zb + fabs(xr)*kx);
        if (need > dist) dist = need;
    }
    float hw[16]; body_bone_world(pk, fr, hb, hw);
    for (int k = 0; k < 3; k++) { o->center[k] = (float)c[k]; o->face[k] = hw[4 + k]*0.06f + hw[12 + k]; }
    o->dist_full = (float)dist; o->dist_face = (float)(ORBIT_FACE_HALF / (th * fmin(1.0, aspect)));
    o->base_yaw = (float)base; o->sole_z = (float)lo[2];
    return 0;
}

void draw_orbit_reset(DrawOrbit *o) { o->yaw = o->pitch = o->zoom = o->pan[0] = o->pan[1] = 0.0f; }

int draw_view_orbit(const BodyPack *pk, const DrawOrbit *o, double aspect, DrawView *v) {
    int il = body_find_attach(pk, "ZZZ_KeyLight");
    memset(v, 0, sizeof *v);
    if (il < 0 || aspect <= 0.0) return -1;
    double th = orbit_tan_half(pk, aspect);
    double z = r_clampd(o->zoom, 0.0, 1.0), df = o->dist_full, dc = o->dist_face;
    double dist = (df > 0.0 && dc > 0.0) ? df * pow(dc / df, z) : df;
    double k = r_clampd(df > dc ? (df - dist) / (df - dc) : z, 0.0, 1.0);
    double pv[3], p = r_clampd(o->pitch, -ORBIT_PITCH_MAX, ORBIT_PITCH_MAX), yw = (double)o->base_yaw + o->yaw;
    for (int i = 0; i < 3; i++) pv[i] = o->center[i] + (o->face[i] - o->center[i]) * k;
    double b[3] = {cos(yw)*cos(p), sin(yw)*cos(p), sin(p)}, f[3] = {-b[0], -b[1], -b[2]};
    double rt[3] = {-sin(yw), cos(yw), 0.0}, up[3] = {rt[1]*f[2], -rt[0]*f[2], rt[0]*f[1] - rt[1]*f[0]};
    float *M = v->cam;
    for (int i = 0; i < 3; i++) {
        M[i] = (float)rt[i]; M[4 + i] = (float)up[i]; M[8 + i] = (float)b[i];
        M[12 + i] = (float)(pv[i] + b[i]*dist + rt[i]*o->pan[0] + up[i]*o->pan[1]);
    }
    M[15] = 1.0f;
    v->tan_half_y = (float)th;
    v->clip_near = (float)rsetting_num(pk, "camera.ZZZ_Camera", "clip", 0, 0.1);
    const float *Ll = pk->attach[il].local;
    float lz[3] = {Ll[8], Ll[9], Ll[10]}, L[3];
    m4f_vec(L, M, lz); v3f_norm(L); memcpy(v->light, L, sizeof L);
    v->floor_z = o->sole_z;
    return 0;
}
