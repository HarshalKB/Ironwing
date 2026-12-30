#include "gfx.h"
#include <cstdio>
#include <cstdarg>
#include <cstdlib>
#define STB_TRUETYPE_IMPLEMENTATION
#include <stb/stb_truetype.h>

Font gHud, gUi;
EnvData gEnv;
static GLuint sEnvUbo = 0, sEmptyVao = 0;

const char* GLSL_HEAD = R"GLSL(#version 330 core
layout(std140) uniform Env {
  mat4 uVP; vec4 uCam; vec4 uSunDir; vec4 uSunCol; vec4 uSkyTop; vec4 uSkyHor;
  vec4 uFog; vec4 uCamR; vec4 uCamU; vec4 uCamF; vec4 uMisc; vec4 uMisc2;
};
vec3 skyBase(vec3 d) {
  float h = clamp(d.y, 0.0, 1.0);
  vec3 c = mix(uSkyHor.rgb, uSkyTop.rgb, pow(h, 0.55));
  float s = max(dot(d, uSunDir.xyz), 0.0);
  c += uSunCol.rgb * (pow(s, 5.0) * 0.07 + pow(s, 48.0) * 0.20);
  if (d.y < 0.0) c = mix(c, uSkyHor.rgb * 0.8, clamp(-d.y * 4.0, 0.0, 1.0));
  return c;
}
vec3 fogColor(vec3 dir) {
  return skyBase(normalize(vec3(dir.x, max(dir.y, 0.0) * 0.4 + 0.015, dir.z)));
}
vec3 applyFog(vec3 col, float dist, vec3 dir, float wy) {
  float hm = 0.5 * (max(wy, 0.0) + max(uCam.y, 0.0));
  float dens = uFog.x * (0.30 + 0.70 * exp(-hm * uFog.y));
  float f = 1.0 - exp(-dist * dens);
  f = clamp(f + uMisc.z, 0.0, 1.0);
  return mix(col, fogColor(dir), f);
}
)GLSL";

bool makeShader(Shader& s, const char* name, const char* vs, const char* fs) {
  auto comp = [&](GLenum type, const char* src) -> GLuint {
    GLuint sh = glCreateShader(type);
    const char* srcs[2] = {GLSL_HEAD, src};
    glShaderSource(sh, 2, srcs, nullptr);
    glCompileShader(sh);
    GLint ok = 0;
    glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
    if (!ok) {
      char log[4096];
      glGetShaderInfoLog(sh, sizeof log, nullptr, log);
      fprintf(stderr, "[shader %s %s] compile error:\n%s\n", name, type == GL_VERTEX_SHADER ? "VS" : "FS", log);
      return 0;
    }
    return sh;
  };
  GLuint v = comp(GL_VERTEX_SHADER, vs), f = comp(GL_FRAGMENT_SHADER, fs);
  if (!v || !f) return false;
  s.id = glCreateProgram();
  glAttachShader(s.id, v);
  glAttachShader(s.id, f);
  glLinkProgram(s.id);
  GLint ok = 0;
  glGetProgramiv(s.id, GL_LINK_STATUS, &ok);
  if (!ok) {
    char log[4096];
    glGetProgramInfoLog(s.id, sizeof log, nullptr, log);
    fprintf(stderr, "[shader %s] link error:\n%s\n", name, log);
    return false;
  }
  glDeleteShader(v);
  glDeleteShader(f);
  GLuint bi = glGetUniformBlockIndex(s.id, "Env");
  if (bi != GL_INVALID_INDEX) glUniformBlockBinding(s.id, bi, 0);
  return true;
}

void envInit() {
  glGenBuffers(1, &sEnvUbo);
  glBindBuffer(GL_UNIFORM_BUFFER, sEnvUbo);
  glBufferData(GL_UNIFORM_BUFFER, sizeof(EnvData), nullptr, GL_DYNAMIC_DRAW);
  glBindBufferBase(GL_UNIFORM_BUFFER, 0, sEnvUbo);
}
void envUpload() {
  glBindBuffer(GL_UNIFORM_BUFFER, sEnvUbo);
  glBufferSubData(GL_UNIFORM_BUFFER, 0, sizeof(EnvData), &gEnv);
}

