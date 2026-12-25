/* draw_gl.c: Universal adaptive OpenGL 3.3 Core / OpenGL ES 3.0 / WebGL2 renderer for Robin. */
#include <math.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "draw_gl.h"
#include "shaders/robin_gl_shaders.h"

#define ROBIN_MAX_TEX 64
#define ROBIN_MAX_MAT 16
#define ROBIN_MAX_GPU_BONES 320
#define ROBIN_FILTER_RADIUS 1.5f

#if defined(__EMSCRIPTEN__) || defined(__ANDROID__) || defined(__OHOS__)
  #include <GLES3/gl3.h>
  #define ROBIN_GL_ES 1
  #define ROBIN_GL_NEED_LOADER 0
#elif defined(__APPLE__)
  #include <TargetConditionals.h>
  #if TARGET_OS_IPHONE
    #include <OpenGLES/ES3/gl.h>
    #define ROBIN_GL_ES 1
  #else
    #include <OpenGL/gl3.h>
    #define ROBIN_GL_ES 0
  #endif
  #define ROBIN_GL_NEED_LOADER 0
#else
  #define ROBIN_GL_ES 0
  #define ROBIN_GL_NEED_LOADER 1
  #if defined(_WIN32)
    #define WIN32_LEAN_AND_MEAN
    #ifndef NOMINMAX
      #define NOMINMAX
    #endif
    #include <windows.h>
    #define ROBIN_GL_API APIENTRY
  #else
    #define ROBIN_GL_API
  #endif
  typedef unsigned int GLenum, GLbitfield, GLuint; typedef unsigned char GLboolean, GLubyte;
  typedef int GLint, GLsizei; typedef float GLfloat; typedef double GLdouble; typedef char GLchar;
  typedef ptrdiff_t GLintptr, GLsizeiptr;
  enum {
      GL_FALSE=0, GL_TRUE=1, GL_NONE=0, GL_NO_ERROR=0, GL_ZERO=0, GL_ONE=1, GL_TRIANGLES=0x0004, GL_LESS=0x0201,
      GL_ONE_MINUS_SRC_ALPHA=0x0303, GL_FRONT=0x0404, GL_BACK=0x0405, GL_CCW=0x0901, GL_CULL_FACE=0x0B44,
      GL_DEPTH_TEST=0x0B71, GL_BLEND=0x0BE2, GL_UNPACK_ALIGNMENT=0x0CF5, GL_MAX_TEXTURE_SIZE=0x0D33,
      GL_TEXTURE_2D=0x0DE1, GL_UNSIGNED_BYTE=0x1401, GL_SHORT=0x1402, GL_UNSIGNED_SHORT=0x1403, GL_UNSIGNED_INT=0x1405,
      GL_FLOAT=0x1406, GL_HALF_FLOAT=0x140B, GL_DEPTH_COMPONENT=0x1902, GL_RGB=0x1907, GL_RGBA=0x1908,
      GL_VENDOR=0x1F00, GL_RENDERER=0x1F01, GL_EXTENSIONS=0x1F03, GL_NEAREST=0x2600, GL_LINEAR=0x2601,
      GL_LINEAR_MIPMAP_NEAREST=0x2701, GL_LINEAR_MIPMAP_LINEAR=0x2703, GL_TEXTURE_MAG_FILTER=0x2800, GL_TEXTURE_MIN_FILTER=0x2801,
      GL_TEXTURE_WRAP_S=0x2802, GL_TEXTURE_WRAP_T=0x2803, GL_REPEAT=0x2901, GL_RGBA8=0x8058,
      GL_CLAMP_TO_EDGE=0x812F, GL_TEXTURE_MAX_LEVEL=0x813D, GL_DEPTH_COMPONENT16=0x81A5, GL_DEPTH_COMPONENT24=0x81A6,
      GL_NUM_EXTENSIONS=0x821D, GL_TEXTURE0=0x84C0, GL_RGBA16F=0x881A, GL_TEXTURE_COMPARE_MODE=0x884C,
      GL_ARRAY_BUFFER=0x8892, GL_ELEMENT_ARRAY_BUFFER=0x8893, GL_STREAM_DRAW=0x88E0, GL_STATIC_DRAW=0x88E4,
      GL_DYNAMIC_DRAW=0x88E8, GL_UNIFORM_BUFFER=0x8A11, GL_FRAGMENT_SHADER=0x8B30, GL_VERTEX_SHADER=0x8B31,
      GL_COMPILE_STATUS=0x8B81, GL_LINK_STATUS=0x8B82, GL_R11F_G11F_B10F=0x8C3A,
      GL_UNSIGNED_INT_10F_11F_11F_REV=0x8C3B, GL_SRGB8_ALPHA8=0x8C43, GL_READ_FRAMEBUFFER=0x8CA8,
      GL_DRAW_FRAMEBUFFER=0x8CA9, GL_FRAMEBUFFER_COMPLETE=0x8CD5, GL_COLOR_ATTACHMENT0=0x8CE0,
      GL_DEPTH_ATTACHMENT=0x8D00, GL_FRAMEBUFFER=0x8D40, GL_RENDERBUFFER=0x8D41, GL_MAX_SAMPLES=0x8D57,
      GL_DEPTH_BUFFER_BIT=0x0100, GL_COLOR_BUFFER_BIT=0x4000
  };
  #define GL_INVALID_INDEX 0xFFFFFFFFu
  #define ROBIN_GL_PROCS(X) \
      X(void,Enable,(GLenum)) X(void,Disable,(GLenum)) X(void,Clear,(GLbitfield)) X(void,ClearColor,(GLfloat,GLfloat,GLfloat,GLfloat)) \
      X(void,ClearDepth,(GLdouble)) X(void,Viewport,(GLint,GLint,GLsizei,GLsizei)) X(void,DepthFunc,(GLenum)) X(void,DepthMask,(GLboolean)) \
      X(void,FrontFace,(GLenum)) X(void,CullFace,(GLenum)) X(void,BlendFunc,(GLenum,GLenum)) X(void,ColorMask,(GLboolean,GLboolean,GLboolean,GLboolean)) \
      X(void,PixelStorei,(GLenum,GLint)) X(void,GetIntegerv,(GLenum,GLint*)) X(void,GetFloatv,(GLenum,GLfloat*)) X(GLenum,GetError,(void)) \
      X(const GLubyte*,GetString,(GLenum)) X(const GLubyte*,GetStringi,(GLenum,GLuint)) X(void,GenBuffers,(GLsizei,GLuint*)) \
      X(void,DeleteBuffers,(GLsizei,const GLuint*)) X(void,BindBuffer,(GLenum,GLuint)) X(void,BufferData,(GLenum,GLsizeiptr,const void*,GLenum)) \
      X(void,BufferSubData,(GLenum,GLintptr,GLsizeiptr,const void*)) X(void,BindBufferBase,(GLenum,GLuint,GLuint)) \
      X(void,GenVertexArrays,(GLsizei,GLuint*)) X(void,DeleteVertexArrays,(GLsizei,const GLuint*)) X(void,BindVertexArray,(GLuint)) \
      X(void,EnableVertexAttribArray,(GLuint)) X(void,VertexAttribPointer,(GLuint,GLint,GLenum,GLboolean,GLsizei,const void*)) \
      X(void,GenTextures,(GLsizei,GLuint*)) X(void,DeleteTextures,(GLsizei,const GLuint*)) X(void,ActiveTexture,(GLenum)) \
      X(void,BindTexture,(GLenum,GLuint)) X(void,TexImage2D,(GLenum,GLint,GLint,GLsizei,GLsizei,GLint,GLenum,GLenum,const void*)) \
      X(void,TexParameteri,(GLenum,GLenum,GLint)) X(void,TexParameterf,(GLenum,GLenum,GLfloat)) X(void,GenerateMipmap,(GLenum)) \
      X(void,GenSamplers,(GLsizei,GLuint*)) X(void,DeleteSamplers,(GLsizei,const GLuint*)) X(void,BindSampler,(GLuint,GLuint)) \
      X(void,SamplerParameteri,(GLuint,GLenum,GLint)) X(void,SamplerParameterf,(GLuint,GLenum,GLfloat)) \
      X(void,GenFramebuffers,(GLsizei,GLuint*)) X(void,DeleteFramebuffers,(GLsizei,const GLuint*)) X(void,BindFramebuffer,(GLenum,GLuint)) \
      X(void,FramebufferTexture2D,(GLenum,GLenum,GLenum,GLuint,GLint)) X(void,FramebufferRenderbuffer,(GLenum,GLenum,GLenum,GLuint)) \
      X(GLenum,CheckFramebufferStatus,(GLenum)) X(void,DrawBuffers,(GLsizei,const GLenum*)) X(void,ReadBuffer,(GLenum)) \
      X(void,BlitFramebuffer,(GLint,GLint,GLint,GLint,GLint,GLint,GLint,GLint,GLbitfield,GLenum)) \
      X(void,GenRenderbuffers,(GLsizei,GLuint*)) X(void,DeleteRenderbuffers,(GLsizei,const GLuint*)) X(void,BindRenderbuffer,(GLenum,GLuint)) \
      X(void,RenderbufferStorage,(GLenum,GLenum,GLsizei,GLsizei)) X(void,RenderbufferStorageMultisample,(GLenum,GLsizei,GLenum,GLsizei,GLsizei)) \
      X(GLuint,CreateShader,(GLenum)) X(void,DeleteShader,(GLuint)) X(void,ShaderSource,(GLuint,GLsizei,const GLchar*const*,const GLint*)) \
      X(void,CompileShader,(GLuint)) X(void,GetShaderiv,(GLuint,GLenum,GLint*)) X(void,GetShaderInfoLog,(GLuint,GLsizei,GLsizei*,GLchar*)) \
      X(GLuint,CreateProgram,(void)) X(void,DeleteProgram,(GLuint)) X(void,AttachShader,(GLuint,GLuint)) X(void,LinkProgram,(GLuint)) \
      X(void,GetProgramiv,(GLuint,GLenum,GLint*)) X(void,GetProgramInfoLog,(GLuint,GLsizei,GLsizei*,GLchar*)) X(void,UseProgram,(GLuint)) \
      X(GLint,GetUniformLocation,(GLuint,const GLchar*)) X(GLuint,GetUniformBlockIndex,(GLuint,const GLchar*)) \
      X(void,UniformBlockBinding,(GLuint,GLuint,GLuint)) X(void,Uniform1i,(GLint,GLint)) X(void,Uniform4f,(GLint,GLfloat,GLfloat,GLfloat,GLfloat)) \
      X(void,DrawElements,(GLenum,GLsizei,GLenum,const void*)) X(void,DrawArrays,(GLenum,GLint,GLsizei))
  #define X_DECL(r, n, a) static r (ROBIN_GL_API *gl##n) a;
  ROBIN_GL_PROCS(X_DECL)
  #undef X_DECL
  static int gl_load_procs(RobinGlGetProc loader)
  {
      if (!loader) return -1;
      int ok = 1;
  #if defined(_WIN32)
      static HMODULE gl32 = NULL; if (!gl32) gl32 = LoadLibraryA("opengl32.dll");
    #define _WIN32_GL_FB(nm, p) if (!(p) || (uintptr_t)(p) <= 3 || (p) == (void *)(intptr_t)-1) { \
        FARPROC fp_ = gl32 ? GetProcAddress(gl32, nm) : NULL; (p) = NULL; if (fp_) memcpy(&(p), &fp_, sizeof(p)); }
  #else
    #define _WIN32_GL_FB(nm, p)
  #endif
  #define X_LOAD(r, n, a) do { void *p_ = loader("gl" #n); _WIN32_GL_FB("gl" #n, p_) memcpy(&gl##n, &p_, sizeof(gl##n)); if (!p_) ok = 0; } while (0);
      ROBIN_GL_PROCS(X_LOAD)
  #undef _WIN32_GL_FB
  #undef X_LOAD
      return ok ? 0 : -1;
  }
