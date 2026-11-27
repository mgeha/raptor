#include <math.h>
#include <stdio.h>
#include <string.h>
#include <unordered_map>
#include <vector>
#include "i_sprites.h"
#include "gfxapi.h"
#include "flame.h"
#include "entypes.h"

// Shading amounts on the 8-bit color scale. The palette has 6-bit colors
// ( shifted left by 2 ), and the light tables add their level to each.
#define LIGHT_ADD   ( 9 * 4 )      // ltable, GFX_InitVideo
#define DARK_SUB    ( 9 * 4 )      // dtable, GFX_InitVideo
#define SHADOW_SUB  ( 6 * 4 )      // sdtable, SHADOW_MakeShades

// Air shadow projection of SHADOW_Draw: the view is at ( 160, 100, 1000 ),
// the shadow plane at z = 1280, the projection distance G3D_DIST
#define SHADOW_SCALE ( (float)G3D_DIST / ( 1280 - 1000 ) )

// Unused textures are freed after this many presents ( ~20 s at 60 Hz )
#define MAX_IDLE 1200

typedef struct
{
    uint32_t hash;         // of the sprite data, to notice reused addresses
    int size;              // bytes of sprite data
    int w, h;
    SDL_Texture *color;    // palette colors, alpha where drawn
    SDL_Texture *mask;     // white, alpha where drawn ( shading )
    unsigned pal_all;      // palette serials the colors were made with
    unsigned pal_cycle;
    bool uses_cycle;       // uses colors from ISPR_CYCLE_START on
    unsigned last_used;
}SPRITETEX;

static SDL_Renderer *ren;
static SDL_BlendMode blend_sub;
static std::unordered_map<const char*, SPRITETEX> sprites;
static std::unordered_map<int, SDL_Texture*> flames;
static unsigned pal_all = 1;       // bumped when colors below the cycle change
static unsigned pal_cycle = 1;     // bumped on any palette change
static unsigned present_count;
static std::vector<uint8_t> pixels, mask;
static std::vector<uint32_t> argb;
static std::vector<SDL_Rect> rects;

static SDL_Texture *
NewTexture(
    int w,
    int h
)
{
    SDL_Texture *tex;

    tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888,
                            SDL_TEXTUREACCESS_STATIC, w, h);

    if (tex != NULL)
    {
#if SDL_VERSION_ATLEAST(2, 0, 12)
        if (SDL_SetTextureScaleMode(tex, SDL_ScaleModeNearest) != 0)
        {
            SDL_DestroyTexture(tex);
            return NULL;
        }
#endif
    }

    return tex;
}

/***************************************************************************
ISPR_Init () - Checks the renderer; false if it can't add and subtract
 ***************************************************************************/
bool
ISPR_Init(
    SDL_Renderer *renderer
)
{
    SDL_Texture *tex;
    bool ok;

    ISPR_Shutdown();
    ren = renderer;
    if (ren == NULL)
        return false;

#if !SDL_VERSION_ATLEAST(2, 0, 12)
    // Without SDL_SetTextureScaleMode the sprites would be filtered
    ren = NULL;
    return false;
#endif

    // dst - src * srcA, alpha unchanged
    blend_sub = SDL_ComposeCustomBlendMode(
        SDL_BLENDFACTOR_SRC_ALPHA, SDL_BLENDFACTOR_ONE,
        SDL_BLENDOPERATION_REV_SUBTRACT,
        SDL_BLENDFACTOR_ZERO, SDL_BLENDFACTOR_ONE,
        SDL_BLENDOPERATION_ADD);

    tex = NewTexture(1, 1);

    if (tex == NULL)
    {
        ren = NULL;
        return false;
    }

    ok = SDL_SetTextureBlendMode(tex, blend_sub) == 0
      && SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_ADD) == 0
      && SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_BLEND) == 0;

    SDL_DestroyTexture(tex);

    if (!ok)
    {
        printf("ISPR_Init: no GPU sprites with this renderer\n");
        ren = NULL;
    }

    return ok;
}

/***************************************************************************
ISPR_Shutdown () - Frees all textures ( before the renderer goes )
 ***************************************************************************/