// ---------- Mesh ----------
void Mesh::upload(const std::vector<Vtx>& v, const std::vector<uint32_t>& idx) {
  destroy();
  glGenVertexArrays(1, &vao);
  glGenBuffers(1, &vbo);
  glGenBuffers(1, &ebo);
  glBindVertexArray(vao);
  glBindBuffer(GL_ARRAY_BUFFER, vbo);
  glBufferData(GL_ARRAY_BUFFER, v.size() * sizeof(Vtx), v.data(), GL_STATIC_DRAW);
  glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo);
  glBufferData(GL_ELEMENT_ARRAY_BUFFER, idx.size() * 4, idx.data(), GL_STATIC_DRAW);
  glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vtx), (void*)0);
  glEnableVertexAttribArray(1); glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vtx), (void*)12);
  glEnableVertexAttribArray(2); glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, sizeof(Vtx), (void*)24);
  glEnableVertexAttribArray(3); glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, sizeof(Vtx), (void*)36);
  glBindVertexArray(0);
  nidx = (int)idx.size();
  radius = 0;
  for (auto& q : v) radius = std::max(radius, sqrtf(q.p[0] * q.p[0] + q.p[1] * q.p[1] + q.p[2] * q.p[2]));
}
void Mesh::draw() const {
  if (!nidx) return;
  glBindVertexArray(vao);
  glDrawElements(GL_TRIANGLES, nidx, GL_UNSIGNED_INT, nullptr);
}
void Mesh::destroy() {
  if (vao) glDeleteVertexArrays(1, &vao);
  if (vbo) glDeleteBuffers(1, &vbo);
  if (ebo) glDeleteBuffers(1, &ebo);
  vao = vbo = ebo = 0; nidx = 0;
}

// ---------- textures / RT ----------
GLuint makeTex2D(int w, int h, GLenum internalFmt, GLenum fmt, GLenum type, const void* data, bool mip, bool repeat, bool linear) {
  GLuint t;
  glGenTextures(1, &t);
  glBindTexture(GL_TEXTURE_2D, t);
  glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
  glTexImage2D(GL_TEXTURE_2D, 0, internalFmt, w, h, 0, fmt, type, data);
  if (mip) glGenerateMipmap(GL_TEXTURE_2D);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, mip ? GL_LINEAR_MIPMAP_LINEAR : (linear ? GL_LINEAR : GL_NEAREST));
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, linear ? GL_LINEAR : GL_NEAREST);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, repeat ? GL_REPEAT : GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, repeat ? GL_REPEAT : GL_CLAMP_TO_EDGE);
  if (mip) glTexParameterf(GL_TEXTURE_2D, 0x84FE /*GL_TEXTURE_MAX_ANISOTROPY*/, 4.0f);
  return t;
}
void RT::create(int w_, int h_, GLenum fmt, bool withDepth, bool linear) {
  destroy();
  w = w_; h = h_;
  glGenTextures(1, &tex);
  glBindTexture(GL_TEXTURE_2D, tex);
  glTexImage2D(GL_TEXTURE_2D, 0, fmt, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, linear ? GL_LINEAR : GL_NEAREST);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, linear ? GL_LINEAR : GL_NEAREST);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  glGenFramebuffers(1, &fbo);
  glBindFramebuffer(GL_FRAMEBUFFER, fbo);
  glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
  if (withDepth) {
    glGenRenderbuffers(1, &depth);
    glBindRenderbuffer(GL_RENDERBUFFER, depth);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT32F, w, h);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, depth);
  }
  if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) fprintf(stderr, "FBO incomplete (%dx%d)\n", w, h);
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
}
void RT::destroy() {
  if (fbo) glDeleteFramebuffers(1, &fbo);
  if (tex) glDeleteTextures(1, &tex);
  if (depth) glDeleteRenderbuffers(1, &depth);
  fbo = tex = depth = 0;
}
void RT::bind() const { glBindFramebuffer(GL_FRAMEBUFFER, fbo); glViewport(0, 0, w, h); }

void gfxInit() {
  glGenVertexArrays(1, &sEmptyVao);
  envInit();
}
void drawFullscreenTri() {
  glBindVertexArray(sEmptyVao);
  glDrawArrays(GL_TRIANGLES, 0, 3);
}

// ---------- 2D ----------
struct V2D { float x, y, u, v; uint32_t c; };
static std::vector<V2D> sVerts;
static Shader sShader2D;
static GLuint sVao2D = 0, sVbo2D = 0;
static GLuint sCurTex = 0;
static float sWu = 0, sWv = 0;
static int sW = 1, sH = 1;
static bool sAdd = false;

