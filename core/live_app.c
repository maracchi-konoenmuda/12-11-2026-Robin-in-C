/* live_app.c: portable pure-C11 live character controller. */
#include "live_app.h"
#include "rmath.h"
#include <stdio.h>

#define ORBIT_RAD_PER_PX 0.006f
#define ZOOM_PER_NOTCH 0.08f
#define CAM_EASE_S 0.6
#define MOUTH_SYL_S 0.22
#define MOUTH_REST_S 0.30

static const char *const MOUTH_KEYS[5] = {
    "Fac_Mth_AaTalk", "Fac_Mth_Ee", "Fac_Mth_Ii", "Fac_Mth_Uu", "Fac_Mth_UuOo"
};
static const float VOWEL_W[5][5] = {
    {1.0f,0,0,0,0}, {0.55f,0.35f,0,0,0}, {0,0,0.9f,0,0}, {0.2f,0,0,0,0.9f}, {0,0,0,0.6f,0.4f}
};
static const char *const EYE_BONES[4] = {
    "Skn_L_Eye", "Skn_R_Eye", "Skn_L_Highlights", "Skn_R_Highlights"
};
static const char *const MOOD_KEYS[7] = {
    "calm", "warm", "cheerful", "serious", "urgent", "concerned", "surprised"
};

static double urand(uint32_t *r) { *r = *r * 1664525u + 1013904223u; return (double)(*r >> 8) / 16777216.0; }
static void set_err(char *e, size_t n, const char *m) { if (e && n) snprintf(e, n, "%s", m ? m : ""); }

static int idle_clip(const BodyPack *pk) {
    size_t len = 0; const char *v = body_setting(pk, "motion_preview.IDLE", &len);
    char nm[160] = "";
    if (v) {
        const char *q = memchr(v, '"', len), *e = q ? memchr(q + 1, '"', len - (size_t)(q + 1 - v)) : NULL;
        if (e && (size_t)(e - q - 1) < sizeof nm) { memcpy(nm, q + 1, (size_t)(e - q - 1)); nm[e - q - 1] = '\0'; }
    }
    return nm[0] ? body_find_clip(pk, nm) : -1;
}

static void live_place(LiveApp *a, BodyFrame *fr, int track_off) {
    float tm[3] = { fr->arm_world[12], fr->arm_world[13], fr->arm_world[14] };
    if (a->in_place) {
        const float *rl = a->pk->info->rest_loc;
        float t[16] = { 1,0,0,0, 0,1,0,0, 0,0,1,0, rl[0],rl[1],rl[2],1 }, tmp[16];
        body_mat4_mul(tmp, a->pk->info->arm_parent, t);
        body_mat4_mul(fr->arm_world, tmp, a->pk->info->arm_rs);
    }
    fr->arm_world[14] -= a->ground;
    if (track_off) for (int k = 0; k < 3; k++) a->off[k] = tm[k] - fr->arm_world[12 + k];
}

static void frame_finish(const BodyPack *pk, BodyFrame *fr) { body_skin(pk, fr); body_attach_world(pk, fr); }

static void live_pre(LiveApp *a, const float *campos) {
    if (a->look_cam && campos) {
        float p[3] = { campos[0] + a->off[0], campos[1] + a->off[1], campos[2] + a->off[2] };
        motion_look_at(a->m, p);
    }
    if (a->blinks && a->t + 1e-9 >= a->next_blink) {
        int r = motion_blink(a->m);
        a->next_blink = a->t + (r == 0 ? 2.5 + 4.0 * urand(&a->brng) : 0.5);
    }
    if (a->mouth_on) {
        double tau = a->t - a->mouth_t0, ph = fmod(tau < 0.0 ? 0.0 : tau, 5.0 * MOUTH_SYL_S + MOUTH_REST_S);
        memset(a->mval, 0, sizeof(float) * a->pk->n_shapes);
        if (ph < 5.0 * MOUTH_SYL_S) {
            int v = (int)(ph / MOUTH_SYL_S); if (v > 4) v = 4;
            double s = sin(M_PI * (ph - v * MOUTH_SYL_S) / MOUTH_SYL_S); float env = (float)(s * s);
            for (uint32_t i = 0; i < a->pk->n_shapes; i++)
                if (a->mkey[i] >= 0) a->mval[i] = VOWEL_W[v][a->mkey[i]] * env;
        }
        motion_mouth(a->m, a->mval, 1);
    }
}

