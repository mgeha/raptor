//
// Copyright(C) 1993-1996 Id Software, Inc.
// Copyright(C) 2005-2014 Simon Howard
//
// This program is free software; you can redistribute it and/or
// modify it under the terms of the GNU General Public License
// as published by the Free Software Foundation; either version 2
// of the License, or (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// DESCRIPTION:
//	DOOM graphics stuff for SDL.
//

#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <cstring>
#include <climits>
#include "SDL.h"
#include "SDL_opengl.h"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

#include "common.h"
#include "i_video.h"
#include "video_layers.h"
#include "i_sprites.h"
#include "gfx_record.h"
#include "m_misc.h"
#include "ptrapi.h"
#include "input.h"
#include "musapi.h"
#include "prefapi.h"
#include "joyapi.h"
#include "rapver.h"

// These are (1) the window (or the full screen) that our game is rendered to
// and (2) the renderer that scales the texture (see below) into this window.

static SDL_Window *screen;
static SDL_Renderer *renderer;

// Window title

static const char *window_title = "";

// These are (1) the 320x200x8 paletted buffer that we draw to (i.e. the one
// that holds I_VideoBuffer), (2) the 320x200x32 RGBA intermediate buffer that
// we blit the former buffer to, (3) the intermediate 320x200 texture that we
// load the RGBA buffer to and that we render into another texture (4) which
// is upscaled by an integer factor UPSCALE using "nearest" scaling and which
// in turn is finally rendered to screen using "linear" scaling.

static SDL_Surface *screenbuffer = NULL;
static SDL_Surface *argbbuffer = NULL;
static SDL_Texture *texture = NULL;
static SDL_Texture *texture_upscaled = NULL;

static SDL_Rect blit_rect = {
    0,
    0,
    SCREENWIDTH,
    SCREENHEIGHT
};

static uint32_t pixel_format;

// Layered presentation for smooth scrolling ( I_SetGroundLayer ). The ground
// is a separate 320x201 paletted buffer ( row 0 is the line above the
// screen ) that is drawn shifted down by a fraction of a pixel. The finished
// screen goes on top, with the pixels that still show the ground made
// transparent. Ground and sky each have a 32-bit buffer, a streaming
// texture and an upscaled target texture, like the single-layer path.

#define GROUNDHEIGHT ( SCREENHEIGHT + 1 )

int smooth_scroll;

static SDL_Surface *groundsurface = NULL;
static SDL_Surface *argbground = NULL;
static SDL_Surface *skysurface = NULL;
static SDL_Texture *texture_ground = NULL;
static SDL_Texture *texture_ground_up = NULL;
static SDL_Texture *texture_sky = NULL;
static SDL_Texture *texture_sky_up = NULL;

// Light layer: the lighting the sky effects ( flames, glows, smoke ) add to
// the ground, drawn additively over the shifted ground, so the ground under
// them moves too. lightsurface holds the ground with only that lighting
// applied; lightrgb the per-pixel amount it adds.
static SDL_Surface *lightsurface = NULL;
static SDL_Surface *lightrgb = NULL;
static SDL_Texture *texture_light = NULL;
static SDL_Texture *texture_light_up = NULL;
static bool light_ok = false;        // additive blending works
static bool light_active = false;    // lightsurface is valid for this frame

static SDL_Rect ground_rect = {
    0,
    0,
    SCREENWIDTH,
    GROUNDHEIGHT
};

// GPU sprites ( I_SetScene ): the ground layer holds only the tiles, the
// recorded draw commands ( gfx_record.h ) are drawn over it at sub-pixel
// positions, then the HUD overlay. All of it goes into texture_upscaled,
// which shows each game pixel as scene_wscale x scene_hscale pixels.

int smooth_sprites;

static bool sprites_ok = false;      // the renderer can draw them
static bool scene_active = false;    // I_SetScene is in effect
static uint8_t scene_overlay[SCREENWIDTH * SCREENHEIGHT];
static int scene_wscale = 1, scene_hscale = 1;

static uint8_t ground_coverage[SCREENWIDTH * SCREENHEIGHT];
static bool ground_active = false;
static int ground_x0, ground_x1;      // columns where the ground shows through
static int ground_scroll;            // ground moves 1 px down by the next tick
static float ground_shift;           // fraction of that move to show now

// Present pacing for the sub-tick presents ( I_PresentDue )

static bool vsync_active = false;
static unsigned int present_interval = 16;
static unsigned int last_present;

// palette

static SDL_Color palette[256];
static bool palette_to_set;

// display has been set up?

static bool initialized = false;

// disable mouse?

static bool nomouse = false;
int usemouse = 1;

// Save screenshots in PNG format.

// int png_screenshots = 0;

// SDL video driver name

const char *video_driver = "";

// Window position:

const char *window_position = "center";

// SDL display number on which to run.

int video_display = 0;

// Screen width and height, from configuration file.

int window_width = 800;
int window_height = 600;

// Fullscreen mode, 0x0 for SDL_WINDOW_FULLSCREEN_DESKTOP.

int fullscreen_width = 0, fullscreen_height = 0;

// Maximum number of pixels to use for intermediate scale buffer.

static int max_scaling_buffer_pixels = 16000000;

// Run in full screen mode?  (int type for config code)

// int fullscreen = true;
int fullscreen; //Defined in VIDEO_LoadPrefs to read config from setup.ini

int txt_fullscreen;

// Aspect ratio correction mode

int aspect_ratio_correct; //Defined in VIDEO_LoadPrefs to read config from setup.ini
static int actualheight;

// Force integer scales for resolution-independent rendering

int integer_scaling = false;

// VGA Porch palette change emulation

int vga_porch_flash = false;

// Force software rendering, for systems which lack effective hardware
// acceleration

int force_software_renderer = false;

// Sync presents to the display refresh to avoid tearing

int vsync;

// Time to wait for the screen to settle on startup before starting the
// game (ms)

static int startup_delay = 1000;

// Grab the mouse? (int type for config code). nograbmouse_override allows
// this to be temporarily disabled via the command line.

static int grabmouse = true;
static bool nograbmouse_override = false;

// The screen buffer; this is modified to draw things to the screen

pixel_t *I_VideoBuffer = NULL;

// If true, game is running as a screensaver

bool screensaver_mode = false;

// Flag indicating whether the screen is currently visible:
// when the screen isnt visible, don't render the screen

bool screenvisible = true;

// If true, we display dots at the bottom of the screen to
// indicate FPS.

// static bool display_fps_dots;

// If this is true, the screen is rendered but not blitted to the
// video buffer.

// static boolean noblit;

// Callback function to invoke to determine whether to grab the
// mouse pointer.

static grabmouse_callback_t grabmouse_callback = NULL;

// Does the window currently have focus?

static bool window_focused = true;

// Window resize state.

static bool need_resize = false;
static bool need_resize_ext = false;
static bool setpos = false;
static int old_mx, old_my;
static unsigned int last_resize_time;
#define RESIZE_DELAY 500

// Gamma correction level to use

int usegamma = 0;

// Joystick/gamepad hysteresis
unsigned int joywait = 0;

// Becomes true when high-DPI display detected
static bool highdpi = false;

void VIDEO_LoadPrefs(void)
{
    fullscreen = INI_GetPreferenceLong("Video", "fullscreen", 0);
    aspect_ratio_correct = INI_GetPreferenceLong("Video", "aspect_ratio_correct", 1);
    txt_fullscreen = INI_GetPreferenceLong("Video", "txt_fullscreen", 0);
    vsync = INI_GetPreferenceLong("Video", "vsync", 0);
    smooth_scroll = INI_GetPreferenceLong("Video", "smooth_scroll", 1);
    smooth_sprites = INI_GetPreferenceLong("Video", "smooth_sprites", 1);
}

static bool MouseShouldBeGrabbed()
{
    // never grab the mouse when in screensaver mode

    if (screensaver_mode)
        return false;

    // if the window doesn't have focus, never grab it

    if (!window_focused)
        return false;

    // always grab the mouse when full screen (dont want to
    // see the mouse pointer)

    // if (fullscreen)
    //     return true;

    // Don't grab the mouse if mouse input is disabled

    if (!usemouse || nomouse)
        return false;

    // if we specify not to grab the mouse, never grab

    if (nograbmouse_override || !grabmouse)
        return false;

    // Invoke the grabmouse callback function to determine whether
    // the mouse should be grabbed

    if (grabmouse_callback != NULL)
    {
        return grabmouse_callback();
    }
    else
    {
        return true;
    }
}