#endif

#ifndef GL_TEXTURE_MAX_ANISOTROPY_EXT
  #define GL_TEXTURE_MAX_ANISOTROPY_EXT     0x84FE
  #define GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT 0x84FF
#endif
#ifndef GL_R11F_G11F_B10F
  #define GL_R11F_G11F_B10F                 0x8C3A
  #define GL_UNSIGNED_INT_10F_11F_11F_REV   0x8C3B
#endif
#if ROBIN_GL_ES
  #define CLEAR_DEPTH_1() glClearDepthf(1.0f)
#else
  #define CLEAR_DEPTH_1() glClearDepth(1.0)
#endif

enum {
    P_SHADOW, P_FLOOR, P_BODY, P_FACE, P_EYE, P_OUTLINE, P_RESOLVE,
    P_SHADOW_SK, P_BODY_SK, P_FACE_SK, P_EYE_SK, P_OUTLINE_SK,
    P_BODY_ECO, P_OUTLINE_ECO,
    P_COUNT
};

typedef struct SkinVert {
    int16_t nrm[4], tan[4], sdir[4];
    uint16_t bidx[4], bwgt[4];
} SkinVert;
_Static_assert(sizeof(SkinVert) == 40, "SkinVert layout");

struct DrawGL {
    GeomScene sc; RobinGpuCaps caps; RobinGpuProfile profile;
    int w, h, n_tex, has_vb, vb_has_shell, has_gpu_skin, has_gpu_bones, shapes_valid, shadow_valid;
    uint32_t shadow_frame;
    float last_light[3], *dyn_cpu, *bones_cpu, *last_shapes, *shape_pts, *shape_verts;
    uint32_t n_verts, n_shell_idx, max_sh_pts, max_sh_verts;
    GLuint vao[3], vao_gpu[2], vb_static, vb_dyn, vb_skin, vb_pos, ib, ib_shell, ubo_frame, ubo_bones, ubo_mats[ROBIN_MAX_MAT];
    GLuint tex[ROBIN_MAX_TEX], tex_white, tex_neutral, samp_lin, samp_lin_bilerp, samp_lin_nomip, samp_nearest, samp_shadow, sh[19], prog[P_COUNT];
    uint8_t tex_external[ROBIN_MAX_TEX], tex_has_mip[ROBIN_MAX_TEX];
    GLint loc_taps_body, loc_taps_outline, loc_outline_is_face, loc_resolve;
    GLint loc_taps_body_sk, loc_taps_outline_sk, loc_outline_is_face_sk, loc_srgb[P_COUNT];
    GLuint shadow_fbo, shadow_tex, msaa_fbo, msaa_color_rb, msaa_depth_rb, resolve_fbo, resolve_tex, resolve_depth_rb;
};

static void set_err(char *err, size_t n, const char *fmt, ...)
{
    if (!err || !n) return;
    va_list ap; va_start(ap, fmt); vsnprintf(err, n, fmt, ap); va_end(ap);
}

static int has_gl_ext(const char *ext)
{
    GLint n = 0; glGetIntegerv(GL_NUM_EXTENSIONS, &n);
    for (GLint i = 0; i < n; i++) {
        const char *e = (const char *)glGetStringi(GL_EXTENSIONS, (GLuint)i);
        if (e && !strcmp(e, ext)) return 1;
    }
    return 0;
}

static void probe_gpu_caps(RobinGpuCaps *c, int host_flags)
{
    memset(c, 0, sizeof *c);
    c->host_flags = host_flags;
    const char *v = NULL, *r = NULL;
#ifdef __EMSCRIPTEN__
    while (glGetError() != GL_NO_ERROR) {}
    v = (const char *)glGetString(0x9245); /* GL_UNMASKED_VENDOR_WEBGL */
    r = (const char *)glGetString(0x9246); /* GL_UNMASKED_RENDERER_WEBGL */
    while (glGetError() != GL_NO_ERROR) {}
#endif
    if (!v || !v[0]) v = (const char *)glGetString(GL_VENDOR);
    if (!r || !r[0]) r = (const char *)glGetString(GL_RENDERER);
    if (v) snprintf(c->vendor, sizeof c->vendor, "%s", v);
    if (r) snprintf(c->renderer, sizeof c->renderer, "%s", r);
    GLint ms = 0, mt = 2048; glGetIntegerv(GL_MAX_SAMPLES, &ms); glGetIntegerv(GL_MAX_TEXTURE_SIZE, &mt);
    c->max_samples = (int)ms; c->max_tex_size = (int)mt;
#if ROBIN_GL_ES
    int cbf = has_gl_ext("GL_EXT_color_buffer_float") || has_gl_ext("EXT_color_buffer_float");
    c->has_r11f_rt = cbf;
    c->has_rgba16f_rt = cbf || has_gl_ext("GL_EXT_color_buffer_half_float") || has_gl_ext("EXT_color_buffer_half_float");
#else
    c->has_r11f_rt = c->has_rgba16f_rt = 1;
#endif
    c->has_aniso = has_gl_ext("GL_EXT_texture_filter_anisotropic") || has_gl_ext("EXT_texture_filter_anisotropic") ||
                   has_gl_ext("GL_ARB_texture_filter_anisotropic");
    c->max_aniso = 1.0f;
    if (c->has_aniso) { GLfloat ma = 1.0f; glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT, &ma); c->max_aniso = ma >= 1.0f ? (float)ma : 1.0f; }
    robin_gpu_classify(c);
}

static GLuint compile_sh(GLenum type, const char *const *parts, int n, const char *lbl, char *err, size_t el)
{
    GLuint sh = glCreateShader(type);
    if (!sh) { set_err(err, el, "glCreateShader %s", lbl); return 0; }
    glShaderSource(sh, n, parts, NULL); glCompileShader(sh);
    GLint ok = 0; glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[512]; GLsizei len = 0; glGetShaderInfoLog(sh, (GLsizei)sizeof log, &len, log);
        log[sizeof log - 1] = '\0'; set_err(err, el, "shader %s: %s", lbl, log); glDeleteShader(sh); return 0;
    }
    return sh;
}

static GLuint link_prog(GLuint vs, GLuint fs, const char *lbl, char *err, size_t el)
{
    static const char *const SAMP[11] = { "t_main","t_light","t_other","t_other2","t_mc0","t_mc1","t_mc2","t_mc3","t_mc4","t_shadow","t_color" };
    GLuint p = glCreateProgram();
    if (!p) { set_err(err, el, "glCreateProgram %s", lbl); return 0; }
    glAttachShader(p, vs); glAttachShader(p, fs); glLinkProgram(p);
    GLint ok = 0; glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[512]; GLsizei len = 0; glGetProgramInfoLog(p, (GLsizei)sizeof log, &len, log);
        log[sizeof log - 1] = '\0'; set_err(err, el, "program %s: %s", lbl, log); glDeleteProgram(p); return 0;
    }
    GLuint bi = glGetUniformBlockIndex(p, "Frame"); if (bi != GL_INVALID_INDEX) glUniformBlockBinding(p, bi, 0);
    bi = glGetUniformBlockIndex(p, "Mat");          if (bi != GL_INVALID_INDEX) glUniformBlockBinding(p, bi, 1);
    bi = glGetUniformBlockIndex(p, "Bones");        if (bi != GL_INVALID_INDEX) glUniformBlockBinding(p, bi, 2);
    glUseProgram(p);
    for (int i = 0; i < 11; i++) { GLint l = glGetUniformLocation(p, SAMP[i]); if (l >= 0) glUniform1i(l, i == 10 ? 0 : i); }
    glUseProgram(0);
    return p;
}

