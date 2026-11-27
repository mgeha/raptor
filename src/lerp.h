#pragma once

// Interpolation between game ticks for smooth scrolling ( see RAP_RenderFrame
// in rap.cpp ). Objects keep the position they were drawn at in the previous
// tick ( *_SavePositions at the start of a tick ). Between ticks the sky is
// redrawn with g_lerp in 0..1; during the regular tick draw g_lerp is 1, so
// every LERP returns the current position.

extern float g_lerp;

// Added to the y position of things on the ground ( ground enemies, their
// shadows, ground anims ) when the ground has moved on further than g_lerp
// covers: in the present right after a tick the sky shows that tick, while
// the ground already moves towards the next one. 0 except while recording
// for the GPU ( RAP_RenderFrame ).
extern float g_ground_dy;

// Moves larger than this per tick are jumps ( respawn, reuse ), not motion
#define LERP_MAXSTEP 64

static inline int
LERP(
    int prev,              // INPUT : position at the previous tick
    int cur                // INPUT : position at this tick
)
{
    int d = cur - prev;

    if (g_lerp >= 1.0f || d > LERP_MAXSTEP || d < -LERP_MAXSTEP)
        return cur;

    return prev + (int)(d * g_lerp + (d < 0 ? -0.5f : 0.5f));
}

// Same as LERP, without rounding
static inline float
LERPF(
    int prev,              // INPUT : position at the previous tick
    int cur                // INPUT : position at this tick
)
{
    int d = cur - prev;

    if (g_lerp >= 1.0f || d > LERP_MAXSTEP || d < -LERP_MAXSTEP)
        return (float)cur;

    return prev + d * g_lerp;
}