bool Font::load(const char* path, float pixelHeight) {
  FILE* f = fopen(path, "rb");
  if (!f) { fprintf(stderr, "cannot open font %s\n", path); return false; }
  fseek(f, 0, SEEK_END);
  long n = ftell(f);
  fseek(f, 0, SEEK_SET);
  std::vector<unsigned char> ttf(n);
  if (fread(ttf.data(), 1, n, f) != (size_t)n) { fclose(f); return false; }
  fclose(f);
  const int AW = 512, AH = 512;
  std::vector<unsigned char> bmp(AW * AH, 0);
  stbtt_bakedchar* cd = new stbtt_bakedchar[96];
  int r = stbtt_BakeFontBitmap(ttf.data(), 0, pixelHeight, bmp.data(), AW, AH, 32, 96, cd);
  if (r <= 0) fprintf(stderr, "font bake overflow (%d)\n", r);
  for (int y = AH - 4; y < AH; y++) for (int x = AW - 4; x < AW; x++) bmp[y * AW + x] = 255;
  wu = (AW - 2.f) / AW; wv = (AH - 2.f) / AH;
  tex = makeTex2D(AW, AH, GL_R8, GL_RED, GL_UNSIGNED_BYTE, bmp.data(), true, false, true);
  px = pixelHeight;
  cdata = cd;
  return true;
}
float Font::width(const char* s, float size) const {
  float sc = size / px, x = 0;
  stbtt_bakedchar* cd = (stbtt_bakedchar*)cdata;
  for (; *s; s++) { int c = (unsigned char)*s; if (c < 32 || c > 127) continue; x += cd[c - 32].xadvance * sc; }
  return x;
}

static const char* VS2D = R"GLSL(
layout(location=0) in vec2 aPos; layout(location=1) in vec2 aUV; layout(location=2) in vec4 aCol;
uniform vec2 uRes; out vec2 vUV; out vec4 vCol;
void main(){ vUV=aUV; vCol=aCol; vec2 p=aPos/uRes*2.0-1.0; gl_Position=vec4(p.x,-p.y,0.0,1.0); }
)GLSL";
static const char* FS2D = R"GLSL(
in vec2 vUV; in vec4 vCol; uniform sampler2D uTex; out vec4 oc;
void main(){ float a=texture(uTex,vUV).r; oc=vec4(vCol.rgb, vCol.a*a); }
)GLSL";