static void live_out(LiveApp *a) {
    motion_step(a->m, 0.0, &a->fr);
    if (!a->pu || (!a->sq_on && !a->gl_on)) return;
    if (!a->full.chan && body_frame_init(&a->full, a->pk) != 0) return;
    pupil_step(a->pu, a->m, 0.0, &a->full);
    for (int k = 0; k < 4; k++) {
        int b = a->eye[k]; if (b < 0) continue;
        float *d = a->fr.chan + 10 * b; const float *s = a->full.chan + 10 * b;
        if (a->gl_on) memcpy(d + 3, s + 3, 16);
        if (a->sq_on) memcpy(d + 7, s + 7, 12);
    }
    body_pose(a->pk, &a->fr);
}

static int ensure_skirt(LiveApp *a) {
    if (a->st_hand) return 1;
    if (a->sk_tried) return 0;
    a->sk_tried = 1;
    char e[256];
    a->st_hand = skirt_touch_create(a->pk, e, sizeof e);
    return a->st_hand != NULL;
}

static void app_skirt(LiveApp *a, double dt) {
    if ((!a->sk_hand && !a->sk_fore) || !a->st_hand) { a->fr.custom_pos = 0; a->sk_snap = 0; return; }
    a->fr.custom_pos = 1;
    if (dt <= 0.0 && a->sk_snap) {
        const uint32_t *pts; const float *disp;
        int n = skirt_touch_points(a->st_hand, &pts, &disp);
        skirt_touch_apply(a->st_hand, a->pk, &a->fr, 0.5);
        for (int i = 0; i < n; i++)
            for (int k = 0; k < 3; k++) a->fr.pos[3 * (size_t)pts[i] + k] -= disp[3 * (size_t)i + k];
        skirt_touch_apply(a->st_hand, a->pk, &a->fr, 0.5);
        a->sk_snap = 0;
        return;
    }
    skirt_touch_apply(a->st_hand, a->pk, &a->fr, dt);
    a->sk_snap = 0;
}

static void cam_put(LiveCam *c, const float x[5]) {
    c->o.yaw = x[0]; c->o.pitch = x[1]; c->o.zoom = r_clampf(x[2], 0.0f, 1.0f);
    c->o.pan[0] = x[3]; c->o.pan[1] = x[4];
}

static void cam_update_waist(LiveCam *c, double th, double aspect) {
    double df = c->o.dist_full, dc = c->o.dist_face, hb = c->top - c->sole;
    double zlo = c->sole + 0.50 * hb, zhi = c->top + 0.05 * hb;
    double asp = aspect > 0.0 ? aspect : 1.0;
    double dw = fmax((zhi - zlo) / (2.0 * th), c->fit_w / (0.9 * th * asp));
    c->zw = (dw > 0.0 && df > dc) ? r_clampf((float)(log(dw / df) / log(dc / df)), 0.0f, 1.0f) : 0.0f;
    double dist = (df > 0.0 && dc > 0.0) ? df * pow(dc / df, c->zw) : df;
    double k = (df > dc) ? (df - dist) / (df - dc) : 0.0;
    c->pw = (float)(0.5 * (zlo + zhi) - (c->o.center[2] + (c->o.face[2] - c->o.center[2]) * k));
}

static void cam_preset(LiveCam *c, double now, int which, double ease) {
    float cur[5] = { c->o.yaw, c->o.pitch, c->o.zoom, c->o.pan[0], c->o.pan[1] };
    float zc = r_clampf(which == ROBIN_CAM_FACE ? 1.0f : which == ROBIN_CAM_WAIST ? c->zw : 0.0f, 0.0f, 1.0f);
    float pan_y = (c->zw > 0.0f && c->zw < 1.0f)
        ? (zc <= c->zw ? c->pw * zc / c->zw : c->pw * (1.0f - zc) / (1.0f - c->zw)) : 0.0f;
    float to[5] = { which == ROBIN_CAM_BEHIND ? (float)M_PI : 0.0f, 0.0f, zc, 0.0f, pan_y };
    to[0] = cur[0] + (float)remainder(to[0] - cur[0], 2.0 * M_PI);
    if (ease <= 0.0) { cam_put(c, to); c->easing = 0; return; }
    memcpy(c->from, cur, sizeof cur); memcpy(c->to, to, sizeof to);
    c->t0 = now; c->dur = ease; c->easing = 1;
}

