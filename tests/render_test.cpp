#include "SDL.h"
#include "gfxapi.h"
#include "i_video.h"
#include "video_layers.h"
#include "gfx_record.h"
#include "i_sprites.h"
#include "entypes.h"
#include "flame.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

// The CPU rasterizer needs no window, assets or game initialization.
uint8_t *I_VideoBuffer;
char *palette;
int opt_detail = 1;
extern int test_fail_upload, test_fail_create, test_fail_copy;
void I_GetEvent() {}
void I_Idle() {}
void I_InitGraphics(uint8_t *) {}
void I_ShutdownGraphics() {}
void I_FinishUpdate() {}
void I_SetPalette(uint8_t *, int) {}
void I_GetPalette(uint8_t *) {}

#define CHECK(condition) do { if (!(condition)) { \
    std::fprintf(stderr, "line %d: %s\n", __LINE__, #condition); std::exit(1); \
} } while (0)

static const int size = SCREENWIDTH * SCREENHEIGHT;
static char image[size + 2];
static uint8_t mask[size + 2];

static void reset(bool hud = false)
{
    std::memset(image, 0xa5, sizeof(image));
    std::memset(mask, 0xa5, sizeof(mask));
    displaybuffer = image + 1;
    std::memset(displaybuffer, 7, size);
    std::memset(mask + 1, 0, size);
    for (int y = 0; y < SCREENHEIGHT; ++y)
        ylookup[y] = y * SCREENWIDTH;
    update_start = 0;
    GFX_SetCoverageTarget(mask + 1, displaybuffer, hud);
}

static void guards()
{
    CHECK(static_cast<uint8_t>(image[0]) == 0xa5);
    CHECK(static_cast<uint8_t>(image[size + 1]) == 0xa5);
    CHECK(mask[0] == 0xa5 && mask[size + 1] == 0xa5);
}

static int covered()
{
    int count = 0;
    for (int i = 1; i <= size; ++i)
        count += mask[i] != 0;
    return count;
}

static void append(std::vector<char> &data, const void *p, size_t bytes)
{
    const char *first = static_cast<const char *>(p);
    data.insert(data.end(), first, first + bytes);
}

static std::vector<char> sprite()
{
    std::vector<char> data;
    GFX_PIC header = { GSPRITE, 0, 0, LE_LONG(3), LE_LONG(2) };
    append(data, &header, sizeof(header));
    GFX_SPRITE first = { 0, 0, 0, LE_LONG(2) };
    append(data, &first, sizeof(first));
    const char pixels[] = { 0, 7 };
    append(data, pixels, sizeof(pixels));
    GFX_SPRITE second = { LE_LONG(1), LE_LONG(1), LE_LONG(321), LE_LONG(2) };
    append(data, &second, sizeof(second));
    append(data, pixels, sizeof(pixels));
    GFX_SPRITE end = { 0, 0, LE_LONG(-1), 0 };
    append(data, &end, sizeof(end));
    return data;
}

static void test_sprites()
{
    std::vector<char> data = sprite();
    const int positions[][2] = { {10, 10}, {-1, 10}, {319, 10}, {10, -1}, {10, 199} };
    for (const auto &position : positions)
    {
        reset();
        GFX_PutSprite(data.data(), position[0], position[1]);
        const int dx[] = {0, 1, 1, 2}, dy[] = {0, 0, 1, 1};
        uint8_t expected[size] = {};
        for (int i = 0; i < 4; ++i)
        {
            int x = position[0] + dx[i], y = position[1] + dy[i];
            if (x >= 0 && x < SCREENWIDTH && y >= 0 && y < SCREENHEIGHT)
                expected[y * SCREENWIDTH + x] = 1;
        }
        CHECK(std::memcmp(mask + 1, expected, size) == 0);
        guards();

        // Sky lighting does not occupy pixels; the same HUD shading does.
        char shade[256];
        for (int i = 0; i < 256; ++i) shade[i] = static_cast<char>(i);
        ltable = shade;
        reset();
        GFX_ShadeShape(LIGHT, data.data(), position[0], position[1]);
        CHECK(covered() == 0);
        reset(true);
        GFX_ShadeShape(LIGHT, data.data(), position[0], position[1]);
        CHECK(std::memcmp(mask + 1, expected, size) == 0);
        guards();
    }
    reset();
    gfx_shade_only = 1;
    GFX_PutSprite(data.data(), 10, 10);
    GFX_Line(10, 10, 10, 20, 0);
    gfx_shade_only = 0;
    CHECK(covered() == 0);
}