void I_SetGrabMouseCallback(grabmouse_callback_t func)
{
    grabmouse_callback = func;
}

// Set the variable controlling FPS dots.

// void I_DisplayFPSDots(bool dots_on)
// {
//     display_fps_dots = dots_on;
// }

static void SetShowCursor(bool show)
{
    if (!screensaver_mode)
    {
#if 1
        // When the cursor is hidden, grab the input.
        // Relative mode implicitly hides the cursor.
        SDL_SetRelativeMouseMode((SDL_bool)!show);
        SDL_GetRelativeMouseState(NULL, NULL);
#else
        SDL_ShowCursor(show);
#endif
    }
}

void I_ShutdownGraphics(void)
{
    if (initialized)
    {
        SetShowCursor(true);

        ISPR_Shutdown();
        sprites_ok = false;

        SDL_QuitSubSystem(SDL_INIT_VIDEO);

        initialized = false;
    }
}


// Adjust window_width / window_height variables to be an an aspect
// ratio consistent with the aspect_ratio_correct variable.
static void AdjustWindowSize(void)
{
    if (aspect_ratio_correct || integer_scaling)
    {
        if (window_width * actualheight <= window_height * SCREENWIDTH)
        {
            // We round up window_height if the ratio is not exact; this leaves
            // the result stable.
            window_height = (window_width * actualheight + SCREENWIDTH - 1) / SCREENWIDTH;
        }
        else
        {
            window_width = window_height * SCREENWIDTH / actualheight;
        }
    }
}

static void HandleWindowEvent(SDL_WindowEvent *event)
{
    int i;

    switch (event->event)
    {
#if 0 // SDL2-TODO
        case SDL_ACTIVEEVENT:
            // need to update our focus state
            UpdateFocus();
            break;
#endif
        case SDL_WINDOWEVENT_EXPOSED:
            palette_to_set = true;
            break;

        case SDL_WINDOWEVENT_RESIZED:
            need_resize = true;
            need_resize_ext = true;
            last_resize_time = SDL_GetTicks();
            break;

        // Don't render the screen when the window is minimized:

        case SDL_WINDOWEVENT_MINIMIZED:
            screenvisible = false;
            break;

        case SDL_WINDOWEVENT_MAXIMIZED:
        case SDL_WINDOWEVENT_RESTORED:
            screenvisible = true;
            need_resize_ext = true;
            break;

        // Update the value of window_focused when we get a focus event
        //
        // We try to make ourselves be well-behaved: the grab on the mouse
        // is removed if we lose focus (such as a popup window appearing),
        // and we dont move the mouse around if we aren't focused either.

        case SDL_WINDOWEVENT_FOCUS_GAINED:
            window_focused = true;
            break;

        case SDL_WINDOWEVENT_FOCUS_LOST:
            window_focused = false;
            break;

        // We want to save the user's preferred monitor to use for running the
        // game, so that next time we're run we start on the same display. So
        // every time the window is moved, find which display we're now on and
        // update the video_display config variable.

        case SDL_WINDOWEVENT_MOVED:
            i = SDL_GetWindowDisplayIndex(screen);
            if (i >= 0)
            {
                video_display = i;
            }
            break;

        default:
            break;
    }
}

static bool ToggleFullScreenKeyShortcut(SDL_Keysym *sym)
{
    Uint16 flags = (KMOD_LALT | KMOD_RALT);
#if defined(__MACOSX__)
    flags |= (KMOD_LGUI | KMOD_RGUI);
#endif
    return (sym->scancode == SDL_SCANCODE_RETURN ||
            sym->scancode == SDL_SCANCODE_KP_ENTER) && (sym->mod & flags) != 0;
}

static void I_ToggleFullScreen(void)
{
    unsigned int flags = 0;

    // TODO: Consider implementing fullscreen toggle for SDL_WINDOW_FULLSCREEN
    // (mode-changing) setup. This is hard because we have to shut down and
    // restart again.
    if (fullscreen_width != 0 || fullscreen_height != 0)
    {
        return;
    }

    fullscreen = !fullscreen;

    if (fullscreen)
    {
        flags |= SDL_WINDOW_FULLSCREEN_DESKTOP;
    }

    SDL_SetWindowFullscreen(screen, flags);

    if (!fullscreen)
    {
        AdjustWindowSize();
        SDL_SetWindowSize(screen, window_width, window_height);
    }
}

void I_GetEvent(void)
{
    extern void I_HandleKeyboardEvent(SDL_Event *sdlevent);
    extern void I_HandleMouseEvent(SDL_Event *sdlevent);
    extern void I_HandleJoystickEvent(SDL_Event *sdlevent);
    extern void I_HandleTouchEvent(SDL_Event *sdlevent);

    SDL_Event sdlevent;

    SDL_PumpEvents();

    while (SDL_PollEvent(&sdlevent))
    {
        switch (sdlevent.type)
        {
            case SDL_KEYDOWN:
                if (ToggleFullScreenKeyShortcut(&sdlevent.key.keysym))
                {
                    I_ToggleFullScreen();
                    break;
                }
                // deliberate fall-though

            case SDL_KEYUP:
		        I_HandleKeyboardEvent(&sdlevent);
                break;
            case SDL_CONTROLLERDEVICEADDED:
                IPT_CalJoy();
                break;
            case SDL_CONTROLLERDEVICEREMOVED:          
                IPT_CloJoy(0);
                break;
            case SDL_CONTROLLERBUTTONUP:
            case SDL_CONTROLLERBUTTONDOWN:
            case SDL_CONTROLLERAXISMOTION:
                I_HandleJoystickEvent(&sdlevent);
                break;
            case SDL_FINGERDOWN:
            case SDL_FINGERUP:
                I_HandleTouchEvent(&sdlevent);
                break;
            case SDL_MOUSEBUTTONDOWN:
            case SDL_MOUSEBUTTONUP:
            case SDL_MOUSEWHEEL:
                if (usemouse && !nomouse && window_focused)
                {
                    I_HandleMouseEvent(&sdlevent);
                }
                break;

            case SDL_QUIT:
#if 1
                exit(0);
#else
                if (screensaver_mode)
                {
                    I_Quit();
                }
                else
                {
                    event_t event;
                    event.type = ev_quit;
                    D_PostEvent(&event);
                }
#endif
                break;

            case SDL_WINDOWEVENT:
                if (sdlevent.window.windowID == SDL_GetWindowID(screen))
                {
                    HandleWindowEvent(&sdlevent.window);
                }
                break;

            default:
                break;
        }
    }

    if ((control == 2) && (!joy_ipt_MenuNew))
        PTR_JoyHandler();
    
    if ((control != 2) || (control == 2 && joy_ipt_MenuNew))
        PTR_MouseHandler();
    
    PTR_UpdateCursor();
    IPT_GetButtons();

    MUS_Poll();
}

//
// I_Idle
// Body for wait loops: keeps input, cursor and music serviced (the job the
// DOS timer interrupts did) and yields the CPU instead of spinning.
//
void I_Idle(void)
{
    I_GetEvent();
    SDL_Delay(1);
}

//
// I_StartTic
//
// void I_StartTic (void)
// {
//     if (!initialized)
//     {
//         return;
//     }
//
//     I_GetEvent();
//
//     if (usemouse && !nomouse && window_focused)
//     {
//         I_ReadMouse();
//     }
//
//     if (joywait < I_GetTime())
//     {
//         I_UpdateJoystick();
//     }
// }


