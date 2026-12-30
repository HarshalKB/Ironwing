#include "platform.h"
#include <SDL.h>
#include <cstdio>
#ifdef _WIN32
#include <windows.h>
#include <direct.h>
extern "C" {   // laptops with two graphics chips: use the fast one
__declspec(dllexport) DWORD NvOptimusEnablement = 1;
__declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
}
void platformStart() {
  SDL_SetMainReady();
  SDL_SetHint(SDL_HINT_WINDOWS_DPI_AWARENESS, "permonitorv2");
  wchar_t p[MAX_PATH]; DWORD n = GetModuleFileNameW(nullptr, p, MAX_PATH);
  if (!n || n >= MAX_PATH) return;
  while (n && p[n - 1] != L'\\') n--;
  p[n] = 0; _wchdir(p);
  if (!freopen("ironwing-log.txt", "w", stdout)) return;   // a windowed program has no console: keep messages for bug reports
  freopen("ironwing-log.txt", "a", stderr);
  setvbuf(stdout, nullptr, _IONBF, 0); setvbuf(stderr, nullptr, _IONBF, 0);
}
#else
void platformStart() {}                                    // run.sh does this
#endif
void platformError(const char* what, const char* detail) {
  fprintf(stderr, "%s: %s\n", what, detail);
  char b[600]; snprintf(b, sizeof b, "%s\n\n%s", what, detail);
  SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "IRONWING", b, nullptr);
}