static void test_primitives()
{
    reset();
    GFX_Line(320, 0, 320, 200, 7);
    CHECK(covered() == 0);
    GFX_Line(319, 0, 319, 200, 7);
    CHECK(covered() == 200);
    guards();
    reset();
    GFX_Line(-2, 0, 2, 0, 0);
    CHECK(covered() == 3);
    reset();
    GFX_ColorBox(-1, -1, 3, 3, 7);
    CHECK(covered() == 4);
    GFX_HLine(318, 199, 4, 7);
    GFX_VLine(319, 198, 4, 7);
    CHECK(covered() == 7);
    guards();

    char shade[256];
    for (int i = 0; i < 256; ++i) shade[i] = static_cast<char>(i);
    ltable = dtable = gtable = shade;
    reset();
    GFX_Shade(displaybuffer, 5, shade);
    GFX_VShadeLine(LIGHT, 1, 1, 3);
    CHECK(covered() == 0);
    GFX_SetCoverageTarget(mask + 1, displaybuffer, true);
    GFX_Shade(displaybuffer, 5, shade);
    GFX_VShadeLine(LIGHT, 1, 1, 3);
    CHECK(covered() == 8);
    reset(true);
    GFX_LightBox(UPPER_LEFT, 10, 10, 5, 5);
    CHECK(covered() == 15); // existing LightBox omits its top-right corner

    std::vector<char> fontdata(sizeof(FONT) + 2, 0);
    FONT font = {};
    font.height = LE_LONG(1);
    font.charofs['A'] = LE_SHORT(0);
    font.width['A'] = 2;
    std::memcpy(fontdata.data(), &font, sizeof(font));
    fontdata[sizeof(FONT) + 1] = 1;
    reset();
    char text[] = "A";
    GFX_Print(10, 10, text, reinterpret_cast<FONT *>(fontdata.data()), 7);
    CHECK(covered() == 1 && mask[1 + 10 * SCREENWIDTH + 11]);
    CHECK(!mask[1 + 10 * SCREENWIDTH + 10]);
    guards();

    reset();
    char pixels[] = {0, 7, 0};
    gfx_inmem = pixels;
    gfx_xp = 10; gfx_yp = 10;
    gfx_lx = 3; gfx_ly = 1; gfx_imga = 0;
    GFX_PutMaskPic();
    CHECK(covered() == 1 && mask[1 + 10 * SCREENWIDTH + 11]);
    reset();
    GFX_PutPic();
    CHECK(covered() == 3); // opaque pictures include palette index zero
    guards();

    reset();
    GFX_SetCoverageTarget(nullptr, nullptr);
    GFX_ColorBox(0, 0, 10, 10, 0);
    CHECK(covered() == 0);
    reset();
    CHECK(covered() == 0); // no coverage retained by the next frame
}

static void test_layers()
{
    SDL_Color palette[256] = {};
    palette[0] = {0, 0, 0, 255};
    palette[7] = {10, 20, 30, 255};
    palette[8] = {30, 50, 70, 255};
    uint8_t screen[SCREENWIDTH], ground[SCREENWIDTH], light[SCREENWIDTH], coverage[SCREENWIDTH] = {};
    uint32_t sky[SCREENWIDTH], add[SCREENWIDTH];
    std::memset(screen, 7, sizeof(screen));
    std::memset(ground, 7, sizeof(ground));
    std::memset(light, 8, sizeof(light));
    coverage[2] = 1;                      // same color as the ground
    screen[3] = 8; coverage[3] = 1;       // same color as the lighting
    screen[4] = 8;                        // lighting without a sprite
    screen[5] = ground[5] = 0; coverage[5] = 1;
    I_BuildLayerRow(screen, ground, light, coverage, palette, sky, add, 1, 319);
    CHECK(sky[0] == 0xff0a141eu && sky[319] == 0xff0a141eu);
    CHECK(sky[1] == 0 && sky[2] == 0xff0a141eu);
    CHECK(sky[3] == 0xff1e3246u && add[3] == 0);
    CHECK(sky[4] == 0 && add[4] == 0xff141e28u);
    CHECK(sky[5] == 0xff000000u);
    I_BuildLayerRow(screen, ground, nullptr, coverage, palette, sky, nullptr, 1, 319);
    CHECK(sky[1] == 0 && sky[4] == 0xff1e3246u); // no additive renderer
    CHECK(sky[2] == 0xff0a141eu && sky[5] == 0xff000000u);

    // Feed an actual rasterized sprite through production layer classification.
    reset();
    std::vector<char> data = sprite();
    GFX_PutSprite(data.data(), 10, 10);
    screen[10] = 0; screen[11] = 7;
    ground[10] = 0;
    I_BuildLayerRow(reinterpret_cast<uint8_t *>(displaybuffer + 10 * SCREENWIDTH),
                    ground, light, mask + 1 + 10 * SCREENWIDTH, palette, sky, add, 0, 320);
    CHECK(sky[10] == 0xff000000u && sky[11] == 0xff0a141eu && sky[12] == 0);
    guards();
}

