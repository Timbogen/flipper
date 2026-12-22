// Just enough SDL for game/flipper.c to compile to WebAssembly. The page
// supplies the picture and the buttons, so nothing here has to work.
#pragma once
#include <stddef.h>
#include <stdint.h>
typedef uint8_t Uint8;
typedef int16_t Sint16;
typedef uint32_t Uint32;
typedef uint32_t SDL_AudioDeviceID;
#define SDL_arraysize(a) (sizeof(a) / sizeof((a)[0]))
#define SDL_min(a, b) ((a) < (b) ? (a) : (b))
static inline void SDL_LockAudioDevice(SDL_AudioDeviceID d) { (void)d; }
static inline void SDL_UnlockAudioDevice(SDL_AudioDeviceID d) { (void)d; }
static inline char *SDL_GetPrefPath(const char *org, const char *app) { (void)org; (void)app; return NULL; }
static inline void SDL_free(void *p) { (void)p; }
