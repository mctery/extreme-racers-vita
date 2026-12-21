// BASS 2.3 and BASS_FX, as far as game.exe uses them: samples with one channel each, the engine sound as a looped stream whose
// speed changes, and the tracker music (MO3, played by libopenmpt). A thread mixes everything to 48 kHz stereo.
//
// Sounds and music are decoded by a second thread: the calls that load them only read the header. What is started before it is
// ready begins once it is. The music takes 3 seconds on the Vita, so it is kept when the game frees it: it has one piece for the
// menus and the races, and loads it again each time. The same thread moves the music to the place the game asks for, which
// takes up to 0.1 seconds on the Vita; the music waits that long, the sounds do not.
#include "opengl.h"
#include <winapi/bass.h>
#include <winapi/bass_fx.h>
#include <lib/file.h>
#include <lib/heap.h>
#include <lib/winapp.h>
#include <platform/config.h>
#include <platform/cores.h>
#include <platform/log.h>
#include <platform/perf.h>
#include <platform/sync.h>
#include <psp2/audioout.h>
#include <psp2/kernel/processmgr.h>
#include <libopenmpt/libopenmpt.h>
#include <algorithm>
#include <arm_neon.h>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <string>
#include <vector>

extern "C" int stb_vorbis_decode_memory(const unsigned char* data, int length, int* channels, int* rate, short** output);

#define ER_ARGS WinApplication* app, x86::CPU& cpu
#define ER_UNUSED RC_USE(app); RC_USE(cpu)

namespace win32
{

namespace
{

const int Rate = 48000, Block = 512;
enum { FlagLoop = 4, Flag3D = 8 };
enum Error { Ok = 0, ErrorFile = 2, ErrorHandle = 5, ErrorInit = 8, ErrorNo3D = 21, ErrorFormat = 41 };

// BASS_SAMPLE of version 2.3
struct Info
{
    uint32_t frequency, volume;
    int32_t pan;
    uint32_t flags, length, max, resolution, channels, gap, mode3d;
    float nearest, farthest;
    uint32_t insideAngle, outsideAngle, outsideVolume, vam, priority;
};
static_assert(sizeof(Info) == 68, "BASS_SAMPLE");

struct Sound
{
    ~Sound() { free(pcm); }