static void cam_view(LiveCam *c, const BodyPack *pk, const BodyFrame *fr, double aspect, double dt, DrawView *v) {
    DrawOrbit o = c->o;
    float alpha = dt > 0.0 ? (float)(1.0 - exp(-dt / 0.5)) : 0.0f, tgt[3] = {0, 0, 0};
    if (c->follow && c->head >= 0 && fr) {
        float m[16]; body_bone_world(pk, fr, c->head, m);
        for (int k = 0; k < 3; k++) tgt[k] = m[12 + k] - c->head0[k];
    }
    float s = r_clampf(o.zoom, 0.0f, 1.0f);
    for (int k = 0; k < 3; k++) { c->fo[k] += (tgt[k] - c->fo[k]) * alpha; o.center[k] += c->fo[k]*s; o.face[k] += c->fo[k]*s; }
    draw_view_orbit(pk, &o, aspect, v);
    v->floor = 1;
}

/* ------------------------------------------------------------------------------------------ */
/* Public API */

int live_app_init_ex(LiveApp *a, const BodyPack *pk, int in_place, int auto_blinks, int low_spec,
                     double aspect, char *err, size_t errlen) {
    BodyFrame fit = {0};
    memset(a, 0, sizeof *a);
    a->pk = pk; a->in_place = in_place; a->low_spec = low_spec != 0; a->cam.head = -1;
    for (int k = 0; k < 4; k++) a->eye[k] = -1;

    MotionConfig cfg; motion_config_default(&cfg);
    if (a->low_spec) {
        cfg.keep_out = 0;
        cfg.adapt = 0;
        cfg.max_catchup = 2;
    }
    if (!(a->m = motion_create(pk, &cfg, err, errlen))) goto fail;
    if (body_frame_init(&a->fr, pk) != 0 || body_frame_init(&fit, pk) != 0) { set_err(err, errlen, "out of memory"); goto fail; }

    MotionLimits lim; motion_limits(a->m, &lim);
    a->ground = (float)lim.ground_m;

    body_pose(pk, &fit); frame_finish(pk, &fit);
    DrawOrbit o = {0};
    if (draw_orbit_fit(pk, &fit, 1.0, &o) != 0) { set_err(err, errlen, "missing library camera or head bone"); goto fail; }
    a->sole = o.sole_z;

    int ic = idle_clip(pk);
    if (ic >= 0) body_sample(pk, ic, 0.0, fit.chan);
    body_pose(pk, &fit); live_place(a, &fit, 0); frame_finish(pk, &fit);

    double asp = aspect > 0.0 ? aspect : 1.0;
    draw_orbit_reset(&a->cam.o); draw_orbit_fit(pk, &fit, asp, &a->cam.o);
    a->cam.sole = a->cam.o.sole_z = a->sole;

    const float *A = fit.arm_world;
    double b[2] = { cos(a->cam.o.base_yaw), sin(a->cam.o.base_yaw) }, r[2] = { -b[1], b[0] }, mx = 0.0, mz = 0.0;
    a->top = -1e9f;
    for (uint32_t p = 0; p < pk->n_points; p++) {
        const float *q = fit.pos + 3 * (size_t)p;
        double wx = (double)A[0]*q[0] + (double)A[4]*q[1] + (double)A[8]*q[2] + A[12];
        double wy = (double)A[1]*q[0] + (double)A[5]*q[1] + (double)A[9]*q[2] + A[13];
        double wz = (double)A[2]*q[0] + (double)A[6]*q[1] + (double)A[10]*q[2] + A[14];
        if ((float)wz > a->top) a->top = (float)wz;
        double ax = fabs((wx - a->cam.o.center[0])*r[0] + (wy - a->cam.o.center[1])*r[1]), az = fabs(wz - a->cam.o.center[2]);
        if (ax > mx) mx = ax; if (az > mz) mz = az;
    }
    a->cam.top = a->top; a->cam.fit_w = (float)mx; a->cam.fit_h = (float)mz;

    DrawView tv; draw_view_orbit(pk, &a->cam.o, asp, &tv);
    double th = tv.tan_half_y > 0.0f ? tv.tan_half_y : 0.2, ky = 1.0 / (0.9 * th), kx = ky / asp;
    double d_rem = (double)a->cam.o.dist_full - fmax(mz * ky, mx * kx);
    a->cam.fit_d = d_rem > 0.0 ? (float)d_rem : 0.0f;
    cam_update_waist(&a->cam, th, asp);

    a->cam.head = body_find_bone(pk, "Bip001 Head");
    if (a->cam.head >= 0) { float m[16]; body_bone_world(pk, &fit, a->cam.head, m); memcpy(a->cam.head0, m + 12, 12); }
    body_frame_free(&fit);

    a->mkey = malloc(sizeof(int) * (pk->n_shapes + 1));
    a->mval = calloc(pk->n_shapes + 1, sizeof(float));
    a->face = malloc(sizeof(int) * (pk->n_clips + 1));
    if (!a->mkey || !a->mval || !a->face) { set_err(err, errlen, "out of memory"); goto fail; }
    for (uint32_t s = 0; s < pk->n_shapes; s++) {
        a->mkey[s] = -1;
        for (int k = 0; k < 5; k++) if (strcmp(body_str(pk, pk->shapes[s].name), MOUTH_KEYS[k]) == 0) a->mkey[s] = k;
    }
    for (uint32_t c = 0; c < pk->n_clips; c++)
        if (strncmp(body_str(pk, pk->clips[c].name), "Robin_Ani_Gal_Facial_", 21) == 0) a->face[a->n_face++] = (int)c;
    a->face_cur = a->n_face;

    a->brng = cfg.seed * 2654435761u + 777u;
    a->next_blink = 1.5 + 2.0 * urand(&a->brng);
    a->blinks = auto_blinks ? 1 : 0; a->look_cam = 1;

    char e[256];
    if ((a->pu = pupil_create(pk, a->m, 1, 1, e, sizeof e)) != NULL) {
        for (int k = 0; k < 4; k++) a->eye[k] = body_find_bone(pk, EYE_BONES[k]);
        a->pu_all = 1;
    }

    live_out(a); live_place(a, &a->fr, 1); frame_finish(pk, &a->fr);
    cam_view(&a->cam, pk, &a->fr, asp, 0.0, &a->view);
    a->th = a->view.tan_half_y; a->view.time = (float)a->t;
    a->dirty = a->repose = a->pose_dirty = 1;
    return 0;
fail:
    body_frame_free(&fit); live_app_free(a);
    return -1;
}