static int ensure_program(DrawGL *d, int p, char *err, size_t el)
{
    if (p < 0 || p >= P_COUNT) return -1;
    if (d->prog[p]) return 0;
#if ROBIN_GL_ES
    const char *h = ROBIN_GL_HDR_ES3;
#else
    const char *h = ROBIN_GL_HDR_GL33;
#endif
    const struct { GLenum t; int n; const char *lbl; const char *p[5]; } S[19] = {
        {GL_VERTEX_SHADER,   4, "vs_surf",    {h, ROBIN_GL_UBO_FRAME, ROBIN_GL_VS_ATTRIBS, ROBIN_GL_VS_SURFACE, NULL}},
        {GL_VERTEX_SHADER,   4, "vs_shell",   {h, ROBIN_GL_UBO_FRAME, ROBIN_GL_VS_ATTRIBS, ROBIN_GL_VS_SHELL, NULL}},
        {GL_VERTEX_SHADER,   4, "vs_shad",    {h, ROBIN_GL_UBO_FRAME, ROBIN_GL_VS_ATTRIBS, ROBIN_GL_VS_SHADOW, NULL}},
        {GL_VERTEX_SHADER,   3, "vs_floor",   {h, ROBIN_GL_UBO_FRAME, ROBIN_GL_VS_FLOOR, NULL, NULL}},
        {GL_VERTEX_SHADER,   2, "vs_full",    {h, ROBIN_GL_VS_FULL, NULL, NULL, NULL}},
        {GL_FRAGMENT_SHADER, 5, "fs_body",    {h, ROBIN_GL_UBO_FRAME, ROBIN_GL_FS_COMMON_A, ROBIN_GL_FS_COMMON_B, ROBIN_GL_FS_BODY}},
        {GL_FRAGMENT_SHADER, 5, "fs_face",    {h, ROBIN_GL_UBO_FRAME, ROBIN_GL_FS_COMMON_A, ROBIN_GL_FS_COMMON_B, ROBIN_GL_FS_FACE}},
        {GL_FRAGMENT_SHADER, 5, "fs_eye",     {h, ROBIN_GL_UBO_FRAME, ROBIN_GL_FS_COMMON_A, ROBIN_GL_FS_COMMON_B, ROBIN_GL_FS_EYE}},
        {GL_FRAGMENT_SHADER, 5, "fs_out",     {h, ROBIN_GL_UBO_FRAME, ROBIN_GL_FS_COMMON_A, ROBIN_GL_FS_COMMON_B, ROBIN_GL_FS_OUTLINE}},
        {GL_FRAGMENT_SHADER, 2, "fs_shad",    {h, ROBIN_GL_FS_SHADOW, NULL, NULL, NULL}},
        {GL_FRAGMENT_SHADER, 3, "fs_floor",   {h, ROBIN_GL_UBO_FRAME, ROBIN_GL_FS_FLOOR, NULL, NULL}},
        {GL_FRAGMENT_SHADER, 2, "fs_res",     {h, ROBIN_GL_FS_RESOLVE, NULL, NULL, NULL}},
        {GL_VERTEX_SHADER,   5, "vs_surf_sk", {h, ROBIN_GL_UBO_FRAME, ROBIN_GL_UBO_BONES, ROBIN_GL_VS_ATTRIBS_SKIN, ROBIN_GL_VS_SURFACE_SKIN}},
        {GL_VERTEX_SHADER,   5, "vs_shl_sk",  {h, ROBIN_GL_UBO_FRAME, ROBIN_GL_UBO_BONES, ROBIN_GL_VS_ATTRIBS_SKIN, ROBIN_GL_VS_SHELL_SKIN}},
        {GL_VERTEX_SHADER,   5, "vs_shd_sk",  {h, ROBIN_GL_UBO_FRAME, ROBIN_GL_UBO_BONES, ROBIN_GL_VS_ATTRIBS_SKIN, ROBIN_GL_VS_SHADOW_SKIN}},
        {GL_VERTEX_SHADER,   5, "vs_bdy_eco", {h, ROBIN_GL_UBO_FRAME, ROBIN_GL_UBO_BONES, ROBIN_GL_VS_ATTRIBS_SKIN, ROBIN_GL_VS_BODY_ECO}},
        {GL_VERTEX_SHADER,   5, "vs_out_eco", {h, ROBIN_GL_UBO_FRAME, ROBIN_GL_UBO_BONES, ROBIN_GL_VS_ATTRIBS_SKIN, ROBIN_GL_VS_OUTLINE_ECO}},
        {GL_FRAGMENT_SHADER, 5, "fs_bdy_eco", {h, ROBIN_GL_UBO_FRAME, ROBIN_GL_FS_COMMON_A, ROBIN_GL_FS_COMMON_B, ROBIN_GL_FS_BODY_ECO}},
        {GL_FRAGMENT_SHADER, 4, "fs_out_eco", {h, ROBIN_GL_UBO_FRAME, ROBIN_GL_FS_COMMON_A, ROBIN_GL_FS_OUTLINE_ECO, NULL}}
    };
    static const struct { int vs, fs; const char *lbl; } P[P_COUNT] = {
        {2,9,"shadow"}, {3,10,"floor"}, {0,5,"body"}, {0,6,"face"}, {0,7,"eye"}, {1,8,"outline"}, {4,11,"resolve"},
        {14,9,"shadow_sk"}, {12,5,"body_sk"}, {12,6,"face_sk"}, {12,7,"eye_sk"}, {13,8,"outline_sk"},
        {15,17,"body_eco"}, {16,18,"outline_eco"}
    };
    int vi = P[p].vs, fi = P[p].fs;
    if (!d->sh[vi] && !(d->sh[vi] = compile_sh(S[vi].t, S[vi].p, S[vi].n, S[vi].lbl, err, el))) return -1;
    if (!d->sh[fi] && !(d->sh[fi] = compile_sh(S[fi].t, S[fi].p, S[fi].n, S[fi].lbl, err, el))) return -1;
    if (!(d->prog[p] = link_prog(d->sh[vi], d->sh[fi], P[p].lbl, err, el))) return -1;
    d->loc_srgb[p] = glGetUniformLocation(d->prog[p], "u_srgb_out");
    switch (p) {
    case P_BODY:       d->loc_taps_body          = glGetUniformLocation(d->prog[p], "u_shadow_taps"); break;
    case P_OUTLINE:    d->loc_taps_outline       = glGetUniformLocation(d->prog[p], "u_shadow_taps");
                       d->loc_outline_is_face    = glGetUniformLocation(d->prog[p], "u_is_face");     break;
    case P_RESOLVE:    d->loc_resolve            = glGetUniformLocation(d->prog[p], "u_resolve");     break;
    case P_BODY_SK:    d->loc_taps_body_sk       = glGetUniformLocation(d->prog[p], "u_shadow_taps"); break;
    case P_OUTLINE_SK: d->loc_taps_outline_sk    = glGetUniformLocation(d->prog[p], "u_shadow_taps");
                       d->loc_outline_is_face_sk = glGetUniformLocation(d->prog[p], "u_is_face");     break;
    default: break;
    }
    return 0;
}

static int create_programs(DrawGL *d, char *err, size_t el)
{
    for (int i = 0; i < P_COUNT; i++) d->loc_srgb[i] = -1;
    d->loc_taps_body = d->loc_taps_outline = d->loc_outline_is_face = d->loc_resolve = -1;
    d->loc_taps_body_sk = d->loc_taps_outline_sk = d->loc_outline_is_face_sk = -1;
    /* Only pre-compile programs needed by the active tier; other tiers compile lazily on first switch. */
    int gpu_skin = d->has_gpu_skin != 0;
    int eco_fast = gpu_skin && d->profile.tier == ROBIN_GPU_ECO;
    int want[8], n = 0;
    if (d->profile.shadow_size > 0) want[n++] = gpu_skin ? P_SHADOW_SK : P_SHADOW;
    if (d->profile.draw_floor)      want[n++] = P_FLOOR;
    want[n++] = eco_fast ? P_BODY_ECO : (gpu_skin ? P_BODY_SK : P_BODY);
    want[n++] = gpu_skin ? P_FACE_SK  : P_FACE;
    want[n++] = gpu_skin ? P_EYE_SK   : P_EYE;
    if (d->profile.draw_outline)    want[n++] = eco_fast ? P_OUTLINE_ECO : (gpu_skin ? P_OUTLINE_SK : P_OUTLINE);
    if (!d->profile.use_direct_fb)  want[n++] = P_RESOLVE;
    for (int i = 0; i < n; i++) if (ensure_program(d, want[i], err, el) != 0) return -1;
    return 0;
}

static GLuint make_buf(GLenum target, GLsizeiptr sz, const void *data, GLenum usage)
{
    GLuint b = 0; glGenBuffers(1, &b); glBindBuffer(target, b); glBufferData(target, sz, data, usage); glBindBuffer(target, 0); return b;
}

