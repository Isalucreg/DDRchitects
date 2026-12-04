#pragma once

// ANIM is set by the PlatformIO environment: 1=easy, 2=medium, 3=hard.
// Only the chosen header is compiled, so only that animation is flashed.
#ifndef ANIM
#define ANIM 1
#endif

#ifdef ANIMATION
#if ANIM == 1
#include "easy_frames.h"
#define FRAMES g_anim1_frames
#elif ANIM == 2
#include "medium_frames.h"
#define FRAMES g_anim2_frames
#elif ANIM == 3
#include "hard_frames.h"
#define FRAMES g_anim3_frames
#else
#error "ANIM must be 1, 2 or 3"
#endif
#endif
