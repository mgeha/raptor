#pragma once
#include <stdint.h>
#include "SDL_pixels.h"

// CPU-only layer classification; each row contains SCREENWIDTH pixels.
// A covered foreground pixel is opaque regardless of its palette index.
void I_BuildLayerRow(const uint8_t *screen, const uint8_t *ground,
                     const uint8_t *light, const uint8_t *coverage,
                     const SDL_Color *palette, uint32_t *sky, uint32_t *add,
                     int x0, int x1);