    std::vector<uint8_t> file;
    int16_t*    pcm = nullptr;              // set by the loading thread once it is there
    uint32_t    frames = 0;
    Info        info = {};
    bool        stream = false;             // the engine sound; its volume is not the one of the samples
    // The channel
    bool        playing = false;
    uint64_t    position = 0;               // 32.32 frames
    float       speed = 0;                  // frames per second, 0: the sound's own
    float       volume = 1, pan = 0;
    float       at[3] = {};
    float       gain[2] = {};               // the last block's, left and right
};

struct Music
{
    std::vector<uint8_t> file;
    uint32_t    length = 0, sum = 0;        // of the file, to know it again
    openmpt_module* module = nullptr;
    int         order = -1;
    bool        playing = false, loading = true;
};

const uint32_t SampleHandle = 0x10000, ChannelHandle = 0x20000, MusicHandle = 0x30000;

pf::LwMutex     s_lock("bass");             // the lists, the channels
pf::Semaphore*  s_jobs;
std::vector<Sound*> s_sounds;               // by handle; null: freed
std::deque<Sound*>  s_toDecode;
Sound*          s_decoding;                 // the loading thread is at it
bool            s_unwanted;                 // and may throw it away
Music*          s_music;                    // the one that plays
Music*          s_toLoad;                   // waits for the loading thread
Music*          s_opening;                  // the loading thread is at it
Music*          s_spare;                    // freed, but kept
Music*          s_inUse;                    // the mixer is at it
std::vector<Music*> s_toFree;
uint32_t        s_musicHandle = MusicHandle;
float           s_master[3] = { 1, 1, 1 };  // samples, streams, music
struct { float position[3] = {}, front[3] = { 0, 0, 1 }, top[3] = { 0, 1, 0 }; } s_listener;
int             s_error = Ok;
int             s_port = -1;

uint32_t fail(int error) { s_error = error; return 0; }
uint32_t done() { s_error = Ok; return 1; }

bool s_timed;                               // timing_log=on

struct Locked
{
    Locked()
    {
        const bool timed = s_timed && gl::onMainThread();
        const uint32_t started = timed ? pf::perf::now() : 0;
        s_lock.lock();
        if (timed)
            gl::addPart(gl::PartSound, pf::perf::now() - started);
    }
    ~Locked() { s_lock.unlock(); }
};

Sound* sound(uint32_t handle)               // a sample, or its channel
{
    const uint32_t index = handle & 0xffff;
    return handle >= SampleHandle && handle < MusicHandle && index < s_sounds.size() ? s_sounds[index] : nullptr;
}

// ---- Loading ----

struct Wave { int rate, channels, bits; const uint8_t* data; uint32_t bytes; };

bool readWave(const std::vector<uint8_t>& f, Wave& wave)
{
    if (f.size() < 44 || memcmp(f.data(), "RIFF", 4) || memcmp(f.data() + 8, "WAVE", 4))
        return false;
    wave = Wave{ 0, 0, 0, nullptr, 0 };
    for (size_t at = 12; at + 8 <= f.size(); )
    {
        uint32_t size;
        memcpy(&size, &f[at + 4], 4);
        const size_t body = at + 8;
        size = uint32_t(std::min<size_t>(size, f.size() - body));
        if (!memcmp(&f[at], "fmt ", 4) && size >= 16)
        {
            uint16_t format, channels, bits;
            memcpy(&format, &f[body], 2), memcpy(&channels, &f[body + 2], 2), memcpy(&wave.rate, &f[body + 4], 4), memcpy(&bits, &f[body + 14], 2);
            if (format != 1 || channels < 1 || channels > 2 || (bits != 8 && bits != 16))
                return false;
            wave.channels = channels, wave.bits = bits;
        }
        else if (!memcmp(&f[at], "data", 4))
            wave.data = &f[body], wave.bytes = size;
        at = body + size + (size & 1);
    }
    return wave.channels && wave.data;
}

// What the file says about itself, without decoding it.
bool readHeader(Sound& s)
{
    Wave wave;
    if (readWave(s.file, wave))
    {
        s.info.frequency = uint32_t(wave.rate), s.info.channels = uint32_t(wave.channels), s.info.resolution = uint32_t(wave.bits);
        s.frames = wave.bytes / uint32_t(wave.channels * wave.bits / 8);
    }
    else
    {
        static const uint8_t mark[] = { 1, 'v', 'o', 'r', 'b', 'i', 's' };
        if (s.file.size() < 64 || memcmp(s.file.data(), "OggS", 4))
            return false;
        const auto head = std::search(s.file.begin(), s.file.begin() + 64, mark, mark + 7);
        if (s.file.begin() + 64 - head < 16)
            return false;
        s.info.channels = head[11], s.info.resolution = 16;
        memcpy(&s.info.frequency, &head[12], 4);
        static const uint8_t page[] = { 'O', 'g', 'g', 'S' };
        const auto last = std::find_end(s.file.begin(), s.file.end(), page, page + 4);      // ends with the number of frames
        if (s.file.end() - last >= 10)
            memcpy(&s.frames, &last[6], 4);
    }
    s.info.length = s.frames * s.info.channels * 2;
    return s.info.channels >= 1 && s.info.channels <= 2 && s.info.frequency;
}

void decode(Sound& s)
{
    Wave wave;
    int16_t* pcm = nullptr;
    uint32_t frames = 0;
    if (readWave(s.file, wave))
    {
        frames = wave.bytes / uint32_t(wave.channels * wave.bits / 8);
        const uint32_t count = frames * uint32_t(wave.channels);
        pcm = static_cast<int16_t*>(malloc(count * 2 + 4));
        if (pcm && wave.bits == 16)
            memcpy(pcm, wave.data, count * 2);
        else if (pcm)
            for (uint32_t i = 0; i < count; ++i)
                pcm[i] = int16_t((wave.data[i] - 128) * 256);
    }
    else
    {
        int channels = 0, rate = 0;
        const int n = stb_vorbis_decode_memory(s.file.data(), int(s.file.size()), &channels, &rate, &pcm);
        frames = n > 0 && channels == int(s.info.channels) ? uint32_t(n) : 0;
    }
    std::vector<uint8_t>().swap(s.file);
    if (!pcm || !frames)
    {
        pf::logError("bass: a sound cannot be decoded");
        return;
    }
    Locked lock;
    s.pcm = pcm;
    s.frames = frames;
}

// With the lock held: instead of freeing it. The one kept before goes.
void keep(Music* music)
{
    if (s_spare)
        s_toFree.push_back(s_spare), s_jobs->post(1);
    s_spare = music;
}

// Above the threads that make pictures (pictures.cpp), so that sounds and the place in the music are ready when the race begins.
// Loading the music takes 3 seconds; that is done below them.
const int LoaderPriority = 115;

// The place in the music that the game asked for (BASS_ChannelSetPosition). libopenmpt plays the piece from its start to there
// without sound. The mixer leaves the music out while a place is wanted.
void seekMusic()
{
    for (;;)
    {
        Music* m = nullptr;
        int order = -1;
        {
            Locked lock;
            if (!s_music || !s_music->module || s_music->order < 0)
                return;
            if (s_inUse != s_music)
                m = s_music, order = m->order;
        }
        if (!m)
        {
            sceKernelDelayThread(1000);                     // the mixer is in the middle of a block of it
            continue;
        }
        const uint32_t started = pf::perf::now();
        openmpt_module_set_position_order_row(m->module, order, 0);
        if (s_timed)
            pf::logInfo("bass: music moved to part %d in %u ms", order, unsigned((pf::perf::now() - started) / 1000));
        Locked lock;
        if (m->order == order)                              // else it is wanted somewhere else by now
            m->order = -1;
    }
}

int loadThread(void*)
{
    for (;;)
    {
        s_jobs->wait();
        Sound* next = nullptr;
        Music* music = nullptr;
        std::vector<Music*> old;
        {
            Locked lock;
            old.swap(s_toFree);
            if (!s_toDecode.empty())                        // first, they are short
                next = s_decoding = s_toDecode.front(), s_toDecode.pop_front();
            else if (s_toLoad)
                music = s_opening = s_toLoad, s_toLoad = nullptr;
        }
        for (Music* m : old)
        {
            if (m->module)
                openmpt_module_destroy(m->module);
            delete m;
        }
        if (next)
        {
            decode(*next);
            Locked lock;
            if (s_unwanted)
                delete next;
            s_decoding = nullptr;
            s_unwanted = false;
        }
        if (music)
        {
            pf::Thread::setCurrentPriority(pf::Thread::PriorityLow);
            const uint32_t started = pf::perf::now();
            int error = 0;
            openmpt_module* module = openmpt_module_create_from_memory2(music->file.data(), music->file.size(), nullptr, nullptr, nullptr, nullptr, &error, nullptr, nullptr);
            if (!module)
                pf::logError("bass: music cannot be read, error %d", error);
            else
            {
                openmpt_module_set_repeat_count(module, -1);
                openmpt_module_set_render_param(module, OPENMPT_MODULE_RENDER_INTERPOLATIONFILTER_LENGTH, 2);
                pf::logInfo("bass: music of %u KB, %d channels, loaded in %u ms", unsigned(music->file.size() / 1024), int(openmpt_module_get_num_channels(module)),
                            unsigned((pf::perf::now() - started) / 1000));
            }
            std::vector<uint8_t>().swap(music->file);
            Locked lock;
            music->module = module;
            music->loading = false;
            s_opening = nullptr;
            if (music != s_music)                           // freed in the meantime
                keep(music);
            pf::Thread::setCurrentPriority(LoaderPriority);
        }
        seekMusic();
    }
    return 0;
}

// ---- Mixing ----

// The loudness left and right of a channel with a place in the world. Axes as in DirectSound: x right, y up, z forward.
void place(const Sound& s, float& left, float& right)
{
    float to[3], distance = 0;
    for (int i = 0; i < 3; ++i)
    {
        to[i] = s.at[i] - s_listener.position[i];
        distance += to[i] * to[i];
    }
    distance = sqrtf(distance);
    const float nearest = s.info.nearest > 0 ? s.info.nearest : 1.0f;
    const float loud = nearest / std::max(nearest, std::min(distance, s.info.farthest > nearest ? s.info.farthest : distance));
    const float* f = s_listener.front, * t = s_listener.top;
    const float side[3] = { t[1] * f[2] - t[2] * f[1], t[2] * f[0] - t[0] * f[2], t[0] * f[1] - t[1] * f[0] };
    const float turn = distance > 0.01f ? (to[0] * side[0] + to[1] * side[1] + to[2] * side[2]) / distance : 0.0f;
    const float wide = std::max(-1.0f, std::min(1.0f, turn)) * 0.8f * (1.0f - std::min(1.0f, nearest * 0.25f / std::max(distance, 0.01f)));
    left *= loud * std::min(1.0f, 1.0f - wide);
    right *= loud * std::min(1.0f, 1.0f + wide);
}

void mix(Sound& s, int32_t* out)
{
    float gain[2] = { s.volume * s_master[s.stream], 0 };
    gain[1] = gain[0] * std::min(1.0f, 1.0f + s.pan);
    gain[0] *= std::min(1.0f, 1.0f - s.pan);
    if (s.info.flags & Flag3D)
        place(s, gain[0], gain[1]);
    int32_t level[2], change[2];                            // 8.24, moving to the new loudness over the block
    for (int c = 0; c < 2; ++c)
    {
        level[c] = int32_t(s.gain[c] * 16777216.0f);
        change[c] = (int32_t(gain[c] * 16777216.0f) - level[c]) / Block;
        s.gain[c] = gain[c];
    }
    const uint64_t step = uint64_t(double(s.speed > 0 ? s.speed : float(s.info.frequency)) / Rate * 4294967296.0);
    const uint64_t end = uint64_t(s.frames) << 32;
    const bool loop = (s.info.flags & FlagLoop) != 0;
    const int channels = int(s.info.channels);
    uint64_t at = s.position;
    for (int i = 0; i < Block; ++i)
    {
        if (at >= end)
        {
            if (!loop)
            {
                s.playing = false;
                at = 0;
                break;
            }
            at %= end;
        }
        const uint32_t frame = uint32_t(at >> 32), part = uint32_t(at) >> 17;       // 15 bits
        const uint32_t next = frame + 1 < s.frames ? frame + 1 : loop ? 0 : frame;
        const int16_t* a = s.pcm + frame * uint32_t(channels), * b = s.pcm + next * uint32_t(channels);
        const int32_t l = a[0] + ((b[0] - a[0]) * int32_t(part) >> 15);
        const int32_t r = channels == 2 ? a[1] + ((b[1] - a[1]) * int32_t(part) >> 15) : l;
        out[2 * i] += l * (level[0] >> 12) >> 12;
        out[2 * i + 1] += r * (level[1] >> 12) >> 12;
        level[0] += change[0], level[1] += change[1];
        at += step;
    }
    s.position = at;
}

int mixThread(void*)
{
    static int32_t sum[2 * Block] __attribute__((aligned(16)));
    static int16_t music[2 * Block] __attribute__((aligned(16)));
    static int16_t out[2][2 * Block] __attribute__((aligned(64)));
    const bool log = s_timed;
    FILE* record = pf::Config::getBool("sound_record", false) ? fopen("ux0:data/ExtremeRacers/sound.pcm", "wb") : nullptr;     // for tests
    uint32_t busy = 0, worst = 0, blocks = 0, voices = 0;
    for (int turn = 0; ; turn ^= 1)
    {
        const uint32_t started = pf::perf::now();
        uint32_t locked = 0, mixed = 0, read = 0;
        memset(sum, 0, sizeof(sum));
        Music* playing = nullptr;
        float loud = 0;
        {
            Locked lock;
            locked = pf::perf::now();
            for (Sound* s : s_sounds)
                if (s && s->playing && s->pcm)
                    mix(*s, sum), ++voices;
            mixed = pf::perf::now();
            if (s_music && s_music->playing && s_music->module && s_music->order < 0)      // else the loading thread moves it
            {
                playing = s_inUse = s_music;
                loud = s_master[2];
            }
        }
        if (playing)
        {
            const uint32_t reading = pf::perf::now();
            const int n = int(openmpt_module_read_interleaved_stereo(playing->module, Rate, Block, music));
            read = pf::perf::now() - reading;
            const int32_t gain = int32_t(loud * 0.7f * 256);
            for (int i = 0; i < 2 * n; i += 4)
                vst1q_s32(sum + i, vaddq_s32(vld1q_s32(sum + i), vshrq_n_s32(vmulq_n_s32(vmovl_s16(vld1_s16(music + i)), gain), 8)));
            Locked lock;
            s_inUse = nullptr;
        }
        for (int i = 0; i < 2 * Block; i += 8)
            vst1q_s16(out[turn] + i, vcombine_s16(vqmovn_s32(vld1q_s32(sum + i)), vqmovn_s32(vld1q_s32(sum + i + 4))));
        const uint32_t took = pf::perf::now() - started;
        busy += took;
        worst = std::max(worst, took);
        if (log && took > 20000)
            pf::logInfo("bass: a block took %u ms: %u waiting for the lock, %u mixing sounds, %u reading the music",
                        unsigned(took / 1000), unsigned((locked - started) / 1000), unsigned((mixed - locked) / 1000), unsigned(read / 1000));
        if (++blocks == 500)
        {
            if (log)
                pf::logInfo("bass: %.2f ms per block of %.1f ms, most %.2f, %.1f voices", busy * 1e-3 / blocks, Block * 1e3 / Rate, worst * 1e-3, double(voices) / blocks);
            busy = worst = blocks = voices = 0;
        }
        if (record)
            fwrite(out[turn], 1, sizeof(out[turn]), record);
        sceAudioOutOutput(s_port, out[turn]);               // returns when the block before this one has been taken
    }
    return 0;
}

// With the lock held. The mixer only touches sounds while it has the lock.
void freeSound(Sound*& s)
{
    if (!s)
        return;
    s_toDecode.erase(std::remove(s_toDecode.begin(), s_toDecode.end(), s), s_toDecode.end());
    if (s == s_decoding)
        s_unwanted = true;
    else
        delete s;
    s = nullptr;
}

void freeMusic()
{
    for (;; sceKernelDelayThread(1000))
    {
        Locked lock;
        if (s_music && s_inUse == s_music)
            continue;                                       // the mixer is in the middle of a block of it
        Music* old = s_music;
        s_music = nullptr;
        if (!old || old == s_opening)
            return;                                         // none, or being loaded: the thread keeps it when it is done
        if (old != s_toLoad)
            return keep(old);
        s_toLoad = nullptr;
        s_toFree.push_back(old);
        s_jobs->post(1);
        return;
    }
}

}

namespace bass
{

DWORD BASS_GetVersion(ER_ARGS) { ER_UNUSED; return 0x02030000; }
DWORD BASS_ErrorGetCode(ER_ARGS) { ER_UNUSED; return DWORD(s_error); }

DWORD BASS_Init(ER_ARGS, int, DWORD, DWORD, DWORD, x86::reg32)
{
    ER_UNUSED;
    if (s_port >= 0)
        return done();
    if (!pf::Config::getBool("sound", true))
        return fail(ErrorInit);
    s_port = sceAudioOutOpenPort(SCE_AUDIO_OUT_PORT_TYPE_BGM, Block, Rate, SCE_AUDIO_OUT_MODE_STEREO);
    if (s_port < 0)
    {
        pf::logError("bass: no audio port, 0x%08x", unsigned(s_port));
        return fail(ErrorInit);
    }
    s_timed = pf::Config::getBool("timing_log", false);
    s_jobs = new pf::Semaphore("bass jobs", 0, 4096);
    (new pf::Thread("sound mixer", &mixThread, nullptr, pf::Thread::PriorityHigh, 128 * 1024, pf::cores::mask(pf::cores::Audio)))->start();
    (new pf::Thread("sound loader", &loadThread, nullptr, LoaderPriority, 512 * 1024, pf::cores::mask(pf::cores::Helper)))->start();
    return done();
}

DWORD BASS_SetConfig(ER_ARGS, DWORD option, DWORD value)
{
    ER_UNUSED;
    if (option < 4 || option > 6)                           // the loudness of all samples, streams, music
        return fail(ErrorFormat);
    s_master[option - 4] = std::min<DWORD>(value, 100) / 100.0f;
    return done();
}

DWORD BASS_Stop(ER_ARGS)
{
    ER_UNUSED;
    Locked lock;
    for (Sound* s : s_sounds)
        if (s)
            s->playing = false;
    if (s_music)
        s_music->playing = false;
    return done();
}

// The game does this between the menus and a race, and loads its sounds again. The threads go on; Init finds them.
DWORD BASS_Free(ER_ARGS)
{
    ER_UNUSED;
    if (s_port < 0)
        return fail(ErrorInit);
    freeMusic();
    Locked lock;
    for (Sound*& s : s_sounds)
        freeSound(s);
    s_sounds.clear();
    return done();
}

// ---- Samples and the engine stream ----

static DWORD add(Sound* s)
{
    s->info.volume = 100;
    s->info.nearest = 1, s->info.farthest = 1e9f, s->info.insideAngle = s->info.outsideAngle = 360;
    Locked lock;
    s_sounds.push_back(s);
    s_toDecode.push_back(s);
    s_jobs->post(1);
    return DWORD(s_sounds.size() - 1);
}

DWORD BASS_SampleLoad(ER_ARGS, DWORD memory, x86::reg32 file, DWORD offset, DWORD length, DWORD most, DWORD flags)
{
    ER_UNUSED;
    if (s_port < 0 || !memory || !file)
        return fail(ErrorInit);
    Sound* s = new Sound;
    const uint8_t* data = g_guestBase + file + offset;
    s->file.assign(data, data + length);
    s->info.flags = flags & 0xffff;
    s->info.max = most;
    if (!readHeader(*s))
    {
        delete s;
        return fail(ErrorFormat);
    }
    done();
    return SampleHandle | add(s);
}

DWORD BASS_StreamCreateFile(ER_ARGS, DWORD memory, x86::reg32 file, DWORD, DWORD, DWORD)
{
    ER_UNUSED;
    if (s_port < 0 || memory)
        return fail(ErrorInit);
    const std::string path = "C:\\" + std::string(reinterpret_cast<const char*>(g_guestBase + file));
    const std::string host = win32::File::readPath(path.c_str());           // in the data folder or the installer
    FILE* f = fopen(host.c_str(), "rb");
    if (!f)
    {
        pf::logError("bass: %s not found", host.c_str());
        return fail(ErrorFile);
    }
    pf::logInfo("bass: stream %s", host.c_str());
    Sound* s = new Sound;
    fseek(f, 0, SEEK_END);
    s->file.resize(size_t(ftell(f)));
    fseek(f, 0, SEEK_SET);
    const size_t got = fread(s->file.data(), 1, s->file.size(), f);
    fclose(f);
    s->stream = true;
    if (got != s->file.size() || !readHeader(*s))
    {
        delete s;
        return fail(ErrorFormat);
    }
    done();
    return ChannelHandle | add(s);
}

DWORD BASS_StreamFree(ER_ARGS, DWORD stream)
{
    ER_UNUSED;
    Locked lock;
    if (!sound(stream))
        return fail(ErrorHandle);
    freeSound(s_sounds[stream & 0xffff]);
    return done();
}

DWORD BASS_SampleGetInfo(ER_ARGS, DWORD sample, x86::reg32 info)
{
    ER_UNUSED;
    Locked lock;
    const Sound* s = sound(sample);
    if (!s)
        return fail(ErrorHandle);
    memcpy(g_guestBase + info, &s->info, sizeof(Info));
    return done();
}

DWORD BASS_SampleSetInfo(ER_ARGS, DWORD sample, x86::reg32 info)
{
    ER_UNUSED;
    Locked lock;
    Sound* s = sound(sample);
    if (!s)
        return fail(ErrorHandle);
    const Info before = s->info;
    memcpy(&s->info, g_guestBase + info, sizeof(Info));
    s->info.frequency = before.frequency ? before.frequency : s->info.frequency;
    s->info.channels = before.channels, s->info.resolution = before.resolution, s->info.length = before.length;
    s->volume = std::min<uint32_t>(s->info.volume, 100) / 100.0f;
    s->pan = float(std::max(-100, std::min(100, int(s->info.pan)))) / 100.0f;
    return done();
}

DWORD BASS_SampleGetChannel(ER_ARGS, DWORD sample, DWORD)
{
    ER_UNUSED;
    Locked lock;
    Sound* s = sound(sample);
    if (!s)
        return fail(ErrorHandle);
    s->playing = false;                                     // every sample has one channel, which starts anew
    s->position = 0;
    done();
    return ChannelHandle | (sample & 0xffff);
}

DWORD BASS_SampleStop(ER_ARGS, DWORD sample)
{
    ER_UNUSED;
    Locked lock;
    Sound* s = sound(sample);
    if (!s)
        return fail(ErrorHandle);
    s->playing = false;
    return done();
}

DWORD BASS_ChannelPlay(ER_ARGS, DWORD channel, DWORD restart)
{
    ER_UNUSED;
    Locked lock;
    if (s_music && channel == s_musicHandle)
    {
        s_music->playing = true;
        return done();
    }
    Sound* s = sound(channel);
    if (!s)
        return fail(ErrorHandle);
    if (restart || !s->playing)
        s->position = 0, s->gain[0] = s->gain[1] = 0;
    s->playing = true;
    return done();
}

DWORD BASS_ChannelStop(ER_ARGS, DWORD channel)
{
    ER_UNUSED;
    Locked lock;
    if (s_music && channel == s_musicHandle)
        s_music->playing = false;
    else if (Sound* s = sound(channel))
        s->playing = false;
    else
        return fail(ErrorHandle);
    return done();
}

DWORD BASS_ChannelSetAttributes(ER_ARGS, DWORD channel, int frequency, int volume, int pan)
{
    ER_UNUSED;
    Locked lock;
    Sound* s = sound(channel);
    if (!s)
        return fail(ErrorHandle);
    if (frequency >= 0)
        s->speed = float(frequency);
    if (volume >= 0)
        s->volume = float(std::min(volume, 100)) / 100.0f;
    if (pan >= -100)
        s->pan = float(std::min(pan, 100)) / 100.0f;
    return done();
}

DWORD BASS_ChannelSetPosition(ER_ARGS, DWORD channel, DWORD low, DWORD)
{
    ER_UNUSED;
    Locked lock;
    if (!s_music || channel != s_musicHandle)
        return fail(ErrorHandle);
    s_music->order = int(low & 0xffff);                     // 0x80000000 | row << 16 | order
    s_jobs->post(1);
    return done();
}

// ---- Places ----

DWORD BASS_Set3DFactors(ER_ARGS, float, float, float) { ER_UNUSED; return done(); }
DWORD BASS_SetEAXParameters(ER_ARGS, int, float, float, float) { ER_UNUSED; return done(); }
void BASS_Apply3D(ER_ARGS) { ER_UNUSED; }

DWORD BASS_Set3DPosition(ER_ARGS, const float* position, const float*, const float* front, const float* top)
{
    ER_UNUSED;
    Locked lock;
    if (position) memcpy(s_listener.position, position, 12);
    if (front) memcpy(s_listener.front, front, 12);
    if (top) memcpy(s_listener.top, top, 12);
    return done();
}

DWORD BASS_ChannelSet3DPosition(ER_ARGS, DWORD channel, const float* position, const float*, const float*)
{
    ER_UNUSED;
    Locked lock;
    Sound* s = sound(channel);
    if (!s)
        return fail(ErrorHandle);
    if (position) memcpy(s->at, position, 12);
    return done();
}

DWORD BASS_ChannelSet3DAttributes(ER_ARGS, DWORD channel, int, float nearest, float farthest, int, int, int)
{
    ER_UNUSED;
    Locked lock;
    Sound* s = sound(channel);
    if (!s)
        return fail(ErrorHandle);
    if (!(s->info.flags & Flag3D))
        return fail(ErrorNo3D);
    if (nearest > 0) s->info.nearest = nearest;
    if (farthest > 0) s->info.farthest = farthest;
    return done();
}

// ---- Music ----

DWORD BASS_MusicLoad(ER_ARGS, DWORD memory, x86::reg32 file, DWORD, DWORD length, DWORD, DWORD)
{
    ER_UNUSED;
    if (s_port < 0 || !memory || !file)
        return fail(ErrorInit);
    const uint8_t* data = g_guestBase + file;
    if (!length)                                            // the game leaves it out; its allocation tells
        length = heap::size(file);
    if (length > 64 * 1024 * 1024)
    {
        pf::logError("bass: music of unknown size");
        return fail(ErrorFile);
    }
    uint32_t sum = 0;                                       // the last bytes of the allocation may be anything
    for (uint32_t i = 0, word; i + 4 <= length / 4 * 3; i += 4)
        memcpy(&word, data + i, 4), sum = (sum << 5 | sum >> 27) ^ word;
    freeMusic();
    Locked lock;
    Music* m = nullptr;
    for (Music** known : { &s_spare, &s_opening })
        if (*known && (*known)->length == length && (*known)->sum == sum)
            m = *known;
    if (m)
    {
        if (m == s_spare)
            s_spare = nullptr;
        m->playing = false;
        m->order = 0;
        s_jobs->post(1);
    }
    else
    {
        m = s_toLoad = new Music;
        m->file.assign(data, data + length);
        m->length = length, m->sum = sum;
        s_jobs->post(1);
    }
    s_music = m;
    done();
    return ++s_musicHandle;
}

DWORD BASS_MusicFree(ER_ARGS, DWORD music)
{
    ER_UNUSED;
    if (!s_music || music != s_musicHandle)
        return fail(ErrorHandle);
    freeMusic();
    return done();
}

}

namespace bass_fx
{

// The engine sound: the stream itself serves as the channel with the changed speed.
DWORD BASS_FX_TempoCreate(ER_ARGS, DWORD channel, DWORD flags)
{
    ER_UNUSED;
    Locked lock;
    Sound* s = sound(channel);
    if (!s)
        return fail(ErrorHandle);
    s->info.flags |= flags & FlagLoop;
    done();
    return channel;
}

DWORD BASS_FX_TempoSet(ER_ARGS, DWORD channel, float, float rate, float)      // the game only changes the rate
{
    ER_UNUSED;
    Locked lock;
    Sound* s = sound(channel);
    if (!s)
        return fail(ErrorHandle);
    if (rate > 0)
        s->speed = rate;
    return done();
}

}

}