int live_app_init(LiveApp *a, const BodyPack *pk, int in_place, int auto_blinks,
                  double aspect, char *err, size_t errlen) {
    return live_app_init_ex(a, pk, in_place, auto_blinks, 0, aspect, err, errlen);
}

void live_app_free(LiveApp *a) {
    if (!a) return;
    skirt_touch_free(a->st_hand); skirt_touch_free(a->st_fore); free(a->sk_save);
    pupil_destroy(a->pu); if (a->m) motion_destroy(a->m);
    body_frame_free(&a->fr); body_frame_free(&a->full);
    free(a->mkey); free(a->mval); free(a->face);
    memset(a, 0, sizeof *a);
}

void live_app_resize(LiveApp *a, double aspect) {
    if (!a || !a->pk) return;
    double asp = aspect > 0.0 ? aspect : 1.0;
    DrawOrbit t = a->cam.o; draw_orbit_reset(&t);
    DrawView v; draw_view_orbit(a->pk, &t, asp, &v);
    double th = v.tan_half_y > 0.0f ? v.tan_half_y : 0.2, ky = 1.0 / (0.9 * th), kx = ky / asp;
    a->cam.o.dist_full = (float)(a->cam.fit_d + fmax(a->cam.fit_h * ky, a->cam.fit_w * kx));
    a->cam.o.dist_face = (float)(0.16 / (th * fmin(1.0, asp)));
    cam_update_waist(&a->cam, th, asp);
    a->dirty = 1;
}

int live_app_step(LiveApp *a, double dt, double aspect) {
    if (!a || !a->pk || !a->m) return 0;
    double clamped = r_clampd(dt, 0.0, 0.25);
    a->cam_t += clamped;
    if (a->paused && !a->dirty && !a->cam.easing) return 0;

    double motion_dt = a->paused ? 0.0 : clamped, asp = aspect > 0.0 ? aspect : 1.0;
    if (a->cam.easing) {
        double u = (a->cam_t - a->cam.t0) / a->cam.dur;
        if (u >= 1.0) { cam_put(&a->cam, a->cam.to); a->cam.easing = 0; }
        else {
            if (u < 0.0) u = 0.0;
            float s = (float)(u * u * (3.0 - 2.0 * u)), x[5];
            for (int i = 0; i < 5; i++) x[i] = a->cam.from[i] + (a->cam.to[i] - a->cam.from[i]) * s;
            cam_put(&a->cam, x);
        }
    }
    DrawView v; cam_view(&a->cam, a->pk, &a->fr, asp, motion_dt, &v);
    a->th = v.tan_half_y;

    int need_pose = (motion_dt > 0.0) || a->repose;
    if (motion_dt > 0.0) {
        live_pre(a, v.cam + 12);
        if (a->pu_all) { pupil_step(a->pu, a->m, motion_dt, NULL); live_out(a); }
        else pupil_step(a->pu, a->m, motion_dt, &a->fr);
        a->steps++; a->t += motion_dt;
        live_place(a, &a->fr, 1);
    } else if (a->repose && a->steps > 0) {
        live_out(a); live_place(a, &a->fr, 1);
    }
    a->repose = 0;
    if (need_pose) { frame_finish(a->pk, &a->fr); app_skirt(a, motion_dt); }
    a->pose_dirty = need_pose;
    v.time = (float)a->t; a->view = v; a->dirty = 0;
    return 1;
}