static void UpdateGrab(void)
{
    static bool currently_grabbed = false;
    bool grab;

    grab = MouseShouldBeGrabbed();

    if (screensaver_mode)
    {
        // Hide the cursor in screensaver mode

        SetShowCursor(false);
    }
    else if (grab && !currently_grabbed)
    {
        SetShowCursor(false);
    }
    else if (!grab && currently_grabbed)
    {
        SetShowCursor(true);

#if 0
        // When releasing the mouse from grab, warp the mouse cursor to
        // the bottom-right of the screen. This is a minimally distracting
        // place for it to appear - we may only have released the grab
        // because we're at an end of level intermission screen, for
        // example.

        SDL_GetWindowSize(screen, &screen_w, &screen_h);
        SDL_WarpMouseInWindow(screen, screen_w - 16, screen_h - 16);
        SDL_GetRelativeMouseState(NULL, NULL);
#endif
    }

    currently_grabbed = grab;
}

static void LimitTextureSize(int *w_upscale, int *h_upscale)
{
    SDL_RendererInfo rinfo;
    int orig_w, orig_h;

    orig_w = *w_upscale;
    orig_h = *h_upscale;

    // Query renderer and limit to maximum texture dimensions of hardware:
    if (SDL_GetRendererInfo(renderer, &rinfo) != 0)
    {
        EXIT_Error("CreateUpscaledTexture: SDL_GetRendererInfo() call failed: %s",
                SDL_GetError());
    }

    while (*w_upscale * SCREENWIDTH > rinfo.max_texture_width)
    {
        --*w_upscale;
    }
    while (*h_upscale * SCREENHEIGHT > rinfo.max_texture_height)
    {
        --*h_upscale;
    }

    if ((*w_upscale < 1 && rinfo.max_texture_width > 0) ||
        (*h_upscale < 1 && rinfo.max_texture_height > 0))
    {
        EXIT_Error("CreateUpscaledTexture: Can't create a texture big enough for "
                "the whole screen! Maximum texture size %dx%d",
                rinfo.max_texture_width, rinfo.max_texture_height);
    }

    // We limit the amount of texture memory used for the intermediate buffer,
    // since beyond a certain point there are diminishing returns. Also,
    // depending on the hardware there may be performance problems with very
    // huge textures, so the user can use this to reduce the maximum texture
    // size if desired.

    if (max_scaling_buffer_pixels < SCREENWIDTH * SCREENHEIGHT)
    {
        EXIT_Error("CreateUpscaledTexture: max_scaling_buffer_pixels too small "
                "to create a texture buffer: %d < %d",
                max_scaling_buffer_pixels, SCREENWIDTH * SCREENHEIGHT);
    }

    while (*w_upscale * *h_upscale * SCREENWIDTH * SCREENHEIGHT
           > max_scaling_buffer_pixels)
    {
        if (*w_upscale > *h_upscale)
        {
            --*w_upscale;
        }
        else
        {
            --*h_upscale;
        }
    }

    if (*w_upscale != orig_w || *h_upscale != orig_h)
    {
        printf("CreateUpscaledTexture: Limited texture size to %dx%d "
               "(max %d pixels, max texture size %dx%d)\n",
               *w_upscale * SCREENWIDTH, *h_upscale * SCREENHEIGHT,
               max_scaling_buffer_pixels,
               rinfo.max_texture_width, rinfo.max_texture_height);
    }
}

// Creates ( or recreates ) the upscaled target textures of the ground and
// sky layers. Expects the "linear" scale quality hint to be set.
static void CreateUpscaledLayers(int w_upscale, int h_upscale)
{
    SDL_BlendMode premultiplied;

    if (texture_ground_up != NULL)
    {
        SDL_DestroyTexture(texture_ground_up);
    }

    if (texture_sky_up != NULL)
    {
        SDL_DestroyTexture(texture_sky_up);
    }

    if (texture_light_up != NULL)
    {
        SDL_DestroyTexture(texture_light_up);
        texture_light_up = NULL;
    }

    // Optional: without it the lighting stays in the sky layer
    light_ok = false;

    if (texture_light != NULL)
    {
        texture_light_up = SDL_CreateTexture(renderer,
                                             SDL_PIXELFORMAT_ARGB8888,
                                             SDL_TEXTUREACCESS_TARGET,
                                             w_upscale*SCREENWIDTH,
                                             h_upscale*SCREENHEIGHT);

        light_ok = texture_light_up != NULL
                && SDL_SetTextureBlendMode(texture_light_up, SDL_BLENDMODE_ADD) == 0;
    }

    texture_ground_up = SDL_CreateTexture(renderer,
                                          pixel_format,
                                          SDL_TEXTUREACCESS_TARGET,
                                          w_upscale*SCREENWIDTH,
                                          h_upscale*GROUNDHEIGHT);

    texture_sky_up = SDL_CreateTexture(renderer,
                                       SDL_PIXELFORMAT_ARGB8888,
                                       SDL_TEXTUREACCESS_TARGET,
                                       w_upscale*SCREENWIDTH,
                                       h_upscale*SCREENHEIGHT);

    if (texture_ground_up == NULL || texture_sky_up == NULL)
    {
        // Not fatal: fall back to the single-layer path
        printf("CreateUpscaledLayers: %s\n", SDL_GetError());
        smooth_scroll = 0;
        ground_active = false;
        return;
    }

    SDL_SetTextureBlendMode(texture_ground_up, SDL_BLENDMODE_NONE);

    // The sky pixels are either opaque or ( 0,0,0,0 ), so they are already
    // premultiplied; that blends correctly with linear filtering at edges.
    premultiplied = SDL_ComposeCustomBlendMode(
        SDL_BLENDFACTOR_ONE, SDL_BLENDFACTOR_ONE_MINUS_SRC_ALPHA,
        SDL_BLENDOPERATION_ADD,
        SDL_BLENDFACTOR_ONE, SDL_BLENDFACTOR_ONE_MINUS_SRC_ALPHA,
        SDL_BLENDOPERATION_ADD);

    if (SDL_SetTextureBlendMode(texture_sky_up, premultiplied) != 0)
    {
        SDL_SetTextureBlendMode(texture_sky_up, SDL_BLENDMODE_BLEND);
    }
}

// Creates the buffers and streaming textures of the ground and sky layers.
// Expects the "nearest" scale quality hint to be set.
static void CreateLayers(void)
{
    texture_ground = SDL_CreateTexture(renderer,
                                       pixel_format,
                                       SDL_TEXTUREACCESS_STREAMING,
                                       SCREENWIDTH, GROUNDHEIGHT);

    texture_sky = SDL_CreateTexture(renderer,
                                    SDL_PIXELFORMAT_ARGB8888,
                                    SDL_TEXTUREACCESS_STREAMING,
                                    SCREENWIDTH, SCREENHEIGHT);

    if (texture_ground == NULL || texture_sky == NULL)
    {
        printf("CreateLayers: %s\n", SDL_GetError());
        smooth_scroll = 0;
        return;
    }

    // Both are copied 1:1 into their upscaled target texture
    SDL_SetTextureBlendMode(texture_ground, SDL_BLENDMODE_NONE);
    SDL_SetTextureBlendMode(texture_sky, SDL_BLENDMODE_NONE);

    if (groundsurface == NULL)
    {
        groundsurface = SDL_CreateRGBSurface(0,
                                             SCREENWIDTH, GROUNDHEIGHT, 8,
                                             0, 0, 0, 0);
        SDL_FillRect(groundsurface, NULL, 0);

        // Share the palette, so palette changes reach both layers
        SDL_SetSurfacePalette(groundsurface, screenbuffer->format->palette);
    }

    if (argbground == NULL)
    {
        argbground = SDL_CreateRGBSurfaceWithFormat(0,
                                                    SCREENWIDTH, GROUNDHEIGHT,
                                                    argbbuffer->format->BitsPerPixel,
                                                    pixel_format);
    }

    if (skysurface == NULL)
    {
        skysurface = SDL_CreateRGBSurfaceWithFormat(0,
                                                    SCREENWIDTH, SCREENHEIGHT, 32,
                                                    SDL_PIXELFORMAT_ARGB8888);
    }

    // Light layer ( optional )

    texture_light = SDL_CreateTexture(renderer,
                                      SDL_PIXELFORMAT_ARGB8888,
                                      SDL_TEXTUREACCESS_STREAMING,
                                      SCREENWIDTH, SCREENHEIGHT);

    if (texture_light != NULL)
    {
        SDL_SetTextureBlendMode(texture_light, SDL_BLENDMODE_NONE);
    }

    if (lightsurface == NULL)
    {
        lightsurface = SDL_CreateRGBSurface(0,
                                            SCREENWIDTH, SCREENHEIGHT, 8,
                                            0, 0, 0, 0);
    }

    if (lightrgb == NULL)
    {
        lightrgb = SDL_CreateRGBSurfaceWithFormat(0,
                                                  SCREENWIDTH, SCREENHEIGHT, 32,
                                                  SDL_PIXELFORMAT_ARGB8888);
    }

    if (lightsurface == NULL || lightrgb == NULL)
    {
        if (texture_light != NULL)
        {
            SDL_DestroyTexture(texture_light);
            texture_light = NULL;
        }
    }

    if (groundsurface == NULL || argbground == NULL || skysurface == NULL)
    {
        printf("CreateLayers: %s\n", SDL_GetError());
        smooth_scroll = 0;
    }
}