// GPU sprites: decoding, recording and the float drawing functions
static void test_record()
{
    std::vector<char> data = sprite();

    // Decoding gives the pixels and coverage GFX_PutSprite draws
    uint8_t pixels[6], cover[6];
    CHECK(GFX_DecodeSprite(data.data(), pixels, cover) == (int)data.size());
    CHECK(GFX_DecodeSprite(data.data(), nullptr, nullptr) == (int)data.size());
    reset();
    std::memset(displaybuffer, 9, size);
    GFX_PutSprite(data.data(), 0, 0);
    for (int y = 0; y < 2; ++y)
        for (int x = 0; x < 3; ++x)
        {
            CHECK(cover[y * 3 + x] == mask[1 + y * SCREENWIDTH + x]);
            if (cover[y * 3 + x])
                CHECK(pixels[y * 3 + x] == (uint8_t)displaybuffer[y * SCREENWIDTH + x]);
        }
    CHECK(cover[0] && pixels[0] == 0); // index 0 inside a segment is drawn

    // A segment outside the sprite is rejected
    std::vector<char> bad = data;
    GFX_SPRITE *second = reinterpret_cast<GFX_SPRITE *>(bad.data() + sizeof(GFX_PIC)
                                                        + sizeof(GFX_SPRITE) + 2);
    second->x = LE_LONG(2);
    CHECK(GFX_DecodeSprite(bad.data(), pixels, cover) == 0);
    second->x = LE_LONG(1);
    second->length = LE_LONG(0x7fffffff);  // x + length would overflow
    CHECK(GFX_DecodeSprite(bad.data(), nullptr, nullptr) == 0);

    // Oversized headers are rejected before anything is allocated
    bad = data;
    GFX_PIC *header = reinterpret_cast<GFX_PIC *>(bad.data());
    header->width = LE_LONG(0x10000);
    header->height = LE_LONG(0x10000);
    CHECK(GFX_DecodeSprite(bad.data(), nullptr, nullptr) == 0);

    // Not recording: rounded, drawn like the integer versions
    reset();
    GFX_PutSpriteF(data.data(), 10.4f, 9.5f);
    std::vector<uint8_t> rounded(mask + 1, mask + 1 + size);
    reset();
    GFX_PutSprite(data.data(), 10, 10);
    CHECK(std::memcmp(rounded.data(), mask + 1, size) == 0);
    reset();
    GFX_LineF(-1.6f, 0.0f, 2.4f, 0.0f, 7);
    CHECK(covered() == 3);
    CHECK(GFX_Round(-0.5f) == 0 && GFX_Round(-0.6f) == -1 && GFX_Round(2.5f) == 3);

    // Recording: nothing is drawn, the commands keep the exact positions
    reset();
    GFX_BeginRecord();
    CHECK(GFX_IsRecording());
    GFX_PutSpriteF(data.data(), 10.25f, 20.75f);
    GFX_ShadeShapeF(LIGHT, data.data(), 1.5f, 2.5f);
    GFX_ShadeShapeF(DARK, data.data(), 3.0f, 4.0f);
    GFX_ShadeShapeF(GREY, data.data(), 3.0f, 4.0f); // not used in play
    GFX_LineF(1.5f, 2.0f, 30.0f, 40.0f, 64);
    GFX_EndRecord();
    CHECK(!GFX_IsRecording());
    CHECK(covered() == 0);
    guards();

    int count = 0;
    const GFX_DRAWCMD *cmds = GFX_GetRecord(&count);
    CHECK(count == 4);
    CHECK(cmds[0].type == GCMD_SPRITE && cmds[0].pic == data.data());
    CHECK(cmds[0].x == 10.25f && cmds[0].y == 20.75f);
    CHECK(cmds[1].type == GCMD_LIGHT && cmds[1].x == 1.5f);
    CHECK(cmds[2].type == GCMD_DARK && cmds[2].y == 4.0f);
    CHECK(cmds[3].type == GCMD_LINE && cmds[3].a == 64 && cmds[3].x2 == 30.0f);

    // The list stays until the next recording starts
    GFX_PutSpriteF(data.data(), 0.0f, 0.0f);
    GFX_GetRecord(&count);
    CHECK(count == 4);
    GFX_BeginRecord();
    GFX_EndRecord();
    CHECK(GFX_GetRecord(&count) == nullptr && count == 0);

    // Color textures: any palette change outdates sprites with cycled colors,
    // only a change below the cycle outdates the others
    CHECK(ISPR_ColorsValid(3, 5, false, 3, 6));
    CHECK(!ISPR_ColorsValid(3, 5, true, 3, 6));
    CHECK(ISPR_ColorsValid(3, 5, true, 3, 5));
    CHECK(!ISPR_ColorsValid(3, 5, false, 4, 6));
}