void live_app_orbit_delta(LiveApp *a, float dx_px, float dy_px) {
    if (!a) return;
    a->cam.easing = 0;
    a->cam.o.yaw = fmodf(a->cam.o.yaw - dx_px * ORBIT_RAD_PER_PX, 2.0f * (float)M_PI);
    a->cam.o.pitch = r_clampf(a->cam.o.pitch + dy_px * ORBIT_RAD_PER_PX, -85.0f*(float)M_PI/180.0f, 85.0f*(float)M_PI/180.0f);
    a->dirty = 1;
}

void live_app_pan_delta(LiveApp *a, float dx_px, float dy_px, int viewport_h) {
    if (!a) return;
    DrawOrbit *o = &a->cam.o; a->cam.easing = 0;
    float dist = o->dist_full * powf(o->dist_face / o->dist_full, r_clampf(o->zoom, 0.0f, 1.0f));
    float mpp = 2.0f * dist * (a->th > 0.0f ? a->th : 0.2f) / (float)(viewport_h > 0 ? viewport_h : 1);
    o->pan[0] -= dx_px * mpp; o->pan[1] += dy_px * mpp; a->dirty = 1;
}

void live_app_zoom_delta(LiveApp *a, float notches) {
    if (!a) return;
    a->cam.easing = 0; a->cam.o.zoom = r_clampf(a->cam.o.zoom + notches * ZOOM_PER_NOTCH, 0.0f, 1.0f); a->dirty = 1;
}

void live_app_preset(LiveApp *a, int p) {
    if (!a || p < 0 || p > 3) return;
    cam_preset(&a->cam, a->cam_t, p, CAM_EASE_S); a->dirty = 1;
}

void live_app_mood(LiveApp *a, int m) {
    if (!a || !a->m || m < 0 || m > 6) return;
    motion_request_mood(a->m, MOOD_KEYS[m], 2.0); a->dirty = 1;
}

void live_app_gesture_play(LiveApp *a, int hold) {
    if (!a || !a->m || motion_set_count(a->m) <= 0) return;
    motion_request(a->m, motion_set_name(a->m, a->sel), hold ? -1.0 : 2.0); a->dirty = 1;
}

