#pragma once
#include "SDL.h"
#include "gfx_record.h"

// GPU drawing of the recorded commands ( gfx_record.h ) for smooth
// scrolling: sprites, shading and lines at sub-pixel positions, drawn into
// the current render target, which is the screen upscaled by an integer
// factor ( DrawScene in i_video.cpp ).

// False if the renderer can't do the needed blend modes
bool ISPR_Init(SDL_Renderer *renderer);
void ISPR_Shutdown(void);
void ISPR_PaletteChanged(int start);
// False on a texture or drawing failure; the caller must present the CPU frame.
bool ISPR_Draw(const GFX_DRAWCMD *cmds, int count, const SDL_Color *palette,
               int wscale, int hscale);

// Index of the first palette color that changes during play
// ( RAP_PaletteStuff ); sprites using these colors are converted again
// whenever the palette changes
#define ISPR_CYCLE_START 240

// True if a color texture made with the palette serials all/cycle is still
// valid now ( palette serials now_all/now_cycle )
static inline bool
ISPR_ColorsValid(unsigned all, unsigned cycle, bool uses_cycle,
                 unsigned now_all, unsigned now_cycle)
{
    return all == now_all && (!uses_cycle || cycle == now_cycle);
}