void
ISPR_Shutdown(
    void
)
{
    for (auto &it : sprites)
    {
        if (it.second.color)
            SDL_DestroyTexture(it.second.color);
        if (it.second.mask)
            SDL_DestroyTexture(it.second.mask);
    }

    for (auto &it : flames)
    {
        SDL_DestroyTexture(it.second);
    }

    sprites.clear();
    flames.clear();
    ren = NULL;
}

/***************************************************************************
ISPR_PaletteChanged () - Colors from start on have changed
 ***************************************************************************/
void
ISPR_PaletteChanged(
    int start
)
{
    pal_cycle++;

    if (start < ISPR_CYCLE_START)
        pal_all++;
}

static uint32_t
Hash(
    const char *data,
    int size
)
{
    uint32_t h = 2166136261u;

    for (int i = 0; i < size; i++)
    {
        h ^= (uint8_t)data[i];
        h *= 16777619u;
    }

    return h;
}

static void
FreeEntry(
    SPRITETEX *e
)
{
    if (e->color)
        SDL_DestroyTexture(e->color);
    if (e->mask)
        SDL_DestroyTexture(e->mask);
}

// Cache entry of a sprite, NULL if its data is broken
static SPRITETEX *
GetEntry(
    const char *pic
)
{
    SPRITETEX entry;
    int size;
    uint32_t hash;

    if (pic == NULL)
    {
        SDL_SetError("Missing sprite data");
        return NULL;
    }
    size = GFX_DecodeSprite(pic, NULL, NULL);

    if (size <= 0)
    {
        SDL_SetError("Invalid sprite dimensions or segments");
        return NULL;
    }

    hash = Hash(pic, size);

    auto it = sprites.find(pic);

    if (it != sprites.end())
    {
        if (it->second.hash == hash && it->second.size == size)
        {
            it->second.last_used = present_count;
            return &it->second;
        }

        // Other data at the same address ( GLB_FreeAll and reload )
        FreeEntry(&it->second);
        sprites.erase(it);
    }

    memset(&entry, 0, sizeof(entry));
    entry.hash = hash;
    entry.size = size;
    entry.w = LE_LONG(((const GFX_PIC*)pic)->width);
    entry.h = LE_LONG(((const GFX_PIC*)pic)->height);
    entry.last_used = present_count;

    return &(sprites[pic] = entry);
}

// Decodes a sprite into pixels/mask
static void
Decode(
    const char *pic,
    SPRITETEX *e
)
{
    pixels.resize(e->w * e->h);
    mask.resize(e->w * e->h);
    argb.resize(e->w * e->h);
    GFX_DecodeSprite(pic, &pixels[0], &mask[0]);
}

static SDL_Texture *
GetColorTexture(
    const char *pic,
    const SDL_Color *palette
)
{
    SPRITETEX *e = GetEntry(pic);
    int i;

    if (e == NULL)
        return NULL;

    if (e->color && ISPR_ColorsValid(e->pal_all, e->pal_cycle, e->uses_cycle,
                                     pal_all, pal_cycle))
    {
        return e->color;
    }

    if (e->color == NULL)
    {
        e->color = NewTexture(e->w, e->h);

        if (e->color == NULL)
            return NULL;

        if (SDL_SetTextureBlendMode(e->color, SDL_BLENDMODE_BLEND) != 0)
        {
            SDL_DestroyTexture(e->color);
            e->color = NULL;
            return NULL;
        }
    }

    Decode(pic, e);
    e->uses_cycle = false;

    for (i = 0; i < e->w * e->h; i++)
    {
        const SDL_Color &c = palette[pixels[i]];

        if (!mask[i])
        {
            argb[i] = 0;
            continue;
        }

        if (pixels[i] >= ISPR_CYCLE_START)
            e->uses_cycle = true;

        argb[i] = 0xff000000u | ((uint32_t)c.r << 16) | ((uint32_t)c.g << 8) | c.b;
    }

    if (SDL_UpdateTexture(e->color, NULL, &argb[0], e->w * 4) != 0)
    {
        SDL_DestroyTexture(e->color);
        e->color = NULL;
        return NULL;
    }
    e->pal_all = pal_all;
    e->pal_cycle = pal_cycle;

    return e->color;
}