static void setup_mesh_vao(GLuint vao, GLuint vb_static, GLuint vb_dyn, GLuint ib)
{
    static const struct { GLuint loc; GLint n; GLsizei st; uintptr_t off; } A[9] = {
        {0,2,64,0},{1,2,64,8},{2,4,64,16},{3,4,64,32},{4,4,64,48},{5,3,52,0},{6,3,52,12},{7,4,52,24},{8,3,52,40}
    };
    glBindVertexArray(vao); glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ib);
    for (int i = 0; i < 9; i++) {
        if (i == 0 || i == 5) glBindBuffer(GL_ARRAY_BUFFER, i == 0 ? vb_static : vb_dyn);
        glEnableVertexAttribArray(A[i].loc);
        glVertexAttribPointer(A[i].loc, A[i].n, GL_FLOAT, GL_FALSE, A[i].st, (const void *)A[i].off);
    }
    glBindVertexArray(0); glBindBuffer(GL_ARRAY_BUFFER, 0);
}

static int16_t q_snorm16(float x)
{
    if (x >= 1.0f) return 32767;
    if (x <= -1.0f) return -32767;
    float v = x * 32767.0f;
    return (int16_t)(v >= 0.0f ? v + 0.5f : v - 0.5f);
}

static void setup_gpu_skin_vao(GLuint vao, GLuint vb_static, GLuint vb_pos, GLuint vb_skin, GLuint ib)
{
    static const struct { GLuint loc; GLint n; GLsizei st; uintptr_t off; } S[5] = {
        {0,2,64,0},{1,2,64,8},{2,4,64,16},{3,4,64,32},{4,4,64,48}
    };
    glBindVertexArray(vao); glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ib);
    glBindBuffer(GL_ARRAY_BUFFER, vb_static);
    for (int i = 0; i < 5; i++) {
        glEnableVertexAttribArray(S[i].loc);
        glVertexAttribPointer(S[i].loc, S[i].n, GL_FLOAT, GL_FALSE, S[i].st, (const void *)S[i].off);
    }
    glBindBuffer(GL_ARRAY_BUFFER, vb_pos);
    glEnableVertexAttribArray(5);
    glVertexAttribPointer(5, 3, GL_FLOAT, GL_FALSE, 12, (const void *)0);
    glBindBuffer(GL_ARRAY_BUFFER, vb_skin);
    glEnableVertexAttribArray(6);  glVertexAttribPointer(6, 3, GL_SHORT, GL_TRUE, 40, (const void *)0);
    glEnableVertexAttribArray(7);  glVertexAttribPointer(7, 4, GL_SHORT, GL_TRUE, 40, (const void *)8);
    glEnableVertexAttribArray(8);  glVertexAttribPointer(8, 3, GL_SHORT, GL_TRUE, 40, (const void *)16);
    glEnableVertexAttribArray(9);  glVertexAttribPointer(9, 4, GL_UNSIGNED_SHORT, GL_FALSE, 40, (const void *)24);
    glEnableVertexAttribArray(10); glVertexAttribPointer(10, 4, GL_UNSIGNED_SHORT, GL_TRUE, 40, (const void *)32);
    glBindVertexArray(0); glBindBuffer(GL_ARRAY_BUFFER, 0);
}

static int create_geometry(DrawGL *d, const BodyPack *pk, char *err, size_t el)
{
    size_t nv = pk->n_verts; d->n_verts = pk->n_verts; d->n_shell_idx = geom_count_shell_indices(pk);
    uint32_t sh_alloc = d->n_shell_idx > 0 ? d->n_shell_idx : 3;
    float *sv = (float *)malloc(nv * 16 * sizeof(float));
    d->dyn_cpu = (float *)calloc(nv * 13, sizeof(float));
    uint32_t *ib_cpu = (uint32_t *)malloc((size_t)pk->n_tris * 3 * sizeof(uint32_t));
    uint32_t *sh_cpu = (uint32_t *)calloc(sh_alloc, sizeof(uint32_t));
    if (!sv || !d->dyn_cpu || !ib_cpu || !sh_cpu) { free(sv); free(ib_cpu); free(sh_cpu); set_err(err, el, "OOM geometry"); return -1; }
    geom_pack_static_vb(pk, sv);
    for (uint32_t m = 0; m < pk->n_meshes; m++) {
        const BodyMesh *me = &pk->meshes[m];
        for (uint32_t k = 0; k < me->n_tris * 3; k++) ib_cpu[me->tri0 * 3 + k] = pk->tris[me->tri0 * 3 + k] + me->vert0;
    }
    if (d->n_shell_idx > 0) {
        geom_pack_shell_ib(pk, sh_cpu);
        for (int s = 0; s < d->sc.n_slots; s++) {
            const SlotDraw *sd = &d->sc.slots[s];
            if (sd->pass) for (uint32_t k = 0; k < sd->index_count; k++) sh_cpu[sd->index_start + k] += (uint32_t)sd->base_vertex;
        }
    }
    d->vb_static = make_buf(GL_ARRAY_BUFFER, (GLsizeiptr)(nv * 16 * sizeof(float)), sv, GL_STATIC_DRAW);
    d->vb_dyn    = make_buf(GL_ARRAY_BUFFER, (GLsizeiptr)(nv * 13 * sizeof(float)), d->dyn_cpu, GL_STREAM_DRAW);
    d->ib        = make_buf(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)((size_t)pk->n_tris * 3 * sizeof(uint32_t)), ib_cpu, GL_STATIC_DRAW);
    d->ib_shell  = make_buf(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)((size_t)sh_alloc * sizeof(uint32_t)), sh_cpu, GL_STATIC_DRAW);
    free(sv); free(ib_cpu); free(sh_cpu);
    glGenVertexArrays(3, d->vao);
    setup_mesh_vao(d->vao[0], d->vb_static, d->vb_dyn, d->ib);
    setup_mesh_vao(d->vao[1], d->vb_static, d->vb_dyn, d->ib_shell);
    d->ubo_frame = make_buf(GL_UNIFORM_BUFFER, (GLsizeiptr)sizeof(FrameCB), NULL, GL_DYNAMIC_DRAW);
    for (int m = 0; m < d->sc.n_mats; m++)
        d->ubo_mats[m] = make_buf(GL_UNIFORM_BUFFER, (GLsizeiptr)sizeof(MatCB), &d->sc.mats[m], GL_STATIC_DRAW);

    /* Static GPU-skinning buffers (13.5 KB/frame Bones UBO vs 1.53 MB/frame vb_dyn: 113x less IPC!) */
    if (pk->n_bones + 1u <= ROBIN_MAX_GPU_BONES && pk->pt_nbone && pk->pt_bone_c && pk->pt_wgt_c && d->sc.g.rest_rig) {
        SkinVert *skv = (SkinVert *)calloc(nv, sizeof(SkinVert));
        float *pos0 = (float *)malloc(nv * 3 * sizeof(float));
        d->bones_cpu = (float *)calloc((size_t)ROBIN_MAX_GPU_BONES * 12, sizeof(float));
        if (skv && pos0 && d->bones_cpu) {
            uint16_t id_bone = (uint16_t)pk->n_bones;
            for (uint32_t m = 0; m < pk->n_meshes; m++) {
                const BodyMesh *me = &pk->meshes[m];
                if (me->n_shapes > 0) {
                    if (me->n_points > d->max_sh_pts) d->max_sh_pts = me->n_points;
                    if (me->n_verts > d->max_sh_verts) d->max_sh_verts = me->n_verts;
                }
                for (uint32_t lv = 0; lv < me->n_verts; lv++) {
                    uint32_t v = me->vert0 + lv;
                    uint32_t q = me->point0 + pk->vt_point[v];
                    memcpy(pos0 + 3 * (size_t)v, pk->pt_pos + 3 * (size_t)q, 12);
                    const float *rr = d->sc.g.rest_rig + 9 * (size_t)v;
                    SkinVert *o = &skv[v];
                    o->nrm[0] = q_snorm16(rr[0]); o->nrm[1] = q_snorm16(rr[1]); o->nrm[2] = q_snorm16(rr[2]);
                    o->tan[0] = q_snorm16(rr[3]); o->tan[1] = q_snorm16(rr[4]); o->tan[2] = q_snorm16(rr[5]);
                    o->tan[3] = d->sc.g.rest_tan_w[v] > 0 ? 32767 : (d->sc.g.rest_tan_w[v] < 0 ? -32767 : 0);
                    o->sdir[0] = q_snorm16(rr[6]); o->sdir[1] = q_snorm16(rr[7]); o->sdir[2] = q_snorm16(rr[8]);
                    uint8_t nb = pk->pt_nbone[q];
                    if (nb == 0) {
                        o->bidx[0] = id_bone; o->bwgt[0] = 65535u;
                    } else if (nb == 1) {
                        o->bidx[0] = pk->pt_bone_c[4 * (size_t)q]; o->bwgt[0] = 65535u;
                    } else {
                        const uint16_t *bc = pk->pt_bone_c + 4 * (size_t)q;
                        const float *wc = pk->pt_wgt_c + 4 * (size_t)q;
                        int kmax = nb > 4 ? 4 : (int)nb, sum = 0;
                        for (int k = 0; k < kmax; k++) {
                            o->bidx[k] = bc[k];
                            float wf = wc[k] < 0.0f ? 0.0f : (wc[k] > 1.0f ? 1.0f : wc[k]);
                            int wi = (int)(wf * 65535.0f + 0.5f);
                            o->bwgt[k] = (uint16_t)wi; sum += wi;
                        }
                        int w0 = (int)o->bwgt[0] + (65535 - sum);
                        o->bwgt[0] = (uint16_t)(w0 < 0 ? 0 : (w0 > 65535 ? 65535 : w0));
                    }
                }
            }
            d->vb_skin = make_buf(GL_ARRAY_BUFFER, (GLsizeiptr)(nv * sizeof(SkinVert)), skv, GL_STATIC_DRAW);
            d->vb_pos  = make_buf(GL_ARRAY_BUFFER, (GLsizeiptr)(nv * 3 * sizeof(float)), pos0, GL_DYNAMIC_DRAW);
            d->ubo_bones = make_buf(GL_UNIFORM_BUFFER, (GLsizeiptr)((size_t)ROBIN_MAX_GPU_BONES * 12 * sizeof(float)), NULL, GL_DYNAMIC_DRAW);
            glGenVertexArrays(2, d->vao_gpu);
            setup_gpu_skin_vao(d->vao_gpu[0], d->vb_static, d->vb_pos, d->vb_skin, d->ib);
            setup_gpu_skin_vao(d->vao_gpu[1], d->vb_static, d->vb_pos, d->vb_skin, d->ib_shell);
            if (pk->n_shapes > 0 && d->max_sh_pts > 0 && d->max_sh_verts > 0) {
                d->last_shapes = (float *)calloc(pk->n_shapes, sizeof(float));
                d->shape_pts   = (float *)malloc((size_t)d->max_sh_pts * 3 * sizeof(float));
                d->shape_verts = (float *)malloc((size_t)d->max_sh_verts * 3 * sizeof(float));
            }
            d->has_gpu_skin = 1;
        }
        free(skv); free(pos0);
    }
    return 0;
}

