#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "common.h"
#include "gfxapi.h"
#include "entypes.h"

static uint8_t *coverage_mask;
static char *coverage_base;
static bool coverage_shading;

void GFX_SetCoverageTarget(uint8_t *mask, char *base, bool shade_is_foreground)
{
    coverage_mask = mask;
    coverage_base = base;
    coverage_shading = shade_is_foreground;
}

void GFX_MarkCoverage(char *dest, int length, bool shading)
{
    if (!coverage_mask || (shading && !coverage_shading) || length <= 0)
        return;

    // Integer addresses also reject writes into a different work buffer.
    uintptr_t address = reinterpret_cast<uintptr_t>(dest);
    uintptr_t base = reinterpret_cast<uintptr_t>(coverage_base);
    if (address < base || address - base >= SCREENWIDTH * SCREENHEIGHT)
        return;
    size_t offset = address - base;
    size_t count = static_cast<size_t>(length);
    if (count > SCREENWIDTH * SCREENHEIGHT - offset)
        count = SCREENWIDTH * SCREENHEIGHT - offset;
    memset(coverage_mask + offset, 1, count);
}

/*==========================================================================
   GFX_ScaleLine() - Does the scale from scale table ( _stable )
 ==========================================================================*/
void 
GFX_ScaleLine(
    char *outmem, 
    char *inmem
)
{
    int loop;
    
    for (loop = tablelen - 1; loop >= 0; loop--)
    {
        *outmem = *(inmem + stable[loop]);
        GFX_MarkCoverage(outmem, 1);
        outmem++;
    }
}

/*==========================================================================
   GFX_CScaleLine() - scale from scale table (_stable) color 0 transparent 
 ==========================================================================*/
void 
GFX_CScaleLine(
    char *outmem, 
    char *inmem
)
{
    int loop;
    
    for (loop = tablelen - 1; loop >= 0; loop--)
    {
        char px = *(inmem + stable[loop]);
        
        if (px)
        {
            *outmem = px;
            GFX_MarkCoverage(outmem, 1);
        }
        
        outmem++;
    }
}

/*==========================================================================
   GFX_DisplayScreen() - Puts Display Buffer into Video memory
 ==========================================================================*/
void 
GFX_DisplayScreen(
    void
)
{
    int loop;
    char *src = &displaybuffer[ud_y * SCREENWIDTH + ud_x];
    char *dest = &displayscreen[ud_y * SCREENWIDTH + ud_x];
    
    if (ud_lx == SCREENWIDTH)
    {
        memcpy(dest, src, SCREENWIDTH * ud_ly);
    }
    else
    {
        for (loop = 0; loop < ud_ly; loop++)
        {
            memcpy(dest, src, ud_lx);
            
            dest += SCREENWIDTH;
            
            src += SCREENWIDTH;
        }
    }
    
    update_start = 0;
}

/*==========================================================================
   GFX_ShadeSprite() -
 ==========================================================================*/
void 
GFX_ShadeSprite(
    char *dest, 
    char *inmem, 
    char *dtable
)
{
    GFX_PIC* h = (GFX_PIC*)inmem;
    GFX_SPRITE* ah = (GFX_SPRITE*)inmem;

    while ((int16_t)LE_LONG(ah->offset) != -1)
    {
        char* d = dest + (uint16_t)LE_LONG(ah->offset);
        GFX_MarkCoverage(d, (uint16_t)LE_LONG(h->width), true);

        for (int loop = 0; loop < (uint16_t)LE_LONG(h->width); loop++, d++)
            *d = dtable[(uint8_t)*d];

        h = (GFX_PIC*)((char*)&h->height + (uint16_t)LE_LONG(h->width));
        ah = (GFX_SPRITE*)h;
    }
}

/*==========================================================================
   GFX_DrawSprite() -
 ==========================================================================*/
void 
GFX_DrawSprite(
    char *dest, 
    char *inmem
)
{
    GFX_PIC* h = (GFX_PIC*)inmem;
    GFX_SPRITE* ah = (GFX_SPRITE*)inmem;
    
    while ((int16_t)LE_LONG(ah->offset) != -1)
    {
        memcpy(dest + (uint16_t)LE_LONG(ah->offset), (char*)&h->height, (uint16_t)LE_LONG(h->width));
        GFX_MarkCoverage(dest + (uint16_t)LE_LONG(ah->offset), (uint16_t)LE_LONG(h->width));

        h = (GFX_PIC*)((char*)&h->height + (uint16_t)LE_LONG(h->width));
        ah = (GFX_SPRITE*)h;
    }
}

/*==========================================================================
   GFX_DrawChar() -
 ==========================================================================*/
void 
GFX_DrawChar(
    char *dest, 
    char *inmem, 
    int width, 
    int height, 
    int addx, 
    int color
)
{
    do
    {
        for (int loop = 0; loop < width; loop++)
        {
            if (*inmem)
            {
                *dest = color + *inmem;
                GFX_MarkCoverage(dest, 1);
            }
            
            dest++;
            inmem++;
        }
        
        inmem += addx;
        dest += SCREENWIDTH - width;
    
    } while (--height);
}

/*==========================================================================
   GFX_Shade() - Remaps Bytes according to shade table 
 ==========================================================================*/
void 
GFX_Shade(
    char *outmem, 
    int maxlen, 
    char *dtable
)
{
    GFX_MarkCoverage(outmem, maxlen, true);
    for (int loop = 0; loop < maxlen; loop++)
    {
        outmem[loop] = dtable[(uint8_t)outmem[loop]];
    }
}

/*==========================================================================
   GFX_PutPic() - Puts Picture into buffer 
 ==========================================================================*/
void 
GFX_PutPic(
    void
)
{
    char *p = &displaybuffer[gfx_xp + gfx_yp * SCREENWIDTH];
    char *src = gfx_inmem;
    
    for (int loop = 0; loop < gfx_ly; loop++)
    {
        memcpy(p, src, gfx_lx);
        GFX_MarkCoverage(p, gfx_lx);
        
        p += SCREENWIDTH;
        
        src += gfx_lx + gfx_imga;
    }
}

/*==========================================================================
   GFX_PutMaskPic() - Puts Picture into buffer with color 0 see thru
 ==========================================================================*/
void 
GFX_PutMaskPic(
    void
)
{
    char *p = &displaybuffer[gfx_xp + gfx_yp * SCREENWIDTH];
    char *src = gfx_inmem;
    
    for (int loop = 0; loop < gfx_ly; loop++)
    {
        for (int i = 0; i < gfx_lx; i++)
        {
            if (src[i] != 0)
            {
                p[i] = src[i];
                GFX_MarkCoverage(p + i, 1);
            }
        }
        
        p += SCREENWIDTH;
        
        src += gfx_lx + gfx_imga;
    }
}