static SDL_Texture *
GetMaskTexture(
    const char *pic
)
{
    SPRITETEX *e = GetEntry(pic);
    int i;

    if (e == NULL)
        return NULL;

    if (e->mask)
        return e->mask;

    e->mask = NewTexture(e->w, e->h);

    if (e->mask == NULL)
        return NULL;

    Decode(pic, e);

    for (i = 0; i < e->w * e->h; i++)
    {
        argb[i] = mask[i] ? 0xffffffffu : 0x00ffffffu;
    }

    if (SDL_UpdateTexture(e->mask, NULL, &argb[0], e->w * 4) != 0)
    {
        SDL_DestroyTexture(e->mask);
        e->mask = NULL;
        return NULL;
    }

    return e->mask;
}

static SDL_Texture *
GetFlameTexture(
    int up,
    int frame,
    int width,
    int *height,
    int *top
)
{
    int levels[FLAME_MAXROWS];
    int key, x, y, v;
    SDL_Texture *tex;

    *height = FLAME_GetRows(up, frame, top, levels);

    if (width <= 0 || width > 255)
        return NULL;

    key = (up << 16) | ((frame & 1) << 8) | width;

    auto it = flames.find(key);

    if (it != flames.end())
        return it->second;

    tex = NewTexture(width, *height);

    if (tex == NULL)
        return NULL;

    if (SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_ADD) != 0)
    {
        SDL_DestroyTexture(tex);
        return NULL;
    }
    argb.resize(width * *height);

    for (y = 0; y < *height; y++)
    {
        v = levels[y] * 4;

        if (v > 255)
            v = 255;

        for (x = 0; x < width; x++)
            argb[y * width + x] = 0xff000000u | (v << 16) | (v << 8) | v;
    }

    if (SDL_UpdateTexture(tex, NULL, &argb[0], width * 4) != 0)
    {
        SDL_DestroyTexture(tex);
        return NULL;
    }
    flames[key] = tex;

    return tex;
}

// Target rectangle of game pixels x..x+w, y..y+h; the edges are rounded
// separately so neighbouring rectangles meet
static SDL_Rect
TargetRect(
    float x,
    float y,
    float w,
    float h,
    int wscale,
    int hscale
)
{
    SDL_Rect r;
    int x2, y2;

    r.x = (int)lroundf(x * wscale);
    r.y = (int)lroundf(y * hscale);
    x2 = (int)lroundf((x + w) * wscale);
    y2 = (int)lroundf((y + h) * hscale);
    r.w = x2 - r.x;
    r.h = y2 - r.y;

    return r;
}

// Bresenham line as in GFX_Line, moved by the fraction of its start point
static bool
DrawLine(
    const GFX_DRAWCMD *cmd,
    const SDL_Color *palette,
    int wscale,
    int hscale
)
{
    int x = GFX_Round(cmd->x);
    int y = GFX_Round(cmd->y);
    int x2 = GFX_Round(cmd->x2);
    int y2 = GFX_Round(cmd->y2);
    float fx = cmd->x - x;
    float fy = cmd->y - y;
    int addx = 1, addy = 1;
    int delx = x2 - x, dely = y2 - y;
    int err, maxloop;
    const SDL_Color &c = palette[cmd->a & 255];

    if (delx < 0)
    {
        delx = -delx;
        addx = -addx;
    }
    if (dely < 0)
    {
        dely = -dely;
        addy = -addy;
    }

    err = delx >= dely ? -(dely >> 1) : (delx >> 1);
    maxloop = (delx >= dely ? delx : dely) + 1;

    rects.clear();

    while (maxloop--)
    {
        if (x >= 0 && x < SCREENWIDTH && y >= 0 && y < SCREENHEIGHT)
            rects.push_back(TargetRect(x + fx, y + fy, 1.0f, 1.0f, wscale, hscale));

        if (delx >= dely)
        {
            err += dely;
            x += addx;

            if (err > 0)
            {
                err -= delx;
                y += addy;
            }
        }
        else
        {
            err += delx;
            y += addy;

            if (err > 0)
            {
                err -= dely;
                x += addx;
            }
        }
    }

    if (rects.empty())
        return true;

    return SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_NONE) == 0
        && SDL_SetRenderDrawColor(ren, c.r, c.g, c.b, 255) == 0
        && SDL_RenderFillRects(ren, &rects[0], (int)rects.size()) == 0;
}