static GLuint make_sampler(GLint minf, GLint magf, GLint wrap, float aniso, int no_cmp)
{
    GLuint s = 0; glGenSamplers(1, &s);
    glSamplerParameteri(s, GL_TEXTURE_MIN_FILTER, minf); glSamplerParameteri(s, GL_TEXTURE_MAG_FILTER, magf);
    glSamplerParameteri(s, GL_TEXTURE_WRAP_S, wrap); glSamplerParameteri(s, GL_TEXTURE_WRAP_T, wrap);
#if !ROBIN_GL_ES
    if (aniso > 1.0f) glSamplerParameterf(s, GL_TEXTURE_MAX_ANISOTROPY_EXT, aniso);
#else
    (void)aniso;
#endif
    if (no_cmp) glSamplerParameteri(s, GL_TEXTURE_COMPARE_MODE, GL_NONE);
    return s;
}

static void set_tex_nearest(int no_cmp)
{
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    if (no_cmp) glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_NONE);
}

static void destroy_color_fbos(DrawGL *d)
{
    GLuint fbs[2] = {d->msaa_fbo, d->resolve_fbo}, rbs[3] = {d->msaa_color_rb, d->msaa_depth_rb, d->resolve_depth_rb};
    glDeleteFramebuffers(2, fbs); glDeleteRenderbuffers(3, rbs); glDeleteTextures(1, &d->resolve_tex);
    d->msaa_fbo = d->resolve_fbo = d->msaa_color_rb = d->msaa_depth_rb = d->resolve_depth_rb = d->resolve_tex = 0;
}

static void destroy_framebuffers(DrawGL *d)
{
    glDeleteFramebuffers(1, &d->shadow_fbo); glDeleteTextures(1, &d->shadow_tex);
    d->shadow_fbo = d->shadow_tex = 0; d->shadow_valid = 0;
    destroy_color_fbos(d);
}

static GLuint attach_depth_rb(int w, int h, int samples)
{
    GLuint rb = 0; glGenRenderbuffers(1, &rb); glBindRenderbuffer(GL_RENDERBUFFER, rb);
    if (samples >= 2) glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples, GL_DEPTH_COMPONENT24, w, h);
    else              glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, w, h);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, rb);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE || glGetError() != GL_NO_ERROR) {
        while (glGetError() != GL_NO_ERROR) {}
        if (samples >= 2) glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples, GL_DEPTH_COMPONENT16, w, h);
        else              glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT16, w, h);
    }
    glBindRenderbuffer(GL_RENDERBUFFER, 0);
    return rb;
}

static int build_shadow_fbo(DrawGL *d, int ssz)
{
    glGenFramebuffers(1, &d->shadow_fbo); glGenTextures(1, &d->shadow_tex);
    glBindTexture(GL_TEXTURE_2D, d->shadow_tex); set_tex_nearest(1);
    glBindFramebuffer(GL_FRAMEBUFFER, d->shadow_fbo);
    GLenum none = GL_NONE; glDrawBuffers(1, &none); glReadBuffer(GL_NONE);
    while (glGetError() != GL_NO_ERROR) {}
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, ssz, ssz, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, NULL);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, d->shadow_tex, 0);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE || glGetError() != GL_NO_ERROR) {
        while (glGetError() != GL_NO_ERROR) {}
        glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT16, ssz, ssz, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_SHORT, NULL);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, d->shadow_tex, 0);
    }
    int ok = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    glBindFramebuffer(GL_FRAMEBUFFER, 0); glBindTexture(GL_TEXTURE_2D, 0);
    return ok ? 0 : -1;
}

/* hdr_mode: 2 = R11F_G11F_B10F (32b HDR), 1 = RGBA16F (64b HDR), 0 = RGBA8 */
static int build_color_fbos(DrawGL *d, int w, int h, int hdr_mode, int samples)
{
    static const GLenum IFMT[3] = {GL_RGBA8, GL_RGBA16F, GL_R11F_G11F_B10F}, FMT[3] = {GL_RGBA, GL_RGBA, GL_RGB},
                        TYPE[3] = {GL_UNSIGNED_BYTE, GL_HALF_FLOAT, GL_UNSIGNED_INT_10F_11F_11F_REV};
    while (glGetError() != GL_NO_ERROR) {}
    glGenFramebuffers(1, &d->resolve_fbo); glGenTextures(1, &d->resolve_tex);
    glBindTexture(GL_TEXTURE_2D, d->resolve_tex);
    glTexImage2D(GL_TEXTURE_2D, 0, (GLint)IFMT[hdr_mode], w, h, 0, FMT[hdr_mode], TYPE[hdr_mode], NULL);
    set_tex_nearest(0); glBindTexture(GL_TEXTURE_2D, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, d->resolve_fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, d->resolve_tex, 0);
    if (samples < 2) d->resolve_depth_rb = attach_depth_rb(w, h, 0);
    int ok = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE && glGetError() == GL_NO_ERROR;
    if (ok && samples >= 2) {
        glGenFramebuffers(1, &d->msaa_fbo); glGenRenderbuffers(1, &d->msaa_color_rb);
        glBindFramebuffer(GL_FRAMEBUFFER, d->msaa_fbo); glBindRenderbuffer(GL_RENDERBUFFER, d->msaa_color_rb);
        glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples, IFMT[hdr_mode], w, h);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, d->msaa_color_rb);
        d->msaa_depth_rb = attach_depth_rb(w, h, samples);
        ok = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE && glGetError() == GL_NO_ERROR;
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    return ok ? 0 : -1;
}

static int create_color_fbos_adaptive(DrawGL *d)
{
    destroy_color_fbos(d);
    if (d->w < 1) d->w = 1;
    if (d->h < 1) d->h = 1;
    if (d->profile.use_direct_fb) return 0;
    int s = d->profile.msaa_samples;
    if (d->profile.use_hdr_f16) {
        int tries[3] = { s, s > 4 ? 4 : (s > 2 ? 2 : 0), 0 }, nt = ROBIN_GL_ES ? 1 : 3;
        for (int k = 0; k < nt; k++) {
            int ms = tries[k];
            if (k > 0 && ms == tries[k - 1]) continue;
            int allow_r11f = d->caps.has_r11f_rt && !(d->caps.is_mobile && ms >= 2);
            if (allow_r11f && build_color_fbos(d, d->w, d->h, 2, ms) == 0) { d->profile.msaa_samples = ms; return 0; }
            destroy_color_fbos(d);
            if (d->caps.has_rgba16f_rt && build_color_fbos(d, d->w, d->h, 1, ms) == 0) { d->profile.msaa_samples = ms; return 0; }
            destroy_color_fbos(d);
        }
        d->profile.use_hdr_f16 = 0;
    }
    if (s < 2 && d->profile.film_radius_px <= 0) {
        d->profile.use_direct_fb = 1;
        return 0;
    }
    if (build_color_fbos(d, d->w, d->h, 0, s) == 0) return 0;
    destroy_color_fbos(d);
    if (s >= 2) {
        d->profile.msaa_samples = 0;
        if (d->profile.film_radius_px <= 0) { d->profile.use_direct_fb = 1; return 0; }
        if (build_color_fbos(d, d->w, d->h, 0, 0) == 0) return 0;
        destroy_color_fbos(d);
    }
    return -1;
}

static float tier_aniso(const DrawGL *d)
{
    if (!d->caps.has_aniso || d->caps.max_aniso <= 1.0f) return 1.0f;
    float cap = 1.0f;
    if (d->profile.tier == ROBIN_GPU_ULTRA) cap = 16.0f;
    else if (d->profile.tier == ROBIN_GPU_HIGH) cap = 8.0f;
    else if (d->profile.tier == ROBIN_GPU_MEDIUM) cap = d->caps.is_mobile ? 2.0f : 4.0f;
    return d->caps.max_aniso < cap ? d->caps.max_aniso : cap;
}

