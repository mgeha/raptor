#include "SDL.h"

// Only the renderer under test uses these wrappers. The test can fail one SDL
// operation while still using real textures, blending and pixel readback.
int test_fail_upload, test_fail_create, test_fail_copy;

static SDL_Texture *Test_CreateTexture(SDL_Renderer *renderer, Uint32 format,
                                     int access, int w, int h)
{
    if (test_fail_create && --test_fail_create == 0)
    {
        SDL_SetError("test: texture creation failed");
        return nullptr;
    }
    return SDL_CreateTexture(renderer, format, access, w, h);
}

static int Test_UpdateTexture(SDL_Texture *texture, const SDL_Rect *rect,
                              const void *pixels, int pitch)
{
    if (test_fail_upload && --test_fail_upload == 0)
        return SDL_SetError("test: texture upload failed");
    return SDL_UpdateTexture(texture, rect, pixels, pitch);
}

static int Test_RenderCopy(SDL_Renderer *renderer, SDL_Texture *texture,
                           const SDL_Rect *src, const SDL_Rect *dst)
{
    if (test_fail_copy && --test_fail_copy == 0)
        return SDL_SetError("test: render copy failed");
    return SDL_RenderCopy(renderer, texture, src, dst);
}

#define SDL_CreateTexture Test_CreateTexture
#define SDL_UpdateTexture Test_UpdateTexture
#define SDL_RenderCopy Test_RenderCopy
#include "../src/i_sprites.cpp"