static bool
DrawShade(
    SDL_Texture *tex,
    SDL_BlendMode mode,
    int amount,
    const SDL_Rect *dst
)
{
    return SDL_SetTextureBlendMode(tex, mode) == 0
        && SDL_SetTextureColorMod(tex, amount, amount, amount) == 0
        && SDL_RenderCopy(ren, tex, NULL, dst) == 0;
}

// Frees textures that weren't used for a while
static void
Expire(
    void
)
{
    for (auto it = sprites.begin(); it != sprites.end(); )
    {
        if (present_count - it->second.last_used > MAX_IDLE)
        {
            FreeEntry(&it->second);
            it = sprites.erase(it);
        }
        else
            ++it;
    }
}

/***************************************************************************
ISPR_Draw () - Draws the commands into the current render target, which
               shows each game pixel as wscale x hscale pixels
 ***************************************************************************/
bool
ISPR_Draw(
    const GFX_DRAWCMD *cmds,   // INPUT : commands in drawing order
    int count,                 // INPUT : number of commands
    const SDL_Color *palette,  // INPUT : current palette
    int wscale,                // INPUT : target pixels per game pixel
    int hscale
)
{
    const GFX_DRAWCMD *cmd;
    SDL_Texture *tex;
    SDL_Rect dst;
    int i, w, h, height, top;
    float sx, sy;

    if (ren == NULL)
        return false;

    present_count++;

    if ((present_count & 255) == 0)
        Expire();

    for (i = 0, cmd = cmds; i < count; i++, cmd++)
    {
        if (cmd->pic)
        {
            w = LE_LONG(((const GFX_PIC*)cmd->pic)->width);
            h = LE_LONG(((const GFX_PIC*)cmd->pic)->height);
        }
        else
        {
            w = h = 0;
        }

        switch (cmd->type)
        {
        case GCMD_SPRITE:
            tex = GetColorTexture(cmd->pic, palette);
            if (tex == NULL)
                return false;
            dst = TargetRect(cmd->x, cmd->y, (float)w, (float)h, wscale, hscale);
            if (SDL_RenderCopy(ren, tex, NULL, &dst) != 0)
                return false;
            break;

        case GCMD_LIGHT:
        case GCMD_DARK:
            tex = GetMaskTexture(cmd->pic);
            if (tex == NULL)
                return false;
            dst = TargetRect(cmd->x, cmd->y, (float)w, (float)h, wscale, hscale);
            if (!DrawShade(tex, cmd->type == GCMD_LIGHT ? SDL_BLENDMODE_ADD : blend_sub,
                           cmd->type == GCMD_LIGHT ? LIGHT_ADD : DARK_SUB, &dst))
                return false;
            break;

        case GCMD_SHADOW:
            tex = GetMaskTexture(cmd->pic);
            if (tex == NULL)
                return false;
            // SHADOW_Draw: offset from the ship, then projected
            sx = 160 + (cmd->x - 10 - 160) * SHADOW_SCALE;
            sy = 100 + (cmd->y + 20 - 100) * SHADOW_SCALE;
            dst = TargetRect(sx, sy, w * SHADOW_SCALE, h * SHADOW_SCALE, wscale, hscale);
            if (!DrawShade(tex, blend_sub, SHADOW_SUB, &dst))
                return false;
            break;

        case GCMD_FLAME_UP:
        case GCMD_FLAME_DOWN:
            tex = GetFlameTexture(cmd->type == GCMD_FLAME_UP, cmd->b, cmd->a,
                                  &height, &top);
            if (tex == NULL)
                return false;
            dst = TargetRect(cmd->x, cmd->y + top, (float)cmd->a, (float)height,
                             wscale, hscale);
            if (SDL_RenderCopy(ren, tex, NULL, &dst) != 0)
                return false;
            break;

        case GCMD_LINE:
            if (!DrawLine(cmd, palette, wscale, hscale))
                return false;
            break;

        default:
            return false;
        }
    }
    return true;
}