static void sync_aniso(DrawGL *d)
{
    if (!d || !d->caps.has_aniso) return;
    float aniso = tier_aniso(d);
#if !ROBIN_GL_ES
    if (d->samp_lin) glSamplerParameterf(d->samp_lin, GL_TEXTURE_MAX_ANISOTROPY_EXT, aniso);
#endif
    glActiveTexture(GL_TEXTURE0);
    for (int i = 0; i < ROBIN_MAX_TEX; i++) {
        if (d->tex[i] && d->tex_has_mip[i]) {
            glBindTexture(GL_TEXTURE_2D, d->tex[i]);
            glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT, aniso);
        }
    }
    glBindTexture(GL_TEXTURE_2D, 0);
}

static int create_framebuffers(DrawGL *d)
{
    destroy_framebuffers(d);
    if ((d->profile.shadow_size > 0 && build_shadow_fbo(d, d->profile.shadow_size)) ||
        create_color_fbos_adaptive(d)) {
        destroy_framebuffers(d);
        return -1;
    }
    return 0;
}

DrawGL *draw_gl_create_ex(const BodyPack *pk, const uint8_t *look_side_buf, size_t look_side_len,
                          int width, int height, RobinGpuTier tier, int host_flags,
                          RobinGlGetProc gl_loader, char *err, size_t el)
{
    if (!pk) { set_err(err, el, "null BodyPack"); return NULL; }
#if ROBIN_GL_NEED_LOADER
    if (gl_load_procs(gl_loader) != 0) { set_err(err, el, "failed to load GL 3.3 procs"); return NULL; }
#else
    (void)gl_loader;
#endif
    DrawGL *d = (DrawGL *)calloc(1, sizeof(DrawGL));
    if (!d) { set_err(err, el, "OOM"); return NULL; }
    d->w = width > 0 ? width : 1; d->h = height > 0 ? height : 1;
    d->n_tex = (int)(pk->n_textures <= ROBIN_MAX_TEX ? pk->n_textures : ROBIN_MAX_TEX);
    if (geom_scene_init(&d->sc, pk, look_side_buf, look_side_len, err, el)) { draw_gl_destroy(d); return NULL; }
    probe_gpu_caps(&d->caps, host_flags);
    d->profile = robin_gpu_build_profile(&d->caps, tier);
    if (create_geometry(d, pk, err, el) || create_programs(d, err, el)) { draw_gl_destroy(d); return NULL; }

    float aniso = tier_aniso(d);
    d->samp_lin        = make_sampler(GL_LINEAR_MIPMAP_LINEAR, GL_LINEAR, GL_REPEAT, aniso, 0);
    d->samp_lin_bilerp = make_sampler(GL_LINEAR_MIPMAP_NEAREST, GL_LINEAR, GL_REPEAT, 1.0f, 0);
    d->samp_lin_nomip  = make_sampler(GL_LINEAR, GL_LINEAR, GL_REPEAT, 1.0f, 0);
    d->samp_nearest    = make_sampler(GL_NEAREST, GL_NEAREST, GL_CLAMP_TO_EDGE, 1.0f, 0);
    d->samp_shadow     = make_sampler(GL_NEAREST, GL_NEAREST, GL_CLAMP_TO_EDGE, 1.0f, 1);

    static const uint8_t WHITE[4] = {255, 255, 255, 255}, NEUTRAL[4] = {0, 0, 0, 255};
    glGenTextures(1, &d->tex_white); glBindTexture(GL_TEXTURE_2D, d->tex_white); glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, WHITE);
    set_tex_nearest(0);
    glGenTextures(1, &d->tex_neutral); glBindTexture(GL_TEXTURE_2D, d->tex_neutral);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, NEUTRAL);
    set_tex_nearest(0); glBindTexture(GL_TEXTURE_2D, 0);
    if (create_framebuffers(d)) { set_err(err, el, "FBO init failed (%dx%d, shadow %d)", d->w, d->h, d->profile.shadow_size); draw_gl_destroy(d); return NULL; }
    return d;
}

DrawGL *draw_gl_create(const BodyPack *pk, const uint8_t *look_side_buf, size_t look_side_len,
                       int width, int height, RobinGpuTier tier, RobinGlGetProc gl_loader, char *err, size_t el)
{
    return draw_gl_create_ex(pk, look_side_buf, look_side_len, width, height, tier, 0, gl_loader, err, el);
}

void draw_gl_destroy(DrawGL *d)
{
    if (!d) return;
    destroy_framebuffers(d);
    for (int i = 0; i < P_COUNT; i++) if (d->prog[i]) glDeleteProgram(d->prog[i]);
    for (int i = 0; i < 19; i++) if (d->sh[i]) glDeleteShader(d->sh[i]);
    for (int i = 0; i < ROBIN_MAX_TEX; i++) if (d->tex[i] && !d->tex_external[i]) glDeleteTextures(1, &d->tex[i]);
    glDeleteTextures(1, &d->tex_white); glDeleteTextures(1, &d->tex_neutral);
    GLuint samps[5] = {d->samp_lin, d->samp_lin_bilerp, d->samp_lin_nomip, d->samp_nearest, d->samp_shadow};
    GLuint bufs[8] = {d->ubo_frame, d->ubo_bones, d->vb_static, d->vb_dyn, d->vb_skin, d->vb_pos, d->ib, d->ib_shell};
    glDeleteSamplers(5, samps); glDeleteBuffers(8, bufs); glDeleteBuffers(ROBIN_MAX_MAT, d->ubo_mats);
    glDeleteVertexArrays(3, d->vao); glDeleteVertexArrays(2, d->vao_gpu);
    free(d->dyn_cpu); free(d->bones_cpu); free(d->last_shapes); free(d->shape_pts); free(d->shape_verts);
    geom_scene_free(&d->sc); free(d);
}

void draw_gl_bind_tex_for_upload(DrawGL *d, int ti)
{
    if (!d || ti < 0 || ti >= ROBIN_MAX_TEX) return;
    if (d->tex[ti] && d->tex_external[ti]) { d->tex[ti] = 0; d->tex_external[ti] = 0; }
    if (!d->tex[ti]) glGenTextures(1, &d->tex[ti]);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, d->tex[ti]); glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    while (glGetError() != GL_NO_ERROR) {}
}

void draw_gl_finish_tex_upload(DrawGL *d, int ti)
{
    if (!d || ti < 0 || ti >= ROBIN_MAX_TEX || !d->tex[ti]) return;
    glBindTexture(GL_TEXTURE_2D, d->tex[ti]);
    while (glGetError() != GL_NO_ERROR) {}
    glGenerateMipmap(GL_TEXTURE_2D);
    int has_mip = (glGetError() == GL_NO_ERROR);
    d->tex_has_mip[ti] = (uint8_t)has_mip;
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, has_mip ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, has_mip ? 1000 : 0);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    if (has_mip && d->caps.has_aniso) {
        float aniso = tier_aniso(d);
        if (aniso > 1.0f) glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT, aniso);
    }
    glBindTexture(GL_TEXTURE_2D, 0);
}