void D2::init() {
  makeShader(sShader2D, "2d", VS2D, FS2D);
  glGenVertexArrays(1, &sVao2D);
  glGenBuffers(1, &sVbo2D);
  glBindVertexArray(sVao2D);
  glBindBuffer(GL_ARRAY_BUFFER, sVbo2D);
  glEnableVertexAttribArray(0); glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(V2D), (void*)0);
  glEnableVertexAttribArray(1); glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(V2D), (void*)8);
  glEnableVertexAttribArray(2); glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(V2D), (void*)16);
  glBindVertexArray(0);
  sVerts.reserve(1 << 16);
}
void D2::begin(int w, int h) {
  sW = w; sH = h;
  sVerts.clear();
  sCurTex = gHud.tex;
  sWu = gHud.wu; sWv = gHud.wv;
  sAdd = false;
}
void D2::flush() {
  if (sVerts.empty()) return;
  glDisable(GL_DEPTH_TEST);
  glDisable(GL_CULL_FACE);
  glEnable(GL_BLEND);
  if (sAdd) glBlendFunc(GL_SRC_ALPHA, GL_ONE); else glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  sShader2D.use();
  sShader2D.f2("uRes", (float)sW, (float)sH);
  sShader2D.i1("uTex", 0);
  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_2D, sCurTex);
  glBindVertexArray(sVao2D);
  glBindBuffer(GL_ARRAY_BUFFER, sVbo2D);
  glBufferData(GL_ARRAY_BUFFER, sVerts.size() * sizeof(V2D), sVerts.data(), GL_STREAM_DRAW);
  glDrawArrays(GL_TRIANGLES, 0, (GLsizei)sVerts.size());
  sVerts.clear();
}
void D2::additive(bool on) { if (on != sAdd) { flush(); sAdd = on; } }
static void useFont(const Font& f) {
  if (f.tex != sCurTex) { D2::flush(); sCurTex = f.tex; }
  sWu = f.wu; sWv = f.wv;
}
static inline void pushV(float x, float y, float u, float v, uint32_t c) { sVerts.push_back({x, y, u, v, c}); }
static inline void ensure(size_t n) { if (sVerts.size() + n > 60000) D2::flush(); }
void D2::tri(float x0, float y0, float x1, float y1, float x2, float y2, uint32_t c) {
  useFont(gHud); ensure(3);
  pushV(x0, y0, sWu, sWv, c); pushV(x1, y1, sWu, sWv, c); pushV(x2, y2, sWu, sWv, c);
}
void D2::quad4(float x0, float y0, float x1, float y1, float x2, float y2, float x3, float y3, uint32_t c0, uint32_t c1, uint32_t c2, uint32_t c3) {
  useFont(gHud); ensure(6);
  pushV(x0, y0, sWu, sWv, c0); pushV(x1, y1, sWu, sWv, c1); pushV(x2, y2, sWu, sWv, c2);
  pushV(x0, y0, sWu, sWv, c0); pushV(x2, y2, sWu, sWv, c2); pushV(x3, y3, sWu, sWv, c3);
}
void D2::frect(float x, float y, float w, float h, uint32_t c) { quad4(x, y, x + w, y, x + w, y + h, x, y + h, c, c, c, c); }
void D2::gradV(float x, float y, float w, float h, uint32_t t, uint32_t b) { quad4(x, y, x + w, y, x + w, y + h, x, y + h, t, t, b, b); }
void D2::line(float x0, float y0, float x1, float y1, float th, uint32_t c) {
  float dx = x1 - x0, dy = y1 - y0, l = sqrtf(dx * dx + dy * dy);
  if (l < 1e-4f) return;
  float nx = -dy / l * th * 0.5f, ny = dx / l * th * 0.5f;
  quad4(x0 + nx, y0 + ny, x1 + nx, y1 + ny, x1 - nx, y1 - ny, x0 - nx, y0 - ny, c, c, c, c);
}
void D2::rect(float x, float y, float w, float h, float th, uint32_t c) {
  frect(x, y, w, th, c); frect(x, y + h - th, w, th, c); frect(x, y + th, th, h - 2 * th, c); frect(x + w - th, y + th, th, h - 2 * th, c);
}
void D2::arc(float cx, float cy, float r, float a0, float a1, float th, uint32_t c, int seg) {
  float px = cx + cosf(a0) * r, py = cy + sinf(a0) * r;
  for (int i = 1; i <= seg; i++) {
    float a = a0 + (a1 - a0) * i / seg;
    float x = cx + cosf(a) * r, y = cy + sinf(a) * r;
    line(px, py, x, y, th, c);
    px = x; py = y;
  }
}
void D2::circle(float cx, float cy, float r, float th, uint32_t c, int seg) { arc(cx, cy, r, 0, 2 * PI, th, c, seg); }
void D2::fcircle(float cx, float cy, float r, uint32_t c, int seg) {
  for (int i = 0; i < seg; i++) {
    float a0 = 2 * PI * i / seg, a1 = 2 * PI * (i + 1) / seg;
    tri(cx, cy, cx + cosf(a0) * r, cy + sinf(a0) * r, cx + cosf(a1) * r, cy + sinf(a1) * r, c);
  }
}
float D2::text(const Font& f, const char* s, float x, float y, float size, uint32_t col, int align) {
  float w = f.width(s, size);
  if (align == 1) x -= w * 0.5f; else if (align == 2) x -= w;
  useFont(f);
  float sc = size / f.px, base = y + size * 0.78f, xp = 0, yp = 0;
  stbtt_bakedchar* cd = (stbtt_bakedchar*)f.cdata;
  for (; *s; s++) {
    int c = (unsigned char)*s;
    if (c < 32 || c > 127) continue;
    stbtt_aligned_quad q;
    stbtt_GetBakedQuad(cd, 512, 512, c - 32, &xp, &yp, &q, 1);
    ensure(6);
    float x0 = x + q.x0 * sc, x1 = x + q.x1 * sc, y0 = base + q.y0 * sc, y1 = base + q.y1 * sc;
    pushV(x0, y0, q.s0, q.t0, col); pushV(x1, y0, q.s1, q.t0, col); pushV(x1, y1, q.s1, q.t1, col);
    pushV(x0, y0, q.s0, q.t0, col); pushV(x1, y1, q.s1, q.t1, col); pushV(x0, y1, q.s0, q.t1, col);
  }
  return w;
}
void D2::textf(const Font& f, float x, float y, float size, uint32_t col, int align, const char* fmt, ...) {
  char buf[512];
  va_list ap; va_start(ap, fmt); vsnprintf(buf, sizeof buf, fmt, ap); va_end(ap);
  text(f, buf, x, y, size, col, align);
}
void D2::clip(int x, int y, int w, int h) { flush(); glEnable(GL_SCISSOR_TEST); glScissor(x, sH - y - h, w, h); }
void D2::noclip() { flush(); glDisable(GL_SCISSOR_TEST); }