static void CreateUpscaledTexture(bool force)
{
    int w, h;
    int h_upscale, w_upscale;
    static int h_upscale_old, w_upscale_old;

    SDL_Texture *new_texture, *old_texture;

    // Get the size of the renderer output. The units this gives us will be
    // real world pixels, which are not necessarily equivalent to the screen's
    // window size (because of highdpi).
    if (SDL_GetRendererOutputSize(renderer, &w, &h) != 0)
    {
        EXIT_Error("Failed to get renderer output size: %s", SDL_GetError());
    }

    // When the screen or window dimensions do not match the aspect ratio
    // of the texture, the rendered area is scaled down to fit. Calculate
    // the actual dimensions of the rendered area.

    if (w * actualheight < h * SCREENWIDTH)
    {
        // Tall window.

        h = w * actualheight / SCREENWIDTH;
    }
    else
    {
        // Wide window.

        w = h * SCREENWIDTH / actualheight;
    }

    // Pick texture size the next integer multiple of the screen dimensions.
    // If one screen dimension matches an integer multiple of the original
    // resolution, there is no need to overscale in this direction.

    w_upscale = (w + SCREENWIDTH - 1) / SCREENWIDTH;
    h_upscale = (h + SCREENHEIGHT - 1) / SCREENHEIGHT;

    // Minimum texture dimensions of 320x200.

    if (w_upscale < 1)
    {
        w_upscale = 1;
    }
    if (h_upscale < 1)
    {
        h_upscale = 1;
    }

    LimitTextureSize(&w_upscale, &h_upscale);

    // Create a new texture only if the upscale factors have actually changed.

    if (h_upscale == h_upscale_old && w_upscale == w_upscale_old && !force)
    {
        return;
    }

    h_upscale_old = h_upscale;
    w_upscale_old = w_upscale;
    scene_wscale = w_upscale;
    scene_hscale = h_upscale;

    // Set the scaling quality for rendering the upscaled texture to "linear",
    // which looks much softer and smoother than "nearest" but does a better
    // job at downscaling from the upscaled texture to screen.

    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "linear");

    new_texture = SDL_CreateTexture(renderer,
                                pixel_format,
                                SDL_TEXTUREACCESS_TARGET,
                                w_upscale*SCREENWIDTH,
                                h_upscale*SCREENHEIGHT);

    old_texture = texture_upscaled;
    texture_upscaled = new_texture;

    if (old_texture != NULL)
    {
        SDL_DestroyTexture(old_texture);
    }

    if (smooth_scroll)
    {
        CreateUpscaledLayers(w_upscale, h_upscale);
    }
}

//
// DrawLayers - renders the ground layer, shifted down by ground_shift
// pixels, and the screen on top of it ( see I_SetGroundLayer )
//
static void DrawLayers(void)
{
    const uint8_t *scr, *gnd, *lit;
    uint32_t *sky, *add;
    int y, lw, lh;
    bool use_light;
    SDL_FRect dst;
    SDL_Rect clip;

    use_light = light_active && light_ok;

    // Ground: paletted buffer -> 32-bit buffer -> texture

    SDL_LowerBlit(groundsurface, &ground_rect, argbground, &ground_rect);
    SDL_UpdateTexture(texture_ground, NULL, argbground->pixels, argbground->pitch);

    // Sky: the finished screen. In the ground columns, pixels that still
    // show the ground become transparent; so do pixels that show the ground
    // with only the sky's lighting on it, and that lighting goes into the
    // light layer instead. The palette has no alpha, so the opaque pixels
    // get theirs here. Covered foreground always stays opaque.

    for (y = 0; y < SCREENHEIGHT; y++)
    {
        scr = (const uint8_t *)screenbuffer->pixels + y * screenbuffer->pitch;
        gnd = (const uint8_t *)groundsurface->pixels + (y + 1) * groundsurface->pitch;
        sky = (uint32_t *)((uint8_t *)skysurface->pixels + y * skysurface->pitch);
        lit = use_light ? (const uint8_t *)lightsurface->pixels + y * lightsurface->pitch : NULL;
        add = use_light ? (uint32_t *)((uint8_t *)lightrgb->pixels + y * lightrgb->pitch) : NULL;

        I_BuildLayerRow(scr, gnd, lit, ground_coverage + y * SCREENWIDTH,
                        palette, sky, add, ground_x0, ground_x1);
    }

    SDL_UpdateTexture(texture_sky, NULL, skysurface->pixels, skysurface->pitch);

    if (use_light)
    {
        SDL_UpdateTexture(texture_light, NULL, lightrgb->pixels, lightrgb->pitch);
    }

    // Make sure the pillarboxes are kept clear each frame.

    SDL_RenderClear(renderer);

    // Upscale the layers with "nearest" scaling

    SDL_SetRenderTarget(renderer, texture_ground_up);
    SDL_RenderCopy(renderer, texture_ground, NULL, NULL);
    SDL_SetRenderTarget(renderer, texture_sky_up);
    SDL_RenderCopy(renderer, texture_sky, NULL, NULL);

    if (use_light)
    {
        SDL_SetRenderTarget(renderer, texture_light_up);
        SDL_RenderCopy(renderer, texture_light, NULL, NULL);
    }

    SDL_SetRenderTarget(renderer, NULL);

    // Compose on screen with linear scaling. Row 0 of the ground texture is
    // the line above the screen, so at a shift of 0 the ground starts one
    // pixel above the top edge. Clip to the game area.

    SDL_RenderGetLogicalSize(renderer, &lw, &lh);

    if (lw == 0 || lh == 0)
    {
        SDL_GetRendererOutputSize(renderer, &lw, &lh);
    }

    clip.x = 0;
    clip.y = 0;
    clip.w = lw;
    clip.h = lh;
    SDL_RenderSetClipRect(renderer, &clip);

    dst.x = 0;
    dst.y = (ground_shift - 1.0f) * lh / SCREENHEIGHT;
    dst.w = (float)lw;
    dst.h = (float)lh * GROUNDHEIGHT / SCREENHEIGHT;
    SDL_RenderCopyF(renderer, texture_ground_up, NULL, &dst);

    // The lighting stays where its effects are, the ground moves under it

    if (use_light)
    {
        SDL_RenderCopy(renderer, texture_light_up, NULL, NULL);
    }

    SDL_RenderCopy(renderer, texture_sky_up, NULL, NULL);

    SDL_RenderSetClipRect(renderer, NULL);
}