void draw_gl_set_texture_rgba(DrawGL *d, int ti, int w, int h, int is_srgb, const uint8_t *rgba)
{
    if (!d || ti < 0 || ti >= ROBIN_MAX_TEX || w <= 0 || h <= 0 || !rgba) return;
    draw_gl_bind_tex_for_upload(d, ti);
    glTexImage2D(GL_TEXTURE_2D, 0, is_srgb ? GL_SRGB8_ALPHA8 : GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    if (glGetError() != GL_NO_ERROR) {
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
        while (glGetError() != GL_NO_ERROR) {}
    }
    draw_gl_finish_tex_upload(d, ti);
}

void draw_gl_set_external_tex(DrawGL *d, int ti, uint32_t id)
{
    if (!d || ti < 0 || ti >= ROBIN_MAX_TEX) return;
    if (d->tex[ti] && !d->tex_external[ti]) glDeleteTextures(1, &d->tex[ti]);
    d->tex[ti] = (GLuint)id; d->tex_external[ti] = id ? 1 : 0;
}

int draw_gl_upload_textures_rtex(DrawGL *d, const BodyPack *pk, char *err, size_t el)
{
    if (!d || !pk) { set_err(err, el, "null DrawGL/BodyPack"); return -1; }
    uint32_t maxp = 0, ntex = pk->n_textures <= ROBIN_MAX_TEX ? pk->n_textures : ROBIN_MAX_TEX;
    for (uint32_t i = 0; i < ntex; i++) { uint32_t p = pk->textures[i].width * pk->textures[i].height; if (p > maxp) maxp = p; }
    uint8_t *buf = (uint8_t *)malloc((size_t)maxp * 4 + 16);
    if (!buf) { set_err(err, el, "OOM texture upload"); return -1; }
    for (uint32_t i = 0; i < ntex; i++) {
        const BodyTexture *bt = &pk->textures[i];
        char path[700]; snprintf(path, sizeof path, "%s/%s", pk->dir, body_str(pk, bt->file));
        uint32_t w = 0, h = 0, fl = 0;
        if (body_texture_read(path, &w, &h, &fl, buf, (size_t)maxp * 4) != 0) { free(buf); set_err(err, el, "cannot read %s", path); return -1; }
        draw_gl_set_texture_rgba(d, (int)i, (int)w, (int)h, ((bt->flags | fl) & BODY_TEX_SRGB) != 0, buf);
    }
    free(buf); return 0;
}

int draw_gl_resize(DrawGL *d, int width, int height)
{
    if (!d) return -1;
    width = width > 0 ? width : 1; height = height > 0 ? height : 1;
    if (d->w == width && d->h == height) return 0;
    d->w = width; d->h = height;
    return create_color_fbos_adaptive(d);
}

int draw_gl_set_tier(DrawGL *d, RobinGpuTier tier)
{
    if (!d) return -1;
    d->profile = robin_gpu_build_profile(&d->caps, tier);
    sync_aniso(d);
    return create_framebuffers(d);
}
const RobinGpuCaps    *draw_gl_caps(const DrawGL *d)    { return d ? &d->caps : NULL; }
const RobinGpuProfile *draw_gl_profile(const DrawGL *d) { return d ? &d->profile : NULL; }

typedef struct GlState {
    int prog, cull, mat, is_face;
    GLuint tex[10], samp[10];
} GlState;

static void state_reset(GlState *st)
{
    st->prog = st->cull = st->mat = st->is_face = -1;
    for (int i = 0; i < 10; i++) { st->tex[i] = 0xFFFFFFFFu; st->samp[i] = 0xFFFFFFFFu; }
}

static void state_use_prog(DrawGL *d, GlState *st, int p, int direct)
{
    if (st->prog == p) return;
    if (!d->prog[p] && ensure_program(d, p, NULL, 0) != 0) return;
    st->prog = p;
    glUseProgram(d->prog[p]);
    if (d->loc_srgb[p] >= 0) glUniform1i(d->loc_srgb[p], direct);
    if (p == P_BODY && d->loc_taps_body >= 0)          glUniform1i(d->loc_taps_body, d->profile.shadow_taps);
    else if (p == P_BODY_SK && d->loc_taps_body_sk >= 0) glUniform1i(d->loc_taps_body_sk, d->profile.shadow_taps);
    else if (p == P_OUTLINE && d->loc_taps_outline >= 0) glUniform1i(d->loc_taps_outline, d->profile.shadow_taps);
    else if (p == P_OUTLINE_SK && d->loc_taps_outline_sk >= 0) glUniform1i(d->loc_taps_outline_sk, d->profile.shadow_taps);
    if (p == P_OUTLINE || p == P_OUTLINE_SK) st->is_face = -1;
}

static void state_cull(GlState *st, int c)
{
    if (st->cull == c) return;
    st->cull = c;
    if (c == CULL_NONE) glDisable(GL_CULL_FACE);
    else { glEnable(GL_CULL_FACE); glCullFace(c == CULL_FRONT ? GL_FRONT : GL_BACK); }
}

static void bind_slot_cached(const DrawGL *d, GlState *st, const SlotDraw *sd, int pt_light, uint16_t unit_mask)
{
    if (st->mat != sd->material) {
        st->mat = sd->material;
        glBindBufferBase(GL_UNIFORM_BUFFER, 1, d->ubo_mats[sd->material]);
    }
    GLuint lin_samp = (d->profile.tier >= ROBIN_GPU_LOW) ? d->samp_lin_bilerp : d->samp_lin;
    for (int i = 0; i < 9; i++) {
        if (!(unit_mask & (1u << i))) continue;
        int ti = sd->tex[i], ok = (ti >= 0 && ti < ROBIN_MAX_TEX && d->tex[ti]);
        GLuint fallback = (i == 2 || i == 3) ? d->tex_neutral : d->tex_white;
        GLuint tx = ok ? d->tex[ti] : fallback;
        GLuint sp = (i == 1 && pt_light) ? d->samp_nearest : (ok && !d->tex_has_mip[ti] ? d->samp_lin_nomip : lin_samp);
        if (st->tex[i] != tx) {
            st->tex[i] = tx;
            glActiveTexture((GLenum)(GL_TEXTURE0 + i));
            glBindTexture(GL_TEXTURE_2D, tx);
        }
        if (st->samp[i] != sp) {
            st->samp[i] = sp;
            glBindSampler((GLuint)i, sp);
        }
    }
}

static void upload_gpu_skin(DrawGL *d, const BodyPack *pk, const BodyFrame *fr)
{
    /* Pre-multiply arm_world * deform[b] into row-major 3x4 (13.5 KB total for 281 bones!) */
    const float *A = fr->arm_world;
    float *out = d->bones_cpu;
    for (uint32_t b = 0; b < pk->n_bones; b++, out += 12) {
        const float *D = fr->deform + 16 * (size_t)b;
        for (int r = 0; r < 3; r++) {
            float a0 = A[r], a1 = A[4 + r], a2 = A[8 + r];
            out[4*r + 0] = a0*D[0]  + a1*D[1]  + a2*D[2];
            out[4*r + 1] = a0*D[4]  + a1*D[5]  + a2*D[6];
            out[4*r + 2] = a0*D[8]  + a1*D[9]  + a2*D[10];
            out[4*r + 3] = a0*D[12] + a1*D[13] + a2*D[14] + A[12 + r];
        }
    }
    /* Identity/unskinned slot at index pk->n_bones stores arm_world directly */
    for (int r = 0; r < 3; r++) {
        out[4*r + 0] = A[r]; out[4*r + 1] = A[4 + r]; out[4*r + 2] = A[8 + r]; out[4*r + 3] = A[12 + r];
    }
    GLsizeiptr bsz = (GLsizeiptr)((size_t)(pk->n_bones + 1u) * 12 * sizeof(float));
    glBindBuffer(GL_UNIFORM_BUFFER, d->ubo_bones);
    glBufferSubData(GL_UNIFORM_BUFFER, 0, bsz, d->bones_cpu);
    glBindBuffer(GL_UNIFORM_BUFFER, 0);

    /* Upload shaped positions ONLY for meshes with shape keys, and ONLY when shape weights changed */
    if (pk->n_shapes > 0 && d->last_shapes && d->shape_pts && d->shape_verts) {
        const float *sv = fr->chan + (size_t)pk->n_bones * 10;
        size_t sbytes = (size_t)pk->n_shapes * sizeof(float);
        if (!d->shapes_valid || memcmp(d->last_shapes, sv, sbytes) != 0) {
            memcpy(d->last_shapes, sv, sbytes);
            d->shapes_valid = 1;
            glBindBuffer(GL_ARRAY_BUFFER, d->vb_pos);
            for (uint32_t m = 0; m < pk->n_meshes; m++) {
                const BodyMesh *me = &pk->meshes[m];
                if (me->n_shapes == 0) continue;
                const float *src = pk->pt_pos + 3 * (size_t)me->point0;
                int shaped = 0;
                for (uint32_t s = me->shape0; s < me->shape0 + me->n_shapes; s++) {
                    float w = sv[s];
                    if (w == 0.0f) continue;
                    if (!shaped) { memcpy(d->shape_pts, src, (size_t)me->n_points * 3 * sizeof(float)); shaped = 1; }
                    const BodyDelta *dl = pk->deltas + pk->shapes[s].delta0;
                    for (uint32_t i = 0; i < pk->shapes[s].n_delta; i++) {
                        float *o = d->shape_pts + 3 * (size_t)dl[i].point;
                        o[0] += w * dl[i].d[0]; o[1] += w * dl[i].d[1]; o[2] += w * dl[i].d[2];
                    }
                }
                const float *pt_src = shaped ? d->shape_pts : src;
                for (uint32_t lv = 0; lv < me->n_verts; lv++) {
                    uint32_t lp = pk->vt_point[me->vert0 + lv];
                    memcpy(d->shape_verts + 3 * (size_t)lv, pt_src + 3 * (size_t)lp, 12);
                }
                glBufferSubData(GL_ARRAY_BUFFER, (GLintptr)((size_t)me->vert0 * 3 * sizeof(float)),
                                (GLsizeiptr)((size_t)me->n_verts * 3 * sizeof(float)), d->shape_verts);
            }
            glBindBuffer(GL_ARRAY_BUFFER, 0);
        }
    }
    d->has_gpu_bones = 1;
}

static void draw_slot(const SlotDraw *sd)
{
    glDrawElements(GL_TRIANGLES, (GLsizei)sd->index_count, GL_UNSIGNED_INT, (const void *)((uintptr_t)sd->index_start * sizeof(uint32_t)));
}

int draw_gl_frame(DrawGL *d, const BodyPack *pk, const BodyFrame *fr, const DrawView *v, int pose_dirty)
{
    if (!d || !pk || !fr || !v) return -1;
    int want_shell = d->profile.draw_outline && d->n_shell_idx > 0;
    int gpu_skin = d->profile.use_fast_vb && d->has_gpu_skin && !fr->custom_pos;
    if (gpu_skin) {
        if (pose_dirty || !d->has_gpu_bones) {
            upload_gpu_skin(d, pk, fr);
            d->has_vb = 0;
            if (d->profile.shadow_interval <= 1 || (++d->shadow_frame % (uint32_t)d->profile.shadow_interval) == 1u)
                d->shadow_valid = 0;
        }
        glBindBufferBase(GL_UNIFORM_BUFFER, 2, d->ubo_bones);
    } else if (pose_dirty || !d->has_vb || (want_shell && !d->vb_has_shell)) {
        if (d->profile.use_fast_vb) geom_scene_build_vb_fast(&d->sc, pk, fr, d->dyn_cpu, want_shell);
        else                        geom_scene_build_vb_ex(&d->sc, pk, fr, d->dyn_cpu, want_shell);
        GLsizeiptr vb_sz = (GLsizeiptr)((size_t)d->n_verts * 13 * sizeof(float));
        glBindBuffer(GL_ARRAY_BUFFER, d->vb_dyn);
        glBufferData(GL_ARRAY_BUFFER, vb_sz, NULL, GL_STREAM_DRAW);
        glBufferSubData(GL_ARRAY_BUFFER, 0, vb_sz, d->dyn_cpu);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
        d->has_vb = 1; d->vb_has_shell = want_shell; d->has_gpu_bones = 0;
        if (d->profile.shadow_interval <= 1 || (++d->shadow_frame % (uint32_t)d->profile.shadow_interval) == 1u)
            d->shadow_valid = 0;
    }

    FrameCB fcb;
    geom_fill_frame_cb(&d->sc, pk, fr, v, d->w, d->h, d->profile.shadow_size, 1, &fcb);
    if (gpu_skin) {
        /* g_arm is pre-multiplied into g_bones; repurpose fcb.arm to carry g_proj * g_view (saves 1 mat4*vec4/vert!) */
        body_mat4_mul(fcb.arm, fcb.proj, fcb.view);
    }
    glBindBuffer(GL_UNIFORM_BUFFER, d->ubo_frame); glBufferSubData(GL_UNIFORM_BUFFER, 0, (GLsizeiptr)sizeof(FrameCB), &fcb);
    glBindBuffer(GL_UNIFORM_BUFFER, 0); glBindBufferBase(GL_UNIFORM_BUFFER, 0, d->ubo_frame);

    const int eco_fast = gpu_skin && d->profile.tier == ROBIN_GPU_ECO;
    const GLuint vao_surf = gpu_skin ? d->vao_gpu[0] : d->vao[0];
    const GLuint vao_shl  = gpu_skin ? d->vao_gpu[1] : d->vao[1];
    const int p_shad = gpu_skin ? P_SHADOW_SK  : P_SHADOW;
    const int p_body = eco_fast ? P_BODY_ECO   : (gpu_skin ? P_BODY_SK : P_BODY);
    const int p_face = gpu_skin ? P_FACE_SK    : P_FACE;
    const int p_eye  = gpu_skin ? P_EYE_SK     : P_EYE;
    const int p_out  = eco_fast ? P_OUTLINE_ECO : (gpu_skin ? P_OUTLINE_SK : P_OUTLINE);

    GlState st;
    state_reset(&st);

    /* Pass 1: Shadow map (skipped in Eco tier, on cached half-rate frames, or when pose & light are unchanged) */
    if (d->profile.shadow_size > 0 && d->shadow_fbo) {
        int light_dirty = fabsf(fcb.light[0] - d->last_light[0]) > 1e-6f || fabsf(fcb.light[1] - d->last_light[1]) > 1e-6f ||
                          fabsf(fcb.light[2] - d->last_light[2]) > 1e-6f;
        if (!d->shadow_valid || light_dirty) {
            glBindFramebuffer(GL_FRAMEBUFFER, d->shadow_fbo); glViewport(0, 0, d->profile.shadow_size, d->profile.shadow_size);
            glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE); glEnable(GL_DEPTH_TEST); glDepthMask(GL_TRUE); glDepthFunc(GL_LESS);
            state_cull(&st, CULL_NONE); glDisable(GL_BLEND); CLEAR_DEPTH_1(); glClear(GL_DEPTH_BUFFER_BIT);
            state_use_prog(d, &st, p_shad, 0); glBindVertexArray(vao_surf);
            for (int s = 0; s < d->sc.n_slots; s++) {
                const SlotDraw *sd = &d->sc.slots[s];
                if (sd->pass == 0 && !sd->eye && sd->index_count) draw_slot(sd);
            }
            glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
            memcpy(d->last_light, fcb.light, sizeof d->last_light); d->shadow_valid = 1;
        }
    }

    /* Pass 2: Main shaded pass (renders directly to backbuffer 0 when MSAA/HDR/film are off!) */
    int direct = d->profile.use_direct_fb != 0;
    glBindFramebuffer(GL_FRAMEBUFFER, direct ? 0 : (d->profile.msaa_samples >= 2 ? d->msaa_fbo : d->resolve_fbo));
    glViewport(0, 0, d->w, d->h);
    if (direct) glClearColor(0.9774f, 0.9774f, 0.9821f, 1.0f);
    else        glClearColor(0.95f, 0.95f, 0.96f, 1.0f);
    CLEAR_DEPTH_1();
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST); glDepthMask(GL_TRUE); glDepthFunc(GL_LESS); glFrontFace(GL_CCW); glDisable(GL_BLEND);
    glActiveTexture((GLenum)(GL_TEXTURE0 + 9));
    glBindTexture(GL_TEXTURE_2D, (d->profile.shadow_size > 0 && d->shadow_tex) ? d->shadow_tex : d->tex_white);
    glBindSampler(9, d->samp_shadow);

    glBindVertexArray(vao_surf);
    for (int s = 0; s < d->sc.n_slots; s++) {
        const SlotDraw *sd = &d->sc.slots[s];
        if (sd->pass != 0 || sd->eye || !sd->index_count) continue;
        state_cull(&st, sd->cull);
        if (sd->shader == BODY_SHADER_FACE) {
            bind_slot_cached(d, &st, sd, 0, 0x003u);
            state_use_prog(d, &st, p_face, direct);
        } else {
            uint16_t mask = eco_fast ? 0x005u : ((d->sc.mats[sd->material].f2[0] > 0.5f) ? 0x1FFu : 0x00Fu);
            bind_slot_cached(d, &st, sd, 0, mask);
            state_use_prog(d, &st, p_body, direct);
        }
        draw_slot(sd);
    }

    if (want_shell) {
        glBindVertexArray(vao_shl); state_cull(&st, CULL_FRONT); state_use_prog(d, &st, p_out, direct);
        const GLint loc_is_face = eco_fast ? -1 : (gpu_skin ? d->loc_outline_is_face_sk : d->loc_outline_is_face);
        for (int s = 0; s < d->sc.n_slots; s++) {
            const SlotDraw *sd = &d->sc.slots[s];
            if (!sd->pass || !sd->index_count) continue;
            int isf = sd->shader == BODY_SHADER_FACE ? 1 : 0;
            bind_slot_cached(d, &st, sd, 0, (eco_fast || isf) ? 0x001u : 0x005u);
            if (loc_is_face >= 0 && st.is_face != isf) { st.is_face = isf; glUniform1i(loc_is_face, isf); }
            draw_slot(sd);
        }
    }

    glDepthMask(GL_FALSE); glEnable(GL_BLEND); glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    if (v->floor && d->profile.draw_floor) {
        state_cull(&st, CULL_NONE); state_use_prog(d, &st, P_FLOOR, direct);
        glBindVertexArray(d->vao[2]); glDrawArrays(GL_TRIANGLES, 0, 6);
    }
    glBindVertexArray(vao_surf);
    state_use_prog(d, &st, p_eye, direct);
    for (int s = 0; s < d->sc.n_slots; s++) {
        const SlotDraw *sd = &d->sc.slots[s];
        if (sd->pass == 0 && sd->eye && sd->index_count) {
            state_cull(&st, sd->cull); bind_slot_cached(d, &st, sd, 1, 0x003u); draw_slot(sd);
        }
    }
    glDepthMask(GL_TRUE); glDisable(GL_BLEND); glActiveTexture((GLenum)(GL_TEXTURE0 + 9)); glBindTexture(GL_TEXTURE_2D, 0);

    if (direct) {
        glBindVertexArray(0); glUseProgram(0);
        return 0;
    }
