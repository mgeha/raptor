#include "SDL.h"
#include "musapi.h"
#include "fx.h"
#include "gssapi.h"
#include "cards.h"
#include "entypes.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>

#define CHECK(condition) do { if (!(condition)) { \
    std::fprintf(stderr, "line %d: %s (%s)\n", __LINE__, #condition, SDL_GetError()); std::exit(1); \
} } while (0)

int sys_midi, winmm_mpu_device, core_dls_synth, core_midi_port, alsaclient, alsaport;
int fx_freq = 22050, gsshack, gssrate = 140;
static SDL_AudioDeviceID audio;
static int depth, lock_calls;
static SDL_atomic_t notes;

// Same ordering and recursive main-thread semantics as SND_Lock in fx.cpp.
// Use the real poll mutex and a real SDL dummy audio device.
void SND_Lock()
{
    ++lock_calls;
    if (depth++ == 0)
    {
        MUS_LockPoll();
        SDL_LockAudioDevice(audio);
    }
}
void SND_Unlock()
{
    CHECK(depth > 0);
    if (--depth == 0)
    {
        SDL_UnlockAudioDevice(audio);
        MUS_UnlockPoll();
    }
}
void GSS_Poll() {}
void GSS_Service() {}
int GSS_NeedsPoll() { return 0; }
static int init(int) { return 1; }
static void deinit() {}
static void note(int, unsigned int, unsigned int) { SDL_AtomicAdd(&notes, 1); }
static void mix(int16_t *, int) {}
musdevice_t mus_device_opl = {init, deinit, mix, nullptr, note};
musdevice_t mus_device_tsf = {init, deinit, mix, nullptr, note};
musdevice_t mus_device_winmm = {init, deinit, nullptr, nullptr, note};
musdevice_t mus_device_alsa = {init, deinit, nullptr, nullptr, note};
musdevice_t mus_device_corea = {init, deinit, nullptr, nullptr, note};
musdevice_t mus_device_corem = {init, deinit, nullptr, nullptr, note};

static void fill(void *, Uint8 *stream, int bytes)
{
    std::memset(stream, 0, bytes);
    MUS_Mix(reinterpret_cast<int16_t *>(stream), bytes / (2 * sizeof(int16_t)));
}

// One note, a one-tick delay, then song end; little-endian MUS header.
static unsigned char song[] = {'M','U','S',0x1a, 4,0, 10,0, 1,0, 0x90,60,1, 0x60};

static void wait_stopped()
{
    Uint32 start = SDL_GetTicks();
    while (MUS_SongPlaying() && SDL_GetTicks() - start < 4000)
        SDL_Delay(1);
    CHECK(!MUS_SongPlaying());
}

static void run(bool system_midi)
{
    sys_midi = system_midi;
    CHECK(MUS_Init(M_GMIDI, 0));
    MUS_StartPollThread();
    SDL_PauseAudioDevice(audio, system_midi ? 1 : 0);
    int calls = lock_calls;
    CHECK(!MUS_SongPlaying());
    CHECK(lock_calls == calls + 1); // the query takes SND_Lock

    int before = SDL_AtomicGet(&notes);
    MUS_PlaySong(song, 0, 0);
    wait_stopped();
    CHECK(SDL_AtomicGet(&notes) > before);

    MUS_PlaySong(song, 1, 0);
    CHECK(MUS_SongPlaying());
    MUS_StopSong(0);
    CHECK(!MUS_SongPlaying());

    MUS_PlaySong(song, 1, 0);
    MUS_StopSong(1);
    wait_stopped();

    for (int i = 0; i < 80; ++i)
    {
        MUS_PlaySong(song, 1, 0);
        for (int j = 0; j < 10; ++j)
            CHECK(MUS_SongPlaying());
        if (i & 1) MUS_StopSong(0);
        SDL_Delay(1);
    }
    MUS_StopSong(0);
    CHECK(!MUS_SongPlaying());
    MUS_PlaySong(song, 1, 0);
    MUS_DeInit(); // teardown also excludes the running sequencer/callback
    MUS_StopPollThread();
    SDL_PauseAudioDevice(audio, 1);
    CHECK(!MUS_SongPlaying() && depth == 0);
}

int main()
{
    SDL_SetMainReady();
    CHECK(SDL_Init(SDL_INIT_TIMER | SDL_INIT_AUDIO) == 0);
    SDL_AudioSpec desired = {}, actual = {};
    desired.freq = fx_freq;
    desired.format = AUDIO_S16SYS;
    desired.channels = 2;
    desired.samples = 256;
    desired.callback = fill;
    audio = SDL_OpenAudioDevice(nullptr, 0, &desired, &actual, 0);
    CHECK(audio != 0);
    CHECK(actual.freq == fx_freq);
    run(true);
    run(false);
    SDL_CloseAudioDevice(audio);
    SDL_Quit();
    std::puts("music regression tests passed");
    return 0;
}