//
// DrawScene - renders the tiles shifted down by ground_shift pixels, the
// recorded draw commands and the HUD overlay into texture_upscaled, and
// that to the screen ( see I_SetScene )
//
static bool DrawScene(void)
{
    const GFX_DRAWCMD *cmds;
    const uint8_t *scr, *gnd;
    uint32_t *sky;
    int y, count;
    SDL_Rect dst;
    Uint8 r, g, b, a;
    bool ok;

    if (SDL_GetRenderDrawColor(renderer, &r, &g, &b, &a) != 0)
        return false;

    // Tiles: paletted buffer -> 32-bit buffer -> texture

    if (SDL_LowerBlit(groundsurface, &ground_rect, argbground, &ground_rect) != 0
        || SDL_UpdateTexture(texture_ground, NULL, argbground->pixels, argbground->pitch) != 0)
        return false;

    // HUD overlay: opaque where the HUD drew and beside the map, the rest
    // transparent ( it still shows the ground there )

    for (y = 0; y < SCREENHEIGHT; y++)
    {
        scr = scene_overlay + y * SCREENWIDTH;
        gnd = (const uint8_t *)groundsurface->pixels + (y + 1) * groundsurface->pitch;
        sky = (uint32_t *)((uint8_t *)skysurface->pixels + y * skysurface->pitch);

        I_BuildLayerRow(scr, gnd, NULL, ground_coverage + y * SCREENWIDTH,
                        palette, sky, NULL, ground_x0, ground_x1);
    }

    if (SDL_UpdateTexture(texture_sky, NULL, skysurface->pixels, skysurface->pitch) != 0)
        return false;

    // Compose at the upscaled size with "nearest" scaling. Row 0 of the
    // ground texture is the line above the screen; it covers the whole
    // target at any shift.

    if (SDL_SetRenderTarget(renderer, texture_upscaled) != 0)
        return false;

    dst.x = 0;
    dst.y = (int)lroundf((ground_shift - 1.0f) * scene_hscale);
    dst.w = SCREENWIDTH * scene_wscale;
    dst.h = GROUNDHEIGHT * scene_hscale;
    ok = SDL_SetTextureBlendMode(texture_ground, SDL_BLENDMODE_NONE) == 0
      && SDL_RenderCopy(renderer, texture_ground, NULL, &dst) == 0;

    cmds = GFX_GetRecord(&count);
    ok = ok && ISPR_Draw(cmds, count, palette, scene_wscale, scene_hscale)
            && SDL_SetTextureBlendMode(texture_sky, SDL_BLENDMODE_BLEND) == 0
            && SDL_RenderCopy(renderer, texture_sky, NULL, NULL) == 0;
    ok = SDL_SetTextureBlendMode(texture_sky, SDL_BLENDMODE_NONE) == 0 && ok;

    // To the screen with linear scaling, like the single-layer path

    ok = SDL_SetRenderTarget(renderer, NULL) == 0 && ok;
    ok = SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_NONE) == 0 && ok;
    ok = SDL_SetRenderDrawColor(renderer, r, g, b, a) == 0 && ok;
    return ok && SDL_RenderClear(renderer) == 0
              && SDL_RenderCopy(renderer, texture_upscaled, NULL, NULL) == 0;
}

//
// I_SetScene - Like I_SetGroundLayer, with GPU sprites ( I_SpritesAvailable ):
// ground holds only the tiles. The draw commands recorded last
// ( gfx_record.h ) are drawn over it, then overlay ( SCREENWIDTH x
// SCREENHEIGHT, paletted ) where coverage is set or outside columns
// x0..x1-1. Overlay pixels equal to the ground count as uncovered.
//
void I_SetScene(const uint8_t *ground, const uint8_t *overlay,
                const uint8_t *coverage, int x0, int x1, int scroll)
{
    // Without the sprites the tiles alone must not be shown: present the
    // screen as a single layer then
    if (overlay == NULL || !I_SpritesAvailable())
    {
        I_SetGroundLayer(NULL, NULL, NULL, 0, 0, 0);
        return;
    }

    I_SetGroundLayer(ground, NULL, coverage, x0, x1, scroll);

    if (!ground_active)
    {
        return;
    }

    memcpy(scene_overlay, overlay, sizeof(scene_overlay));
    scene_active = true;
}

//
// I_SpritesAvailable - True if smooth scrolling can draw the sprites on
// the GPU ( I_SetScene )
//
bool I_SpritesAvailable(void)
{
    return smooth_sprites && sprites_ok && I_LayersAvailable()
        && texture_upscaled != NULL && skysurface != NULL;
}

//
// I_SetGroundLayer - Switches to layered presentation for smooth scrolling.
// ground is a SCREENWIDTH x ( SCREENHEIGHT + 1 ) paletted buffer whose row 0
// is the line just above the screen. In columns x0..x1-1 every screen pixel
// equal to the ground pixel below it is treated as ground unless coverage
// marks it as foreground. light ( may be NULL ) is the screen-sized ground
// with only the sky's lighting applied;
// screen pixels equal to it are treated as lit ground. scroll tells whether
// the ground moves one pixel down by the next tick. A NULL ground switches
// back to the single-layer path.
//
void I_SetGroundLayer(const uint8_t *ground, const uint8_t *light,
                      const uint8_t *coverage,
                      int x0, int x1, int scroll)
{
    int y;

    ground_shift = 0.0f;
    scene_active = false;

    if (ground == NULL || coverage == NULL || !smooth_scroll || groundsurface == NULL)
    {
        ground_active = false;
        light_active = false;
        memset(ground_coverage, 0, sizeof(ground_coverage));
        return;
    }

    for (y = 0; y < GROUNDHEIGHT; y++)
    {
        memcpy((uint8_t *)groundsurface->pixels + y * groundsurface->pitch,
               ground + y * SCREENWIDTH, SCREENWIDTH);
    }

    light_active = light != NULL && lightsurface != NULL;

    if (light_active)
    {
        for (y = 0; y < SCREENHEIGHT; y++)
        {
            memcpy((uint8_t *)lightsurface->pixels + y * lightsurface->pitch,
                   light + y * SCREENWIDTH, SCREENWIDTH);
        }
    }

    memcpy(ground_coverage, coverage, sizeof(ground_coverage));
    ground_x0 = x0;
    ground_x1 = x1;
    ground_scroll = scroll;
    ground_active = true;
}

//
// I_SetGroundShift - Sets how far ( 0..1 ) the ground has moved towards its
// position at the next tick
//
void I_SetGroundShift(float alpha)
{
    if (alpha < 0.0f)
        alpha = 0.0f;
    if (alpha > 1.0f)
        alpha = 1.0f;

    ground_shift = ground_scroll ? alpha : 0.0f;
}

//
// I_LayersAvailable - True if smooth scrolling is on and its textures exist
//
bool I_LayersAvailable(void)
{
    return smooth_scroll && groundsurface != NULL && texture_ground_up != NULL;
}

//
// I_LayersActive - True if presents in between ticks show a moving ground
//
bool I_LayersActive(void)
{
    return ground_active && smooth_scroll;
}

//
// I_PresentDue - True if an extra present now would show a new display
// frame. With vsync the present itself waits for the display; the minimum
// interval only guards against presents that don't block ( e.g. while the
// window is hidden ).
//
bool I_PresentDue(void)
{
    unsigned int interval = vsync_active ? present_interval / 2 : present_interval;

    return SDL_GetTicks() - last_present >= interval;
}

