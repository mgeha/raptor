#include <stdint.h>
#include "common.h"
#include "flame.h"
#include "rap.h"
#include "gfxapi.h"
#include "windows.h"
#include "gfx_record.h"

#define MAX_SHADES 8

char stmem[MAX_SHADES * 512];

static char *_stable[MAX_SHADES];

/***************************************************************************
FLAME_Init () - Inits Flame Tables and stuff
 ***************************************************************************/
void 
FLAME_Init(
    void
)
{
    int loop;
    
    for (loop = 0; loop < MAX_SHADES; loop++)
    {
        _stable[loop] = &stmem[loop * 512];
        
        _stable[loop] = (char*)(((intptr_t)_stable[loop] + 255) & ~255);
        
        GFX_MakeLightTable(palette, _stable[loop], (MAX_SHADES - loop) * 2);
    }
}

/***************************************************************************
FLAME_InitShades () - Inits shading stuff
 ***************************************************************************/
void 
FLAME_InitShades(
    void
)
{
    int loop;
    
    for (loop = 0; loop < MAX_SHADES; loop++)
    {
        GFX_MakeLightTable(palette, _stable[loop], (MAX_SHADES - loop) * 2);
    }
}

/***************************************************************************
FLAME_Up () - Shows Flame shooting upward
 ***************************************************************************/
void 
FLAME_Up(
    int ix,               // INPUT : x position
    int iy,               // INPUT : y position
    int width,            // INPUT : width of shade
    int frame             // INPUT : frame
)
{
    char *outbuf;
    int y, addx, loop, num;
    unsigned int curs;
    int height[2] = {
        5, 10
    };

    if (opt_detail < 1)
        return;

    frame = frame % 2;
    
    iy -= height[frame] - 1;
    
    if (!GFX_ClipLines(0, &ix, &iy, &width, &height[frame]))
        return;

    y = iy;
    
    addx = (MAX_SHADES << 16) / height[frame];
    curs = addx * (height[frame] - 1);
    
    for (loop = 0; loop < height[frame]; loop++)
    {
        outbuf = displaybuffer + ix + ylookup[y];
        
        y++;
        
        num = curs >> 16;
        
        if (num >= 8)
            EXIT_Error("flame > 8 %u", curs >> 16);

        if (num < 0)
            EXIT_Error("flame < 0");

        GFX_Shade(outbuf, width, _stable[num]);
        
        curs -= addx;
    }
}

/***************************************************************************
FLAME_GetRows () - Shape of an unclipped flame for the GPU presentation:
                   its height, the offset of its top row from iy and the
                   light level ( 0..63 ) added in each row
 ***************************************************************************/
int                        // RETURN: height in rows
FLAME_GetRows(
    int up,                // INPUT : TRUE = FLAME_Up, FALSE = FLAME_Down
    int frame,             // INPUT : frame
    int *top,              // OUTPUT: top row relative to iy
    int levels[FLAME_MAXROWS] // OUTPUT: light level per row
)
{
    int loop, addx, num, height;
    unsigned int curs;

    frame = frame % 2;

    if (frame < 0)
        frame = -frame;

    height = up ? (frame ? 10 : 5) : (frame ? 12 : 8);
    addx = (MAX_SHADES << 16) / height;

    *top = up ? -(height - 1) : 0;
    curs = up ? addx * (height - 1) : 0;

    for (loop = 0; loop < height; loop++)
    {
        num = curs >> 16;

        if (num >= MAX_SHADES)
            num = MAX_SHADES - 1;

        levels[loop] = (MAX_SHADES - num) * 2;

        if (up)
            curs -= addx;
        else
            curs += addx;
    }

    return height;
}

/***************************************************************************
FLAME_UpF () - FLAME_Up at a float position ( recorded for the GPU, see
               gfx_record.h )
 ***************************************************************************/
void
FLAME_UpF(
    float ix,              // INPUT : x position
    float iy,              // INPUT : y position
    int width,             // INPUT : width of shade
    int frame              // INPUT : frame
)
{
    GFX_DRAWCMD cmd = { GCMD_FLAME_UP, NULL, ix, iy, 0.0f, 0.0f, width, frame };

    if (!GFX_IsRecording())
    {
        FLAME_Up(GFX_Round(ix), GFX_Round(iy), width, frame);
        return;
    }

    if (opt_detail < 1)
        return;

    GFX_Record(&cmd);
}

/***************************************************************************
FLAME_DownF () - FLAME_Down at a float position ( recorded for the GPU )
 ***************************************************************************/
void
FLAME_DownF(
    float ix,              // INPUT : x position
    float iy,              // INPUT : y position
    int width,             // INPUT : width of shade
    int frame              // INPUT : frame
)
{
    GFX_DRAWCMD cmd = { GCMD_FLAME_DOWN, NULL, ix, iy, 0.0f, 0.0f, width, frame };

    if (!GFX_IsRecording())
        FLAME_Down(GFX_Round(ix), GFX_Round(iy), width, frame);
    else
        GFX_Record(&cmd);
}

/***************************************************************************
FLAME_Down () - Shows Flame shooting downward
 ***************************************************************************/
void 
FLAME_Down(
    int ix,                // INPUT : x position
    int iy,                // INPUT : y position
    int width,             // INPUT : width of shade
    int frame              // INPUT : frame
)
{
    char *outbuf;
    int y, loop, addx;
    unsigned int curs;
    int height[2] = {
        8, 12
    };
    
    frame = frame % 2;
    
    if (!GFX_ClipLines(0, &ix, &iy, &width, &height[frame]))
        return;
    
    y = iy;
    
    curs = 0;
    addx = (MAX_SHADES << 16) / height[frame];
    
    for (loop = 0; loop < height[frame]; loop++)
    {
        outbuf = displaybuffer + ix + ylookup[y];
        
        y++;
        
        GFX_Shade(outbuf, width, _stable[curs >> 16]);
        
        curs += addx;
    }
}