#if ROBIN_GL_ES
    if (d->profile.msaa_samples < 2) {
        static const GLenum DEPTH_DISC[1] = { GL_DEPTH_ATTACHMENT };
        glInvalidateFramebuffer(GL_FRAMEBUFFER, 1, DEPTH_DISC);
    }
#endif

    /* Pass 3: MSAA blit + EEVEE Gaussian film resolve & sRGB OETF */
    if (d->profile.msaa_samples >= 2) {
        glBindFramebuffer(GL_READ_FRAMEBUFFER, d->msaa_fbo); glBindFramebuffer(GL_DRAW_FRAMEBUFFER, d->resolve_fbo);
        glReadBuffer(GL_COLOR_ATTACHMENT0); glBlitFramebuffer(0, 0, d->w, d->h, 0, 0, d->w, d->h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
#if ROBIN_GL_ES
        static const GLenum MSAA_DISC[2] = { GL_COLOR_ATTACHMENT0, GL_DEPTH_ATTACHMENT };
        glInvalidateFramebuffer(GL_READ_FRAMEBUFFER, 2, MSAA_DISC);
#endif
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0); glViewport(0, 0, d->w, d->h);
    glDisable(GL_DEPTH_TEST); glDisable(GL_CULL_FACE); glDisable(GL_BLEND);
    glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, d->resolve_tex); glBindSampler(0, d->samp_nearest);
    if (!d->prog[P_RESOLVE] && ensure_program(d, P_RESOLVE, NULL, 0) != 0) return 0;
    glUseProgram(d->prog[P_RESOLVE]);
    if (d->loc_resolve >= 0) glUniform4f(d->loc_resolve, ROBIN_FILTER_RADIUS, 1.0f, (float)d->profile.film_radius_px, 0.0f);
    glBindVertexArray(d->vao[2]); glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0); glBindTexture(GL_TEXTURE_2D, 0); glUseProgram(0);
    return 0;
}