//
// I_FinishUpdate
//
void I_FinishUpdate (void)
{
    bool scene_drawn = false;

    if (!initialized)
        return;

    // if (noblit)
    //     return;

    if (need_resize)
    {
        //if (SDL_GetTicks() > last_resize_time + RESIZE_DELAY)
        //{
            int flags;
            // When the window is resized (we're not in fullscreen mode),
            // save the new window size.
            flags = SDL_GetWindowFlags(screen);
            if ((flags & SDL_WINDOW_FULLSCREEN_DESKTOP) == 0)
            {
                SDL_GetWindowSize(screen, &window_width, &window_height);

                // Adjust the window by resizing again so that the window
                // is the right aspect ratio.
                AdjustWindowSize();
                SDL_SetWindowSize(screen, window_width, window_height);
            }
            CreateUpscaledTexture(false);
            need_resize = false;
            palette_to_set = true;
        //}
        /*else
        {
            return;
        }*/
    }

    UpdateGrab();

#if 0 // SDL2-TODO
    // Don't update the screen if the window isn't visible.
    // Not doing this breaks under Windows when we alt-tab away
    // while fullscreen.

    if (!(SDL_GetAppState() & SDL_APPACTIVE))
        return;
#endif

#if 0
    // draws little dots on the bottom of the screen

    if (display_fps_dots)
    {
	i = I_GetTime();
	tics = i - lasttic;
	lasttic = i;
	if (tics > 20) tics = 20;

	for (i=0 ; i<tics*4 ; i+=4)
	    I_VideoBuffer[ (SCREENHEIGHT-1)*SCREENWIDTH + i] = 0xff;
	for ( ; i<20*4 ; i+=4)
	    I_VideoBuffer[ (SCREENHEIGHT-1)*SCREENWIDTH + i] = 0x0;
    }

    // Draw disk icon before blit, if necessary.
    V_DrawDiskIcon();
#endif

    if (palette_to_set)
    {
        SDL_SetPaletteColors(screenbuffer->format->palette, palette, 0, 256);
        palette_to_set = false;

        if (vga_porch_flash)
        {
            // "flash" the pillars/letterboxes with palette changes, emulating
            // VGA "porch" behaviour (GitHub issue #832)
            SDL_SetRenderDrawColor(renderer, palette[0].r, palette[0].g,
                palette[0].b, SDL_ALPHA_OPAQUE);
        }
    }

    if (ground_active && smooth_scroll && scene_active && I_SpritesAvailable())
    {
        scene_drawn = DrawScene();
        if (!scene_drawn)
        {
            printf("DrawScene: falling back to CPU rendering: %s\n", SDL_GetError());
            sprites_ok = false;
            ISPR_Shutdown();
            I_SetGroundLayer(NULL, NULL, NULL, 0, 0, 0);
        }
    }
    if (!scene_drawn && ground_active && smooth_scroll && !scene_active)
    {
        DrawLayers();
    }
    else if (!scene_drawn)
    {
        // Blit from the paletted 8-bit screen buffer to the intermediate
        // 32-bit RGBA buffer that we can load into the texture.

        SDL_LowerBlit(screenbuffer, &blit_rect, argbbuffer, &blit_rect);

        // Update the intermediate texture with the contents of the RGBA buffer.

        SDL_UpdateTexture(texture, NULL, argbbuffer->pixels, argbbuffer->pitch);

        // Make sure the pillarboxes are kept clear each frame.

        SDL_RenderClear(renderer);

        // Render this intermediate texture into the upscaled texture
        // using "nearest" integer scaling.

        SDL_SetRenderTarget(renderer, texture_upscaled);
        SDL_RenderCopy(renderer, texture, NULL, NULL);

        // Finally, render this upscaled texture to screen using linear scaling.

        SDL_SetRenderTarget(renderer, NULL);
        SDL_RenderCopy(renderer, texture_upscaled, NULL, NULL);
    }

    // Draw!

    SDL_RenderPresent(renderer);
    last_present = SDL_GetTicks();

#if 0
    // Restore background and undo the disk indicator, if it was drawn.
    V_RestoreDiskBackground();
#endif
}


//
// I_ReadScreen
//
void I_ReadScreen (pixel_t* scr)
{
    memcpy(scr, I_VideoBuffer, SCREENWIDTH*SCREENHEIGHT*sizeof(*scr));
}


//
// I_SetPalette
//
void I_SetPalette (uint8_t *doompalette, int start /* = 0 */)
{
    int i;

    doompalette += start * 3;

    for (i=start; i<256; ++i)
    {
        palette[i].r = *doompalette++ << 2;
        palette[i].g = *doompalette++ << 2;
        palette[i].b = *doompalette++ << 2;
    }

    palette_to_set = true;
    ISPR_PaletteChanged(start);
}

void I_GetPalette(uint8_t* pal)
{
    int i;

    for (i=0; i<256; ++i)
    {
        *pal++ = palette[i].r >> 2;
        *pal++ = palette[i].g >> 2;
        *pal++ = palette[i].b >> 2;
    }

}

// Given an RGB value, find the closest matching palette index.

int I_GetPaletteIndex(int r, int g, int b)
{
    int best, best_diff, diff;
    int i;

    best = 0; best_diff = INT_MAX;

    for (i = 0; i < 256; ++i)
    {
        diff = (r - palette[i].r) * (r - palette[i].r)
             + (g - palette[i].g) * (g - palette[i].g)
             + (b - palette[i].b) * (b - palette[i].b);

        if (diff < best_diff)
        {
            best = i;
            best_diff = diff;
        }

        if (diff == 0)
        {
            break;
        }
    }

    return best;
}

//
// Set the window title
//

void I_SetWindowTitle(const char *title)
{
    window_title = title;
}

//
// Call the SDL function to set the window title, based on
// the title set with I_SetWindowTitle.
//

void I_InitWindowTitle(void)
{
    SDL_SetWindowTitle(screen, raptorwindowtitle);
#if 0
    char *buf;

    buf = M_StringJoin(window_title, " - ", PACKAGE_STRING, NULL);
    SDL_SetWindowTitle(screen, buf);
    free(buf);
#endif
}

// Set the application icon

void I_InitWindowIcon(void)
{
#if 0
    SDL_Surface *surface;

    surface = SDL_CreateRGBSurfaceFrom((void *) icon_data, icon_w, icon_h,
                                       32, icon_w * 4,
                                       0xff << 24, 0xff << 16,
                                       0xff << 8, 0xff << 0);

    SDL_SetWindowIcon(screen, surface);
    SDL_FreeSurface(surface);
#endif
}

// Set video size to a particular scale factor (1x, 2x, 3x, etc.)

/*static void SetScaleFactor(int factor)
{
    // Pick 320x200 or 320x240, depending on aspect ratio correct

    window_width = factor * SCREENWIDTH;
    window_height = factor * actualheight;
    fullscreen = false;
}*/

void I_GraphicsCheckCommandLine(void)
{
#if 0
    int i;

    //!
    // @category video
    // @vanilla
    //
    // Disable blitting the screen.
    //

    noblit = M_CheckParm ("-noblit");

    //!
    // @category video
    //
    // Don't grab the mouse when running in windowed mode.
    //

    nograbmouse_override = M_ParmExists("-nograbmouse");

    // default to fullscreen mode, allow override with command line
    // nofullscreen because we love prboom

    //!
    // @category video
    //
    // Run in a window.
    //

    if (M_CheckParm("-window") || M_CheckParm("-nofullscreen"))
    {
        fullscreen = false;
    }

    //!
    // @category video
    //
    // Run in fullscreen mode.
    //

    if (M_CheckParm("-fullscreen"))
    {
        fullscreen = true;
    }

    //!
    // @category video
    //
    // Disable the mouse.
    //

    nomouse = M_CheckParm("-nomouse") > 0;

    //!
    // @category video
    // @arg <x>
    //
    // Specify the screen width, in pixels. Implies -window.
    //

    i = M_CheckParmWithArgs("-width", 1);

    if (i > 0)
    {
        window_width = atoi(myargv[i + 1]);
        fullscreen = false;
    }

    //!
    // @category video
    // @arg <y>
    //
    // Specify the screen height, in pixels. Implies -window.
    //

    i = M_CheckParmWithArgs("-height", 1);

    if (i > 0)
    {
        window_height = atoi(myargv[i + 1]);
        fullscreen = false;
    }

    //!
    // @category video
    // @arg <WxY>
    //
    // Specify the dimensions of the window. Implies -window.
    //

    i = M_CheckParmWithArgs("-geometry", 1);

    if (i > 0)
    {
        int w, h, s;

        s = sscanf(myargv[i + 1], "%ix%i", &w, &h);
        if (s == 2)
        {
            window_width = w;
            window_height = h;
            fullscreen = false;
        }
    }

    //!
    // @category video
    //
    // Don't scale up the screen. Implies -window.
    //

    if (M_CheckParm("-1"))
    {
        SetScaleFactor(1);
    }

    //!
    // @category video
    //
    // Double up the screen to 2x its normal size. Implies -window.
    //

    if (M_CheckParm("-2"))
    {
        SetScaleFactor(2);
    }

    //!
    // @category video
    //
    // Double up the screen to 3x its normal size. Implies -window.
    //

    if (M_CheckParm("-3"))
    {
        SetScaleFactor(3);
    }
#endif
}

// Check if we have been invoked as a screensaver by xscreensaver.

void I_CheckIsScreensaver(void)
{
    char *env;

    env = getenv("XSCREENSAVER_WINDOW");

    if (env != NULL)
    {
        screensaver_mode = true;
    }
}

static void SetSDLVideoDriver(void)
{
    // Allow a default value for the SDL video driver to be specified
    // in the configuration file.

    if (strcmp(video_driver, "") != 0)
    {
        char *env_string;

        env_string = M_StringJoin("SDL_VIDEODRIVER=", video_driver, NULL);
        putenv(env_string);
        free(env_string);
    }
}

