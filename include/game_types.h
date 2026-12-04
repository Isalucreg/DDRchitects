// game_types.h -- shared definitions. Every teammate includes this file,
// so nobody redefines these. Only ONE person edits it (tell the team first).
#ifndef GAME_TYPES_H
#define GAME_TYPES_H

typedef enum { MODE_EASY, MODE_MEDIUM, MODE_HARD, NUM_MODES } Mode;

typedef enum { HIT_MISS, HIT_GOOD, HIT_PERFECT } HitType;

// The four arrow lanes, in the order they appear on the arrow screen.
typedef enum { LANE_LEFT, LANE_DOWN, LANE_UP, LANE_RIGHT, NUM_LANES } Lane;

#endif
