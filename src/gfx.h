// OpenGL helpers: shaders, meshes, render targets, 2D batch renderer, text
#pragma once
#include <GL/glew.h>
#include <SDL.h>
#include <string>
#include <vector>
#include <unordered_map>
#include "m3d.h"

// ---------- shaders ----------
struct Shader {
  GLuint id = 0;
  std::unordered_map<std::string, GLint> cache;
  GLint loc(const char* n) {
    auto it = cache.find(n);
    if (it != cache.end()) return it->second;
    GLint l = glGetUniformLocation(id, n);
    cache[n] = l;
    return l;
  }
  void use() const { glUseProgram(id); }
  void f1(const char* n, float a) { glUniform1f(loc(n), a); }
  void f2(const char* n, float a, float b) { glUniform2f(loc(n), a, b); }
  void f3(const char* n, float a, float b, float c) { glUniform3f(loc(n), a, b, c); }
  void f3(const char* n, V3 v) { glUniform3f(loc(n), v.x, v.y, v.z); }
  void f4(const char* n, float a, float b, float c, float d) { glUniform4f(loc(n), a, b, c, d); }
  void i1(const char* n, int a) { glUniform1i(loc(n), a); }
  void m4(const char* n, const M4& m) { glUniformMatrix4fv(loc(n), 1, GL_FALSE, m.m); }
};
bool makeShader(Shader& s, const char* name, const char* vs, const char* fs);

// Per-frame environment uniform block (std140), shared by all shaders
struct EnvData {
  float VP[16];
  float cam[4];     // xyz camera pos, w = time
  float sunDir[4];  // xyz toward sun
  float sunCol[4];
  float skyTop[4];
  float skyHor[4];
  float fog[4];     // x density, y height falloff, z cloud altitude, w cloud cover
  float camR[4];    // right * tanHalfFovX
  float camU[4];    // up * tanHalfFovY
  float camF[4];    // forward
  float misc[4];    // x theme, y night factor, z cloud immersion, w world size
  float misc2[4];   // x height min, y height range, z quality, w unused
};
extern EnvData gEnv;
void envInit();
void envUpload();
extern const char* GLSL_HEAD;  // version + Env block + sky/fog helpers

// ---------- meshes ----------
struct Vtx { float p[3], n[3], c[3], g, e; };  // pos, normal, color, gloss, emissive
struct Mesh {
  GLuint vao = 0, vbo = 0, ebo = 0;
  int nidx = 0;
  float radius = 0;
  void upload(const std::vector<Vtx>& v, const std::vector<uint32_t>& i);
  void draw() const;
  void destroy();
};

// ---------- textures / render targets ----------
GLuint makeTex2D(int w, int h, GLenum internalFmt, GLenum fmt, GLenum type, const void* data, bool mip, bool repeat, bool linear);
struct RT {
  GLuint fbo = 0, tex = 0, depth = 0;
  int w = 0, h = 0;
  void create(int w, int h, GLenum internalFmt, bool withDepth, bool linear = true);
  void destroy();
  void bind() const;
};
void drawFullscreenTri();
void gfxInit();

// ---------- 2D drawing ----------
struct Font {
  GLuint tex = 0;
  float px = 0;
  void* cdata = nullptr;
  float wu = 0, wv = 0;  // white pixel uv
  bool load(const char* path, float pixelHeight);
  float width(const char* s, float size) const;
};
namespace D2 {
void init();
void begin(int w, int h);
void flush();
void additive(bool on);
void line(float x0, float y0, float x1, float y1, float th, uint32_t col);
void frect(float x, float y, float w, float h, uint32_t col);
void rect(float x, float y, float w, float h, float th, uint32_t col);
void tri(float x0, float y0, float x1, float y1, float x2, float y2, uint32_t col);
void quad4(float x0, float y0, float x1, float y1, float x2, float y2, float x3, float y3, uint32_t c0, uint32_t c1, uint32_t c2, uint32_t c3);
void circle(float cx, float cy, float r, float th, uint32_t col, int seg = 40);
void fcircle(float cx, float cy, float r, uint32_t col, int seg = 32);
void arc(float cx, float cy, float r, float a0, float a1, float th, uint32_t col, int seg = 24);
void gradV(float x, float y, float w, float h, uint32_t top, uint32_t bot);
// align: 0 left, 1 center, 2 right. returns width
float text(const Font& f, const char* s, float x, float y, float size, uint32_t col, int align = 0);
void textf(const Font& f, float x, float y, float size, uint32_t col, int align, const char* fmt, ...);
void clip(int x, int y, int w, int h);
void noclip();
}
inline uint32_t RGBA(int r, int g, int b, int a = 255) { return (uint32_t)(r & 255) | ((uint32_t)(g & 255) << 8) | ((uint32_t)(b & 255) << 16) | ((uint32_t)(a & 255) << 24); }
inline uint32_t withA(uint32_t c, float a) { uint32_t al = (uint32_t)(sat(a) * ((c >> 24) & 255)); return (c & 0x00FFFFFF) | (al << 24); }
extern Font gHud, gUi;