void live_app_key(LiveApp *a, int key, int shift_down) {
    if (!a || !a->m) return;
    int nset = motion_set_count(a->m);
    switch (key) {
    case ROBIN_KEY_ESC: a->closed = 1; return;
    case ROBIN_KEY_LEFT: case ROBIN_KEY_RIGHT:
        if (nset > 0) a->sel = ((a->sel + (key == ROBIN_KEY_RIGHT ? 1 : -1)) % nset + nset) % nset; break;
    case ROBIN_KEY_ENTER: case ROBIN_KEY_G:
        if (nset > 0) motion_request(a->m, motion_set_name(a->m, a->sel), shift_down ? -1.0 : 2.0); break;
    case ROBIN_KEY_U: motion_release(a->m); break;
    case ROBIN_KEY_SPACE: case ROBIN_KEY_P: a->paused = !a->paused; break;
    case ROBIN_KEY_H: case ROBIN_KEY_J: {
        if (!ensure_skirt(a)) break;
        int was_on = a->sk_hand || a->sk_fore;
        if (key == ROBIN_KEY_H) { a->sk_hand = !a->sk_hand; a->sk_fore = a->sk_fore && a->sk_hand; }
        else {
            if (!a->sk_fore && skirt_touch_forearm(a->st_hand, 1) != 0) break;
            a->sk_fore = !a->sk_fore; a->sk_hand = a->sk_hand || a->sk_fore;
        }
        if (!was_on && (a->sk_hand || a->sk_fore)) skirt_touch_reset(a->st_hand);
        skirt_touch_forearm(a->st_hand, a->sk_fore);
        a->sk_snap = 1; a->repose = 1; break;
    }
    case ROBIN_KEY_K: case ROBIN_KEY_O:
        if (!a->pu_all) break;
        a->sq_on ^= (key == ROBIN_KEY_K); a->gl_on ^= (key == ROBIN_KEY_O); a->repose = 1; break;
    case ROBIN_KEY_1: case ROBIN_KEY_2: case ROBIN_KEY_3: case ROBIN_KEY_4:
    case ROBIN_KEY_5: case ROBIN_KEY_6: case ROBIN_KEY_7:
        motion_request_mood(a->m, MOOD_KEYS[key - ROBIN_KEY_1], 2.0); break;
    case ROBIN_KEY_BACKSPACE: case ROBIN_KEY_X: motion_interrupt(a->m); break;
    case ROBIN_KEY_I: motion_idle(a->m); break;
    case ROBIN_KEY_L: a->look_cam = !a->look_cam; if (!a->look_cam) motion_look_at(a->m, NULL); break;
    case ROBIN_KEY_B: motion_blink(a->m); break;
    case ROBIN_KEY_A: a->blinks = !a->blinks; a->next_blink = a->t + 1.0; break;
    case ROBIN_KEY_F:
        if (a->n_face) {
            a->face_cur = (a->face_cur + 1) % (a->n_face + 1);
            motion_face(a->m, a->face_cur < a->n_face ? body_str(a->pk, a->pk->clips[a->face[a->face_cur]].name) : NULL, -1, -1);
        } break;
    case ROBIN_KEY_M: a->mouth_on = !a->mouth_on; a->mouth_t0 = a->t; if (!a->mouth_on) motion_mouth(a->m, NULL, 0); break;
    case ROBIN_KEY_T: a->cam.follow = !a->cam.follow; break;
    case ROBIN_KEY_F1: case ROBIN_KEY_F2: case ROBIN_KEY_F3: case ROBIN_KEY_F4:
        cam_preset(&a->cam, a->cam_t, key - ROBIN_KEY_F1, CAM_EASE_S); break;
    case ROBIN_KEY_HOME: case ROBIN_KEY_R: case ROBIN_KEY_0: draw_orbit_reset(&a->cam.o); a->cam.easing = 0; break;
    default: return;
    }
    a->dirty = 1;
}

void live_app_status_text(const LiveApp *a, char *buf, size_t cap) {
    static const char *const PH[5] = {"idle", "start", "loop", "end", "once"};
    if (!buf || !cap) return;
    if (!a || !a->m) { buf[0] = '\0'; return; }
    MotionStatus st; motion_status(a->m, &st);
    const char *fn = a->face_cur < a->n_face ? body_str(a->pk, a->pk->clips[a->face[a->face_cur]].name) + 21 : "off";
    snprintf(buf, cap,
             "Robin live%s | skirt hand %s, forearm %s | eye squash %s, glance %s | %s %s | next: %s | look %s | blinks %s | follow %s | face %s%s",
             a->paused ? " - PAUSED" : "", a->sk_hand ? "on" : "off", a->sk_fore ? "on" : "off",
             a->sq_on ? "on" : "off", a->gl_on ? "on" : "off",
             st.set[0] ? st.set : "idle", (st.phase >= 0 && st.phase < 5) ? PH[st.phase] : "?",
             live_app_selected_gesture(a), a->look_cam ? "on" : "off", a->blinks ? "auto" : "off",
             a->cam.follow ? "on" : "off", fn, a->mouth_on ? " | mouth test" : "");
}

int live_app_gesture_count(const LiveApp *a) { return (a && a->m) ? motion_set_count(a->m) : 0; }
const char *live_app_gesture_name(const LiveApp *a, int idx) {
    if (!a || !a->m) return "";
    int n = motion_set_count(a->m);
    return (idx >= 0 && idx < n) ? motion_set_name(a->m, idx) : "";
}
const char *live_app_selected_gesture(const LiveApp *a) { return live_app_gesture_name(a, a ? a->sel : 0); }
void live_app_select_gesture(LiveApp *a, int idx) {
    if (!a || !a->m) return;
    int n = motion_set_count(a->m); if (n <= 0) return;
    a->sel = ((idx % n) + n) % n; a->dirty = 1;
}
