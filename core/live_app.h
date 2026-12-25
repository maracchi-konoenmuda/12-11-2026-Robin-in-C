/* live_app.h: portable pure-C11 live character controller (zero OS/GPU deps). */
#ifndef ROBIN_LIVE_APP_H
#define ROBIN_LIVE_APP_H

#include <stddef.h>
#include <stdint.h>
#include "body.h"
#include "motion.h"
#include "skirt_touch.h"
#include "pupil.h"
#include "geom.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum RobinKey {
    ROBIN_KEY_NONE = 0,
    ROBIN_KEY_ESC, ROBIN_KEY_LEFT, ROBIN_KEY_RIGHT, ROBIN_KEY_ENTER,
    ROBIN_KEY_G, ROBIN_KEY_U, ROBIN_KEY_SPACE, ROBIN_KEY_P,
    ROBIN_KEY_H, ROBIN_KEY_J, ROBIN_KEY_K, ROBIN_KEY_O,
    ROBIN_KEY_1, ROBIN_KEY_2, ROBIN_KEY_3, ROBIN_KEY_4,
    ROBIN_KEY_5, ROBIN_KEY_6, ROBIN_KEY_7,
    ROBIN_KEY_BACKSPACE, ROBIN_KEY_X, ROBIN_KEY_I, ROBIN_KEY_L,
    ROBIN_KEY_B, ROBIN_KEY_A, ROBIN_KEY_F, ROBIN_KEY_M, ROBIN_KEY_T,
    ROBIN_KEY_F1, ROBIN_KEY_F2, ROBIN_KEY_F3, ROBIN_KEY_F4,
    ROBIN_KEY_HOME, ROBIN_KEY_R, ROBIN_KEY_0
} RobinKey;

enum { ROBIN_CAM_FULL = 0, ROBIN_CAM_WAIST = 1, ROBIN_CAM_FACE = 2, ROBIN_CAM_BEHIND = 3 };

typedef struct LiveCam {
    DrawOrbit o;
    float sole, top, zw, pw, fit_w, fit_h, fit_d;
    float from[5], to[5], fo[3], head0[3];
    double t0, dur;
    int easing, follow, head;
} LiveCam;

typedef struct LiveApp {
    const BodyPack *pk;
    Motion *m;
    Pupil *pu;
    BodyFrame fr, full;           /* fr: active pose; full: lazily allocated if eye switches on */
    DrawView view;
    LiveCam cam;
    float sole, top, ground, th, off[3];
    int in_place, look_cam, blinks, mouth_on;
    uint32_t brng;
    double t, cam_t, next_blink, mouth_t0;
    long steps;
    int *mkey, *face, n_face, face_cur;
    float *mval, *sk_save;
    int pu_all, sq_on, gl_on, eye[4];
    SkirtTouch *st_hand, *st_fore;
    int sk_hand, sk_fore, sk_tried, sk_snap, low_spec, sel, paused, dirty, closed, repose;
    int pose_dirty;               /* 1 when fr->pos changed; 0 on camera-only redraw while paused */
} LiveApp;

int live_app_init(LiveApp *a, const BodyPack *pk, int in_place, int auto_blinks,
                  double aspect, char *err, size_t errlen);
int live_app_init_ex(LiveApp *a, const BodyPack *pk, int in_place, int auto_blinks, int low_spec,
                     double aspect, char *err, size_t errlen);
void live_app_free(LiveApp *a);
void live_app_resize(LiveApp *a, double aspect);
int live_app_step(LiveApp *a, double dt, double aspect);
void live_app_key(LiveApp *a, int key, int shift_down);
void live_app_orbit_delta(LiveApp *a, float dx_px, float dy_px);
void live_app_pan_delta(LiveApp *a, float dx_px, float dy_px, int viewport_h);
void live_app_zoom_delta(LiveApp *a, float notches);
void live_app_preset(LiveApp *a, int preset_0_to_3);
void live_app_mood(LiveApp *a, int mood_0_to_6);
void live_app_gesture_play(LiveApp *a, int hold_forever);
void live_app_status_text(const LiveApp *a, char *buf, size_t cap);
const char *live_app_selected_gesture(const LiveApp *a);
int live_app_gesture_count(const LiveApp *a);
const char *live_app_gesture_name(const LiveApp *a, int idx);
void live_app_select_gesture(LiveApp *a, int idx);

#ifdef __cplusplus
}
#endif
#endif