// Check the display bounds of the display referred to by 'video_display' and
// set x and y to a location that places the window in the center of that
// display.
static void CenterWindow(int *x, int *y, int w, int h)
{
    SDL_Rect bounds;

    if (SDL_GetDisplayBounds(video_display, &bounds) < 0)
    {
        fprintf(stderr, "CenterWindow: Failed to read display bounds "
                        "for display #%d!\n", video_display);
        return;
    }

    *x = bounds.x + SDL_max((bounds.w - w) / 2, 0);
    *y = bounds.y + SDL_max((bounds.h - h) / 2, 0);
}

void I_GetWindowPosition(int *x, int *y, int w, int h)
{
    // Check that video_display corresponds to a display that really exists,
    // and if it doesn't, reset it.
    if (video_display < 0 || video_display >= SDL_GetNumVideoDisplays())
    {
        fprintf(stderr,
                "I_GetWindowPosition: We were configured to run on display #%d, "
                "but it no longer exists (max %d). Moving to display 0.\n",
                video_display, SDL_GetNumVideoDisplays() - 1);
        video_display = 0;
    }

    // in fullscreen mode, the window "position" still matters, because
    // we use it to control which display we run fullscreen on.

    if (fullscreen)
    {
        CenterWindow(x, y, w, h);
        return;
    }

    // in windowed mode, the desired window position can be specified
    // in the configuration file.

    if (window_position == NULL || !strcmp(window_position, ""))
    {
        *x = *y = SDL_WINDOWPOS_UNDEFINED;
    }
    else if (!strcmp(window_position, "center"))
    {
        // Note: SDL has a SDL_WINDOWPOS_CENTER, but this is useless for our
        // purposes, since we also want to control which display we appear on.
        // So we have to do this ourselves.
        CenterWindow(x, y, w, h);
    }
    else if (sscanf(window_position, "%i,%i", x, y) != 2)
    {
        // invalid format: revert to default
        fprintf(stderr, "I_GetWindowPosition: invalid window_position setting\n");
        *x = *y = SDL_WINDOWPOS_UNDEFINED;
    }
}

static void SetVideoMode(void)
{
    int w, h;
    int x, y;
    unsigned int rmask, gmask, bmask, amask;
    int bpp;
    int window_flags = 0, renderer_flags = 0;
    SDL_DisplayMode mode;

    w = window_width;
    h = window_height;

    // In windowed mode, the window can be resized while the game is
    // running.
    window_flags = SDL_WINDOW_RESIZABLE;

    // Set the highdpi flag - this makes a big difference on Macs with
    // retina displays, especially when using small window sizes.
    window_flags |= SDL_WINDOW_ALLOW_HIGHDPI;

    if (fullscreen)
    {
        if (fullscreen_width == 0 && fullscreen_height == 0)
        {
            // This window_flags means "Never change the screen resolution!
            // Instead, draw to the entire screen by scaling the texture
            // appropriately".
            window_flags |= SDL_WINDOW_FULLSCREEN_DESKTOP;
        }
        else
        {
            w = fullscreen_width;
            h = fullscreen_height;
            window_flags |= SDL_WINDOW_FULLSCREEN;
        }
    }

    // Running without window decorations is potentially useful if you're
    // playing in three window mode and want to line up three game windows
    // next to each other on a single desktop.
    // Deliberately not documented because I'm not sure how useful this is yet.
#if 0
    if (M_ParmExists("-borderless"))
    {
        window_flags |= SDL_WINDOW_BORDERLESS;
    }
#endif

    I_GetWindowPosition(&x, &y, w, h);

    // Create window and renderer contexts. We set the window title
    // later anyway and leave the window position "undefined". If
    // "window_flags" contains the fullscreen flag (see above), then
    // w and h are ignored.

    if (screen == NULL)
    {
        screen = SDL_CreateWindow(NULL, x, y, w, h, window_flags);

        if (screen == NULL)
        {
            EXIT_Error("Error creating window for video startup: %s",
            SDL_GetError());
        }

        pixel_format = SDL_GetWindowPixelFormat(screen);

        SDL_SetWindowMinimumSize(screen, SCREENWIDTH, actualheight);

        I_InitWindowTitle();
        I_InitWindowIcon();
    }

    // The SDL_RENDERER_TARGETTEXTURE flag is required to render the
    // intermediate texture into the upscaled texture.
    renderer_flags = SDL_RENDERER_TARGETTEXTURE;

    if (SDL_GetCurrentDisplayMode(video_display, &mode) != 0)
    {
        EXIT_Error("Could not get display mode for video display #%d: %s",
        video_display, SDL_GetError());
    }

    // Game timing runs off the 70 Hz wall-clock frame counter, so vsync
    // only removes tearing and does not change the game speed.
    if (vsync && mode.refresh_rate > 0)
    {
        renderer_flags |= SDL_RENDERER_PRESENTVSYNC;
    }

    if (force_software_renderer)
    {
        renderer_flags |= SDL_RENDERER_SOFTWARE;
        renderer_flags &= ~SDL_RENDERER_PRESENTVSYNC;
    }

    if (renderer != NULL)
    {
        ISPR_Shutdown();
        SDL_DestroyRenderer(renderer);
        // all associated textures get destroyed
        texture = NULL;
        texture_upscaled = NULL;
        texture_ground = NULL;
        texture_ground_up = NULL;
        texture_sky = NULL;
        texture_sky_up = NULL;
        texture_light = NULL;
        texture_light_up = NULL;
    }

    renderer = SDL_CreateRenderer(screen, -1, renderer_flags);

    // If we could not find a matching render driver,
    // try again without hardware acceleration.

    if (renderer == NULL && !force_software_renderer)
    {
        renderer_flags |= SDL_RENDERER_SOFTWARE;
        renderer_flags &= ~SDL_RENDERER_PRESENTVSYNC;

        renderer = SDL_CreateRenderer(screen, -1, renderer_flags);

        // If this helped, save the setting for later.
        if (renderer != NULL)
        {
            force_software_renderer = 1;
        }
    }

    if (renderer == NULL)
    {
        EXIT_Error("Error creating renderer for screen window: %s",
                SDL_GetError());
    }

    sprites_ok = ISPR_Init(renderer);

    // Pacing of the extra presents between ticks ( I_PresentDue )
    {
        SDL_RendererInfo rinfo;

        vsync_active = SDL_GetRendererInfo(renderer, &rinfo) == 0
                    && (rinfo.flags & SDL_RENDERER_PRESENTVSYNC) != 0;
        present_interval = 1000 / (mode.refresh_rate > 0 ? mode.refresh_rate : 60);
    }

    // Important: Set the "logical size" of the rendering context. At the same
    // time this also defines the aspect ratio that is preserved while scaling
    // and stretching the texture into the window.

    if (aspect_ratio_correct || integer_scaling)
    {
        SDL_RenderSetLogicalSize(renderer,
                                 SCREENWIDTH,
                                 actualheight);
    }

    // Force integer scales for resolution-independent rendering.

#if SDL_VERSION_ATLEAST(2, 0, 5)
    SDL_RenderSetIntegerScale(renderer, (SDL_bool)integer_scaling);
#endif

    // Blank out the full screen area in case there is any junk in
    // the borders that won't otherwise be overwritten.

    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
    SDL_RenderClear(renderer);
    SDL_RenderPresent(renderer);

    // Create the 8-bit paletted and the 32-bit RGBA screenbuffer surfaces.

    if (screenbuffer != NULL)
    {
        SDL_FreeSurface(screenbuffer);
        screenbuffer = NULL;
    }

    if (screenbuffer == NULL)
    {
        screenbuffer = SDL_CreateRGBSurface(0,
                                            SCREENWIDTH, SCREENHEIGHT, 8,
                                            0, 0, 0, 0);
        SDL_FillRect(screenbuffer, NULL, 0);
    }

    // Format of argbbuffer must match the screen pixel format because we
    // import the surface data into the texture.

    if (argbbuffer != NULL)
    {
        SDL_FreeSurface(argbbuffer);
        argbbuffer = NULL;
    }

    if (argbbuffer == NULL)
    {
        SDL_PixelFormatEnumToMasks(pixel_format, &bpp,
                                   &rmask, &gmask, &bmask, &amask);
        argbbuffer = SDL_CreateRGBSurface(0,
                                          SCREENWIDTH, SCREENHEIGHT, bpp,
                                          rmask, gmask, bmask, amask);
        SDL_FillRect(argbbuffer, NULL, 0);
    }

    if (texture != NULL)
    {
        SDL_DestroyTexture(texture);
    }

    // Set the scaling quality for rendering the intermediate texture into
    // the upscaled texture to "nearest", which is gritty and pixelated and
    // resembles software scaling pretty well.

    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "nearest");

    // Create the intermediate texture that the RGBA surface gets loaded into.
    // The SDL_TEXTUREACCESS_STREAMING flag means that this texture's content
    // is going to change frequently.

    texture = SDL_CreateTexture(renderer,
                                pixel_format,
                                SDL_TEXTUREACCESS_STREAMING,
                                SCREENWIDTH, SCREENHEIGHT);

    // Buffers and textures for smooth scrolling ( I_SetGroundLayer )

    if (smooth_scroll)
    {
        CreateLayers();
    }

    // Initially create the upscaled texture for rendering to screen

    CreateUpscaledTexture(true);
}