static void test_software_fallback()
{
    SDL_Surface *surface = SDL_CreateRGBSurfaceWithFormat(0, 32, 32, 32,
                                                         SDL_PIXELFORMAT_ARGB8888);
    CHECK(surface != nullptr);
    SDL_Renderer *renderer = SDL_CreateSoftwareRenderer(surface);
    CHECK(renderer != nullptr);
    // SDL's software renderer cannot do reverse-subtract texture blending.
    CHECK(!ISPR_Init(renderer));
    CHECK(!ISPR_Draw(nullptr, 0, nullptr, 1, 1));
    ISPR_Shutdown();
    SDL_DestroyRenderer(renderer);
    SDL_FreeSurface(surface);
}

static void clear_target(SDL_Renderer *renderer)
{
    CHECK(SDL_SetRenderDrawColor(renderer, 10, 20, 30, 255) == 0);
    CHECK(SDL_RenderClear(renderer) == 0);
}

static void check_pixel(SDL_Renderer *renderer, int x, int y, Uint32 expected)
{
    SDL_Rect rect = {x, y, 1, 1};
    Uint32 pixel = 0;
    CHECK(SDL_RenderReadPixels(renderer, &rect, SDL_PIXELFORMAT_ARGB8888,
                              &pixel, sizeof(pixel)) == 0);
    CHECK(pixel == expected);
}

