#include "post.h"
#include <cstdio>

Post gPost;

static const char* FS_VS = R"GLSL(
out vec2 vUV;
void main() {
  vec2 p = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));
  vUV = p;
  gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}
)GLSL";

static const char* BRIGHT_FS = R"GLSL(
in vec2 vUV; out vec4 oc; uniform sampler2D uTex; uniform vec2 uTexel;
void main() {
  vec3 c = texture(uTex, vUV + uTexel * vec2(-1.0, -1.0)).rgb + texture(uTex, vUV + uTexel * vec2(1.0, -1.0)).rgb
         + texture(uTex, vUV + uTexel * vec2(-1.0, 1.0)).rgb + texture(uTex, vUV + uTexel * vec2(1.0, 1.0)).rgb;
  c *= 0.25;
  float l = max(c.r, max(c.g, c.b));
  float k = max(l - 1.1, 0.0) / max(l, 1e-3);
  oc = vec4(min(c * k, vec3(24.0)), 1.0);
}
)GLSL";

static const char* BLUR_FS = R"GLSL(
in vec2 vUV; out vec4 oc; uniform sampler2D uTex; uniform vec2 uDir;
void main() {
  vec3 c = texture(uTex, vUV).rgb * 0.2270270;
  c += (texture(uTex, vUV + uDir * 1.3846154).rgb + texture(uTex, vUV - uDir * 1.3846154).rgb) * 0.3162162;
  c += (texture(uTex, vUV + uDir * 3.2307692).rgb + texture(uTex, vUV - uDir * 3.2307692).rgb) * 0.0702703;
  oc = vec4(c, 1.0);
}
)GLSL";

static const char* COMP_FS = R"GLSL(
in vec2 vUV; out vec4 oc;
uniform sampler2D uScene; uniform sampler2D uBloom;
uniform float uExposure, uBloomAmt, uVig, uGB, uHurt, uFlash, uNight, uTime;
vec3 aces(vec3 x) { return clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0); }
void main() {
  vec3 c = texture(uScene, vUV).rgb;
  c += texture(uBloom, vUV).rgb * uBloomAmt;
  c *= uExposure;
  c += vec3(uFlash);
  c = aces(c);
  float l = dot(c, vec3(0.2126, 0.7152, 0.0722));
  c = mix(vec3(l), c, 0.97);
  c = mix(c, c * c * (3.0 - 2.0 * c), 0.22);
  c *= vec3(1.02, 1.0, 0.97);
  vec2 q = vUV - 0.5;
  float r = dot(q, q);
  c *= 1.0 - uVig * smoothstep(0.10, 0.55, r) * 1.6;
  c *= 1.0 - uGB * smoothstep(0.02, 0.2 + 0.1 * (1.0 - uGB), r) * 1.2;
  c = mix(c, vec3(0.8, 0.02, 0.0), uHurt * smoothstep(0.05, 0.4, r));
  c = pow(c, vec3(1.0 / 2.2));
  oc = vec4(c, 1.0);
}
)GLSL";

static const char* FXAA_FS = R"GLSL(
in vec2 vUV; out vec4 oc; uniform sampler2D uTex; uniform vec2 uTexel; uniform int uOn;
float luma(vec3 c) { return dot(c, vec3(0.299, 0.587, 0.114)); }
void main() {
  vec3 rgbM = texture(uTex, vUV).rgb;
  if (uOn == 0) { oc = vec4(rgbM, 1.0); return; }
  vec3 rgbNW = texture(uTex, vUV + vec2(-1.0, -1.0) * uTexel).rgb;
  vec3 rgbNE = texture(uTex, vUV + vec2(1.0, -1.0) * uTexel).rgb;
  vec3 rgbSW = texture(uTex, vUV + vec2(-1.0, 1.0) * uTexel).rgb;
  vec3 rgbSE = texture(uTex, vUV + vec2(1.0, 1.0) * uTexel).rgb;
  float lNW = luma(rgbNW), lNE = luma(rgbNE), lSW = luma(rgbSW), lSE = luma(rgbSE), lM = luma(rgbM);
  float lMin = min(lM, min(min(lNW, lNE), min(lSW, lSE)));
  float lMax = max(lM, max(max(lNW, lNE), max(lSW, lSE)));
  vec2 dir;
  dir.x = -((lNW + lNE) - (lSW + lSE));
  dir.y = ((lNW + lSW) - (lNE + lSE));
  float dirReduce = max((lNW + lNE + lSW + lSE) * 0.25 * 0.125, 1.0 / 128.0);
  float rcpDirMin = 1.0 / (min(abs(dir.x), abs(dir.y)) + dirReduce);
  dir = clamp(dir * rcpDirMin, vec2(-6.0), vec2(6.0)) * uTexel;
  vec3 rgbA = 0.5 * (texture(uTex, vUV + dir * (1.0 / 3.0 - 0.5)).rgb + texture(uTex, vUV + dir * (2.0 / 3.0 - 0.5)).rgb);
  vec3 rgbB = rgbA * 0.5 + 0.25 * (texture(uTex, vUV + dir * -0.5).rgb + texture(uTex, vUV + dir * 0.5).rgb);
  float lB = luma(rgbB);
  oc = vec4((lB < lMin || lB > lMax) ? rgbA : rgbB, 1.0);
}
)GLSL";

