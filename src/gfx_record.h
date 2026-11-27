#pragma once
#include <stdint.h>

// Drawing commands for the GPU presentation of smooth scrolling ( see
// RAP_RenderFrame in rap.cpp and i_sprites.cpp ). While recording, the
// float drawing functions below append a command with the exact position
// instead of drawing into displaybuffer. Otherwise they round the position
// and draw as the integer versions do, so the tick draw is unchanged.

typedef enum
{
    GCMD_SPRITE,           // sprite pic at x, y
    GCMD_LIGHT,            // shape of pic lightened ( ltable )
    GCMD_DARK,             // shape of pic darkened ( dtable )
    GCMD_SHADOW,           // air shadow of pic cast by a ship at x, y
    GCMD_FLAME_UP,         // a = width, b = frame ( FLAME_Up )
    GCMD_FLAME_DOWN,       // a = width, b = frame ( FLAME_Down )
    GCMD_LINE              // x, y to x2, y2 in palette color a
}GFX_CMDTYPE;

typedef struct
{
    int type;              // GFX_CMDTYPE
    const char *pic;       // GFX_PIC sprite, if the command has one
    float x, y;
    float x2, y2;
    int a, b;
}GFX_DRAWCMD;

void GFX_BeginRecord(void);
void GFX_EndRecord(void);
int GFX_IsRecording(void);
void GFX_Record(const GFX_DRAWCMD *cmd);
const GFX_DRAWCMD *GFX_GetRecord(int *count);

// Rounds a drawing position as the integer interpolation does
int GFX_Round(float v);

void GFX_PutSpriteF(char *pic, float x, float y);
void GFX_ShadeShapeF(int opt, char *pic, float x, float y);
void GFX_LineF(float x, float y, float x2, float y2, int color);
