#pragma once
#include <cstdint>
#define SDL_h_
struct SDL_Window;
struct SDL_Renderer;
struct SDL_Texture;
struct SDL_mutex;
typedef int SDL_Keycode;
typedef int SDL_KeyCode;
typedef int SDL_Keymod;
#define SDLK_UNKNOWN 0
static inline uint64_t SDL_GetPerformanceCounter() { return 0; }
static inline uint64_t SDL_GetPerformanceFrequency() { return 1000000; }
static inline uint32_t SDL_GetTicks() { return 0; }
static inline void SDL_Delay(uint32_t) {}