static int test_gpu(bool required)
{
    if (SDL_Init(SDL_INIT_VIDEO) != 0)
    {
        std::fprintf(stderr, "Video initialization unavailable: %s\n", SDL_GetError());
        SDL_Quit();
        return required ? 1 : 77;
    }
    SDL_Window *window = SDL_CreateWindow("Raptor render test", 0, 0, 640, 400,
                                          SDL_WINDOW_HIDDEN);
    if (window == nullptr)
    {
        std::fprintf(stderr, "Test window unavailable: %s\n", SDL_GetError());
        SDL_Quit();
        return required ? 1 : 77;
    }
    SDL_Renderer *renderer = SDL_CreateRenderer(window, -1,
        SDL_RENDERER_ACCELERATED | SDL_RENDERER_TARGETTEXTURE);
    if (renderer == nullptr || !ISPR_Init(renderer))
    {
        std::fprintf(stderr, "GPU rendering unavailable: %s\n", SDL_GetError());
        ISPR_Shutdown();
        SDL_DestroyRenderer(renderer);
        SDL_DestroyWindow(window);
        SDL_Quit();
        return required ? 1 : 77;
    }
    SDL_Texture *target = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888,
                                             SDL_TEXTUREACCESS_TARGET, 640, 400);
    CHECK(target != nullptr);
    CHECK(SDL_SetRenderTarget(renderer, target) == 0);
    SDL_Color colors[256] = {};
    colors[0] = {100, 120, 140, 255};
    colors[7] = {80, 90, 100, 255};
    std::vector<char> data = sprite();
    GFX_DRAWCMD cmd = {GCMD_SPRITE, data.data(), 1.5f, 1.5f, 0, 0, 0, 0};
    clear_target(renderer);
    CHECK(ISPR_Draw(&cmd, 1, colors, 2, 2));
    check_pixel(renderer, 2, 3, 0xff0a141eu);
    check_pixel(renderer, 3, 3, 0xff64788cu); // palette index zero is opaque
    check_pixel(renderer, 5, 3, 0xff505a64u);
    check_pixel(renderer, 3, 5, 0xff0a141eu); // gap in the second sprite row
    check_pixel(renderer, 5, 5, 0xff64788cu);

    // A failed palette refresh must not make stale colors look current.
    colors[0] = {150, 160, 170, 255};
    ISPR_PaletteChanged(0);
    test_fail_upload = 1;
    CHECK(!ISPR_Draw(&cmd, 1, colors, 2, 2));
    CHECK(test_fail_upload == 0);
    CHECK(ISPR_Draw(&cmd, 1, colors, 2, 2));
    check_pixel(renderer, 3, 3, 0xff96a0aau);

    // Only sprites using cycled indices need their textures refreshed here.
    data[sizeof(GFX_PIC) + sizeof(GFX_SPRITE) + 1] = (char)ISPR_CYCLE_START;
    colors[ISPR_CYCLE_START] = {40, 50, 60, 255};
    CHECK(ISPR_Draw(&cmd, 1, colors, 2, 2));
    check_pixel(renderer, 5, 3, 0xff28323cu);
    colors[ISPR_CYCLE_START] = {60, 70, 80, 255};
    ISPR_PaletteChanged(ISPR_CYCLE_START);
    CHECK(ISPR_Draw(&cmd, 1, colors, 2, 2));
    check_pixel(renderer, 5, 3, 0xff3c4650u);

    // Mask and flame uploads have separate caches and must also be retried.
    cmd.type = GCMD_LIGHT;
    test_fail_upload = 1;
    CHECK(!ISPR_Draw(&cmd, 1, colors, 2, 2));
    CHECK(test_fail_upload == 0);
    clear_target(renderer);
    CHECK(ISPR_Draw(&cmd, 1, colors, 2, 2));
    check_pixel(renderer, 3, 3, 0xff2e3842u);
    check_pixel(renderer, 2, 3, 0xff0a141eu);
    cmd.type = GCMD_DARK;
    CHECK(ISPR_Draw(&cmd, 1, colors, 2, 2));
    check_pixel(renderer, 3, 3, 0xff0a141eu);

    cmd = {GCMD_FLAME_DOWN, nullptr, 5, 5, 0, 0, 2, 0};
    test_fail_upload = 1;
    CHECK(!ISPR_Draw(&cmd, 1, colors, 2, 2));
    CHECK(test_fail_upload == 0);
    clear_target(renderer);
    CHECK(ISPR_Draw(&cmd, 1, colors, 2, 2));
    check_pixel(renderer, 10, 10, 0xff4a545eu);

    cmd = {GCMD_LINE, nullptr, 1.5f, 10, 3.5f, 10, 0, 0};
    CHECK(ISPR_Draw(&cmd, 1, colors, 2, 2));
    check_pixel(renderer, 3, 20, 0xff96a0aau);
    test_fail_copy = 1;
    cmd = {GCMD_SPRITE, data.data(), 1.5f, 1.5f, 0, 0, 0, 0};
    CHECK(!ISPR_Draw(&cmd, 1, colors, 2, 2));
    CHECK(test_fail_copy == 0);

    // Reused GLB addresses must invalidate the cached sprite data.
    data[sizeof(GFX_PIC) + sizeof(GFX_SPRITE)] = 7;
    CHECK(ISPR_Draw(&cmd, 1, colors, 2, 2));
    check_pixel(renderer, 3, 3, 0xff505a64u);
    ISPR_Shutdown();
    test_fail_create = 1;
    CHECK(!ISPR_Init(renderer));
    CHECK(test_fail_create == 0);
    CHECK(!ISPR_Draw(&cmd, 1, colors, 2, 2));
    CHECK(ISPR_Init(renderer));
    test_fail_create = 1;
    CHECK(!ISPR_Draw(&cmd, 1, colors, 2, 2));
    CHECK(test_fail_create == 0);
    CHECK(ISPR_Draw(&cmd, 1, colors, 2, 2));
    ISPR_Shutdown();
    CHECK(SDL_SetRenderTarget(renderer, nullptr) == 0);
    SDL_DestroyTexture(target);
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    std::puts("GPU rendering and failure recovery tests passed");
    return 0;
}

int main(int argc, char **argv)
{
    SDL_SetMainReady();
    if (argc > 1 && std::strcmp(argv[1], "--gpu") == 0)
        return test_gpu(std::getenv("RAPTOR_REQUIRE_GPU_TEST") != nullptr);
    test_sprites();
    test_primitives();
    test_layers();
    test_record();
    test_software_fallback();
    GFX_SetCoverageTarget(nullptr, nullptr);
    std::puts("render regression tests passed");
    return 0;
}