void Post::init() {
  makeShader(shBright, "bright", FS_VS, BRIGHT_FS);
  makeShader(shBlur, "blur", FS_VS, BLUR_FS);
  makeShader(shComp, "comp", FS_VS, COMP_FS);
  makeShader(shFxaa, "fxaa", FS_VS, FXAA_FS);
}
void Post::resize(int ow, int oh, float sc) {
  outW = ow; outH = oh; scale = sc;
  rw = std::max(64, (int)(ow * sc)); rh = std::max(64, (int)(oh * sc));
  scene.create(rw, rh, GL_R11F_G11F_B10F, true);
  bloomA.create(std::max(16, rw / 4), std::max(16, rh / 4), GL_R11F_G11F_B10F, false);
  bloomB.create(std::max(16, rw / 4), std::max(16, rh / 4), GL_R11F_G11F_B10F, false);
  ldr.create(rw, rh, GL_RGBA8, false);
}
void Post::beginScene() {
  scene.bind();
  glDisable(GL_SCISSOR_TEST);
  glDepthMask(GL_TRUE);
  glClearColor(0, 0, 0, 1);
  glClearDepth(0.0);
  glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
  glEnable(GL_DEPTH_TEST);
  glDepthFunc(GL_GEQUAL);
}
void Post::endScene(const PostParams& pp) {
  glDisable(GL_DEPTH_TEST);
  glDisable(GL_BLEND);
  glDisable(GL_CULL_FACE);
  glActiveTexture(GL_TEXTURE0);
  if (pp.bloomOn) {
    bloomA.bind();
    shBright.use();
    glBindTexture(GL_TEXTURE_2D, scene.tex);
    shBright.i1("uTex", 0);
    shBright.f2("uTexel", 1.f / scene.w, 1.f / scene.h);
    drawFullscreenTri();
    bloomB.bind();
    shBlur.use();
    shBlur.i1("uTex", 0);
    glBindTexture(GL_TEXTURE_2D, bloomA.tex);
    shBlur.f2("uDir", 1.f / bloomA.w, 0);
    drawFullscreenTri();
    bloomA.bind();
    glBindTexture(GL_TEXTURE_2D, bloomB.tex);
    shBlur.f2("uDir", 0, 1.f / bloomA.h);
    drawFullscreenTri();
    // second, wider pass
    bloomB.bind();
    glBindTexture(GL_TEXTURE_2D, bloomA.tex);
    shBlur.f2("uDir", 2.2f / bloomA.w, 0);
    drawFullscreenTri();
    bloomA.bind();
    glBindTexture(GL_TEXTURE_2D, bloomB.tex);
    shBlur.f2("uDir", 0, 2.2f / bloomA.h);
    drawFullscreenTri();
  }
  ldr.bind();
  shComp.use();
  shComp.i1("uScene", 0); shComp.i1("uBloom", 1);
  glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, scene.tex);
  glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, bloomA.tex);
  shComp.f1("uExposure", pp.exposure);
  shComp.f1("uBloomAmt", pp.bloomOn ? pp.bloom : 0.f);
  shComp.f1("uVig", pp.vignette);
  shComp.f1("uGB", pp.gBlack);
  shComp.f1("uHurt", pp.hurt);
  shComp.f1("uFlash", pp.flash);
  shComp.f1("uNight", pp.night);
  shComp.f1("uTime", pp.time);
  drawFullscreenTri();
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
  glViewport(0, 0, outW, outH);
  shFxaa.use();
  shFxaa.i1("uTex", 0);
  shFxaa.f2("uTexel", 1.f / ldr.w, 1.f / ldr.h);
  shFxaa.i1("uOn", pp.fxaa ? 1 : 0);
  glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, ldr.tex);
  drawFullscreenTri();
}