void I_InitGraphics(uint8_t *pal)
{
    SDL_Event dummy;
    char *env;
    int ww = 0, wh = 0;
    int rw = 0, rh = 0;

    // Pass through the XSCREENSAVER_WINDOW environment variable to
    // SDL_WINDOWID, to embed the SDL window into the Xscreensaver
    // window.

    env = getenv("XSCREENSAVER_WINDOW");

    if (env != NULL)
    {
        char winenv[30];
        unsigned int winid;

        sscanf(env, "0x%x", &winid);
        M_snprintf(winenv, sizeof(winenv), "SDL_WINDOWID=%u", winid);

        putenv(winenv);
    }

    SetSDLVideoDriver();

    if (SDL_Init(SDL_INIT_VIDEO) < 0)
    {
        EXIT_Error("Failed to initialize video: %s", SDL_GetError());
    }

    // When in screensaver mode, run full screen and auto detect
    // screen dimensions (don't change video mode)
    if (screensaver_mode)
    {
        fullscreen = true;
    }

    if (aspect_ratio_correct == 1)
    {
        actualheight = SCREENHEIGHT_4_3;
    }
    else
    {
        actualheight = SCREENHEIGHT;
    }

    // Create the game window; this may switch graphic modes depending
    // on configuration.
    AdjustWindowSize();
    SetVideoMode();

    // Start with a clear black screen
    // (screen will be flipped after we set the palette)

    SDL_FillRect(screenbuffer, NULL, 0);

    // Set the palette

    // doompal = W_CacheLumpName(DEH_String("PLAYPAL"), PU_CACHE);
    I_SetPalette(pal);
    SDL_SetPaletteColors(screenbuffer->format->palette, palette, 0, 256);

    // SDL2-TODO UpdateFocus();
    SDL_ShowCursor(false);
    UpdateGrab();

    // On some systems, it takes a second or so for the screen to settle
    // after changing modes.  We include the option to add a delay when
    // setting the screen mode, so that the game doesn't start immediately
    // with the player unable to see anything.

    if (fullscreen && !screensaver_mode)
    {
        SDL_Delay(startup_delay);
    }

    // The actual 320x200 canvas that we draw to. This is the pixel buffer of
    // the 8-bit paletted screen buffer that gets blit on an intermediate
    // 32-bit RGBA screen buffer that gets loaded into a texture that gets
    // finally rendered into our window or full screen in I_FinishUpdate().

    I_VideoBuffer = (pixel_t*)screenbuffer->pixels;
    // V_RestoreBuffer();

    // Clear the screen to black.

    memset(I_VideoBuffer, 0, SCREENWIDTH * SCREENHEIGHT * sizeof(*I_VideoBuffer));

    // clear out any events waiting at the start and center the mouse

    while (SDL_PollEvent(&dummy));

    initialized = true;

    // Call I_ShutdownGraphics on quit

    // I_AtExit(I_ShutdownGraphics, true);

    // If the window size differs from renderer output size,
    // it is a high-DPI display.

    SDL_GetWindowSize(screen, &ww, &wh);
    SDL_GetRendererOutputSize(renderer, &rw, &rh);

    if (rw != ww)
    {
        highdpi = true;
    }
}

// Bind all variables controlling video options into the configuration
// file system.
#if 0
void I_BindVideoVariables(void)
{
    M_BindIntVariable("use_mouse",                 &usemouse);
    M_BindIntVariable("fullscreen",                &fullscreen);
    M_BindIntVariable("video_display",             &video_display);
    M_BindIntVariable("aspect_ratio_correct",      &aspect_ratio_correct);
    M_BindIntVariable("integer_scaling",           &integer_scaling);
    M_BindIntVariable("vga_porch_flash",           &vga_porch_flash);
    M_BindIntVariable("startup_delay",             &startup_delay);
    M_BindIntVariable("fullscreen_width",          &fullscreen_width);
    M_BindIntVariable("fullscreen_height",         &fullscreen_height);
    M_BindIntVariable("force_software_renderer",   &force_software_renderer);
    M_BindIntVariable("max_scaling_buffer_pixels", &max_scaling_buffer_pixels);
    M_BindIntVariable("window_width",              &window_width);
    M_BindIntVariable("window_height",             &window_height);
    M_BindIntVariable("grabmouse",                 &grabmouse);
    M_BindStringVariable("video_driver",           &video_driver);
    M_BindStringVariable("window_position",        &window_position);
    M_BindIntVariable("usegamma",                  &usegamma);
    M_BindIntVariable("png_screenshots",           &png_screenshots);
}
#endif

void I_GetMousePos(int *x, int *y)
{
    SDL_Rect viewport;
    float sx, sy;
    int rw, rh;
    SDL_GetMouseState(x, y);
    SDL_RenderGetViewport(renderer, &viewport);
    
    if (aspect_ratio_correct)
        SDL_RenderGetScale(renderer, &sx, &sy);
    else
    {
        SDL_GetRendererOutputSize(renderer, &rw, &rh);
        sx = (float)rw / SCREENWIDTH;
        sy = (float)rh / actualheight;
    }

    if (highdpi)
    {
        sx /= 2;
        sy /= 2;
    }

    *x = (int)(*x / sx) - viewport.x;
    *y = (int)(((*y / sy - viewport.y) * (float)SCREENHEIGHT) / actualheight);
}

void I_SetMousePos(int x, int y)
{
    SDL_Rect viewport;
    float sx, sy;
    int rw, rh;
    SDL_RenderGetViewport(renderer, &viewport);
    
    if (aspect_ratio_correct)
        SDL_RenderGetScale(renderer, &sx, &sy);
    else
    {
        SDL_GetRendererOutputSize(renderer, &rw, &rh);
        sx = (float)rw / SCREENWIDTH;
        sy = (float)rh / actualheight;
    }

    if (highdpi)
    {
        sx /= 2;
        sy /= 2;
    }

    x = (int)((x + viewport.x) * sx);
    y = (int)(((y * actualheight) / (float)SCREENHEIGHT + viewport.y) * sy);
    SDL_WarpMouseInWindow(screen, x, y);
}

void closewindow(void)
{
    SDL_DestroyWindow(screen);
}

bool I_GetNeedResize(bool setonlypos)
{
    if (!need_resize_ext)
    {
        old_mx = cur_mx;
        old_my = cur_my;

        if (g_drawcursor)
            setpos = true;

        return false;
    }
    else
    {
        if (setonlypos)
            PTR_SetPos(old_mx, old_my);
        else if (setpos)
        {
            #ifdef __ANDROID__
            PTR_SetPos(old_mx, old_my);
            #endif //__ANDROID__
            GFX_DisplayUpdate();
            I_FinishUpdate();
        }
        else
        {
            GFX_DisplayUpdate();
            I_FinishUpdate();
        }

        need_resize_ext = false;
        setpos = false;

        return true;
    }
}
