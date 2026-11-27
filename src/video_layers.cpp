#include "video_layers.h"
#include "gfxapi.h"

void I_BuildLayerRow(const uint8_t *screen, const uint8_t *ground,
                     const uint8_t *light, const uint8_t *coverage,
                     const SDL_Color *palette, uint32_t *sky, uint32_t *add,
                     int x0, int x1)
{
    for (int x = 0; x < SCREENWIDTH; ++x)
    {
        const SDL_Color &color = palette[screen[x]];
        sky[x] = 0xff000000u | (uint32_t(color.r) << 16)
               | (uint32_t(color.g) << 8) | color.b;
        if (add)
            add[x] = 0;

        if (x < x0 || x >= x1 || coverage[x])
            continue;
        if (screen[x] == ground[x])
            sky[x] = 0;
        else if (light && add && screen[x] == light[x])
        {
            int r = palette[light[x]].r - palette[ground[x]].r;
            int g = palette[light[x]].g - palette[ground[x]].g;
            int b = palette[light[x]].b - palette[ground[x]].b;
            add[x] = 0xff000000u | (r > 0 ? uint32_t(r) << 16 : 0)
                   | (g > 0 ? uint32_t(g) << 8 : 0) | (b > 0 ? b : 0);
            sky[x] = 0;
        }
    }
}
