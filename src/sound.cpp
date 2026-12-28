#ifdef _WIN32
#include "common.h"
#include <mmsystem.h>
#else
#include "common.h"
#include <dlfcn.h>
#include <pthread.h>
#endif
#include "sound.h"
#include "gfx.h"
static const int SR = 44100;
static SoundScene goal, cur;
static bool muted, running;
static int station = 1;
struct Voice {
    int s;
    float t, vol, pan;
};
static Voice voices[24];
struct Req {
    int s;
    float vol, pan;
};
static Req ring[64];
static volatile unsigned rHead, rTail;  // one writer (game), one reader (audio)

// ---------- small synth parts ----------
static unsigned ns = 1;
static float noise() {
    ns = ns * 1664525u + 1013904223u;
    return (int)ns / 2147483648.f;
}
static float sn(float phase) {
    return std::sin(phase * 2 * PI);
}
static float saw(float p) {
    p -= std::floor(p);
    return 2 * p - 1;
}
static float tri(float p) {
    return std::fabs(saw(p)) * 2 - 1;
}
static float decay(float t, float k) {
    return std::exp(-t * k);
}
struct LP {
    float y;
    LP() : y(0) {}
    float run(float x, float hz) {
        y += (x - y) * std::min(1.f, 2 * PI * hz / SR);
        return y;
    }
};
static float midi(float n) {
    return 440 * std::pow(2.f, (n - 69) / 12);
}

static float voiceSample(Voice &v, bool &done) {
    float t = v.t;
    done = false;
    switch (v.s) {
        case S_ZAP:
            done = t > .35f;
            return (saw(t * (1900 - 3600 * t)) * .4f + noise() * .5f * (sn(t * 60) > 0)) * decay(t, 11);
        case S_CRASH:
            done = t > .8f;
            return noise() * decay(t, 9) * .9f + sn(70 * t) * decay(t, 12) +
                   (sn(613 * t) + sn(947 * t) + sn(1511 * t)) * .12f * decay(t, 7);
        case S_DOOR:
            done = t > .3f;
            return sn((120 - 150 * t) * t) * decay(t, 22) + noise() * .35f * decay(t, 45);
        case S_STEP:
            done = t > .09f;
            return noise() * .5f * decay(t, 75) + sn(85 * t) * .5f * decay(t, 50);
        case S_CASH:
            done = t > .7f;
            return (sn(1318.5f * t) * decay(t, 9) + (t > .09f ? sn(1975.5f * t) * decay(t - .09f, 6) : 0)) * .35f;
        case S_HORN:
            done = t > .55f;
            return (tri(392 * t) + tri(494 * t)) * .32f * std::min(1.f, t * 60) * (1 - smooth(.42f, .55f, t));
        case S_THUD:
            done = t > .4f;
            return sn((95 - 90 * t) * t) * decay(t, 12) + noise() * .2f * decay(t, 40);
        case S_UI:
            done = t > .08f;
            return sn(880 * t) * .25f * decay(t, 45);
        case S_SPLASH:
            done = t > 1.2f;
            return noise() * .7f * decay(t, 3.4f) * std::min(1.f, t * 25);
        case S_WIN: {
            done = t > 1.8f;
            static const float N[5] = {62, 66, 69, 73, 78};
            float o = 0;
            for (int i = 0; i < 5; i++) {
                float u = t - i * .13f;
                if (u > 0) o += (tri(midi(N[i]) * u) + .4f * sn(2 * midi(N[i]) * u)) * decay(u, 3);
            }
            return o * .16f;
        }
        case S_LOSE_JINGLE: {
            done = t > 1.6f;
            static const float N[4] = {64, 60, 57, 51};
            float o = 0;
            for (int i = 0; i < 4; i++) {
                float u = t - i * .22f;
                if (u > 0) o += tri(midi(N[i]) * u) * decay(u, 3.2f);
            }
            return o * .22f;
        }
        case S_SHOT:
            done = t > .5f;
            return clampf(noise() * (1.6f * decay(t, 55) + .30f * decay(t, 11)) + sn((190 - 260 * t) * t) * decay(t, 24), -1, 1);
        case S_SMG:
            done = t > .3f;
            return clampf(noise() * (1.2f * decay(t, 70) + .20f * decay(t, 16)) + sn((240 - 380 * t) * t) * .7f * decay(t, 36), -1, 1) * .8f;
        case S_BOOM: {
            done = t > 1.1f;
            float pump = t > .42f && t < .50f ? decay(t - .42f, 60) : t > .60f ? decay(t - .60f, 55) : 0;
            return clampf(noise() * (1.7f * decay(t, 26) + .40f * decay(t, 6)) + sn((110 - 90 * t) * t) * 1.2f * decay(t, 13), -1, 1) +
                   noise() * .35f * pump;
        }
        case S_RIFLE:
            done = t > .9f;
            return clampf(noise() * (1.8f * decay(t, 48) + .28f * decay(t, 6)) + sn((150 - 160 * t) * t) * decay(t, 20), -1, 1);
        case S_CLICK:
            done = t > .06f;
            return noise() * .35f * decay(t, 130) + sn(2100 * t) * .15f * decay(t, 90);
        case S_RELOAD: {
            done = t > .75f;
            float a = t < .25f ? t : t < .55f ? t - .25f : t - .55f;
            return noise() * .38f * decay(a, 70) + sn((t < .25f ? 900 : t < .55f ? 1300 : 700) * a) * .16f * decay(a, 60);
        }
    }
    done = true;
    return 0;
}

// ---------- the radio: two stations that compose as they play ----------
static const char *STATIONS[RADIO_KINDS] = {"Radio off", "Tideline FM", "Rickshaw Disco"};
struct Radio {
    double t;
    int step;
    unsigned seed;
    float bassF, leadF, bt, lt, kt, st, ht, bp, lp[3], chord[3], cp[3];
    LP a, b, c;
    float echo[22050];
    int e;
    Radio()
        : t(0),
          step(0),
          seed(77),
          bassF(60),
          leadF(300),
          bt(9),
          lt(9),
          kt(9),
          st(9),
          ht(9),
          bp(0),
          lp(),
          chord(),
          cp(),
          echo(),
          e(0) {}
    int rnd(int n) {
        seed = seed * 1103515245u + 12345u;
        return (int)((seed >> 16) % n);
    }
    float run(int kind) {
        float bpm = kind == 1 ? 84.f : 118.f, len = 60 / bpm / 4, dt = 1.f / SR;
        t += dt;
        if (t >= len) {
            t -= len;
            int q = step % 16, bar = step / 16;
            step++;
            static const int ROOT[2][8] = {{50, 50, 57, 55, 47, 47, 52, 57}, {45, 45, 48, 48, 43, 43, 50, 52}};
            static const int SC[2][7] = {{0, 2, 3, 5, 7, 9, 10}, {0, 2, 3, 5, 7, 8, 11}};
            int root = ROOT[kind - 1][bar % 8];
            if (q == 0) {
                static const int CH[3] = {0, 7, 14};
                for (int i = 0; i < 3; i++) chord[i] = midi((float)root + CH[i] + (i == 2 && kind == 1 ? 1 : 0));
            }
            if (kind == 1) {
                if (q == 0 || q == 7 || q == 10) kt = 0;
                if (q == 4 || q == 12) st = 0;
                if (q % 2 == 0) ht = 0;
                if (q == 0 || q == 6 || q == 11) {
                    bt = 0;
                    bassF = midi(root - 12.f + (q == 11 ? 7 : 0));
                }
                if (rnd(100) < (q % 4 == 0 ? 42 : 14)) {
                    lt = 0;
                    leadF = midi(62.f + SC[0][rnd(7)] + 12 * rnd(2));
                }
            } else {
                if (q % 4 == 0) kt = 0;
                if (q == 4 || q == 12 || (q == 15 && bar % 2)) st = 0;
                if (q % 4 == 2 || rnd(5) == 0) ht = 0;
                if (q % 2 == 0) {
                    bt = 0;
                    bassF = midi(root - 12.f + (q % 4 == 2 ? 12 : 0));
                }
                if (rnd(100) < (q % 2 == 0 ? 60 : 24)) {
                    lt = 0;
                    leadF = midi(69.f + SC[1][rnd(7)]);
                }
            }
        }
        kt += dt;
        st += dt;
        ht += dt;
        bt += dt;
        lt += dt;
        float o = sn(48 * kt + 5 * (1 - decay(kt, 38))) * decay(kt, 9) * .8f;
        float n = noise();
        o += (n * .5f + sn(190 * st) * .4f) * decay(st, kind == 1 ? 15 : 20) * .55f;
        o += (n - c.run(n, 6500)) * decay(ht, 55) * .35f;
        bp += bassF * dt;
        o += a.run(saw(bp), 300 + 1300 * decay(bt, 9)) * decay(bt, 3.2f) * .55f;
        float pad = 0;
        for (int i = 0; i < 3; i++) {
            cp[i] += chord[i] * dt;
            pad += tri(cp[i]) + .5f * tri(cp[i] * 1.006f);
        }
        o += b.run(pad, kind == 1 ? 900 : 1500) * (kind == 1 ? .10f : .06f) *
             (kind == 1 ? 1 : .4f + .6f * (float)(t / len));
        lp[0] += leadF * dt * (1 + .004f * sn(5.5f * lt));
        float ld =
            (kind == 1 ? sn(lp[0] + .9f * sn(lp[0] * 2) * decay(lt, 5) / 6) : tri(lp[0]) * .5f + saw(lp[0]) * .25f) *
            decay(lt, kind == 1 ? 2.6f : 6) * .26f;
        float d = echo[e];
        echo[e] = ld + d * .42f;
        e = (e + 1) % (int)(len * 3 * SR < 22050 ? len * 3 * SR : 22050);
        return (o + ld + d * .5f) * .55f;
    }
};
static Radio *radio;

// ---------- mixer ----------
static LP lEng, lSkid, lTraf, lRain, lSea, lWind, lJet, lRadio;
static float pEng, pSub, pIdle, pSir, pSirL, pJet, seaT, masterGain;
void soundRender(short *out, int frames) {
    while (rTail != rHead) {
        Req r = ring[rTail % 64];
        rTail = rTail + 1;
        int k = 0;
        for (int i = 0; i < 24; i++) {
            if (voices[i].s < 0) {
                k = i;
                break;
            }
            if (voices[i].t > voices[k].t) k = i;
        }
        Voice v = {r.s, 0, r.vol, r.pan};
        voices[k] = v;
    }
    for (int i = 0; i < frames; i++) {
        const float g = .0006f;
        float *a = &cur.rpm, *b = &goal.rpm;
        for (int k = 0; k < 11; k++) a[k] += (b[k] - a[k]) * g;
        cur.driving = goal.driving;
        cur.engine = goal.engine;
        masterGain += ((muted ? 0.f : goal.paused ? .12f : 1.f) - masterGain) * .0008f;
        float L = 0, R = 0;
        if (cur.rpm > .01f) {  // engine: firing pulses through a throttle-dependent filter
            static const float BASE[C_TYPES] = {34, 29, 40, 24, 26, 29, 33, 31, 25, 32, 36, 30, 35, 36, 31, 46, 0, 17, 52, 60};
            float hz = BASE[cur.engine] * (1 + cur.rpm * 3.6f);
            pEng += hz / SR;
            pSub += hz * .5f / SR;
            pIdle += hz * 1.503f / SR;
            if (pEng > 1000) pEng -= 1000;
            if (pSub > 1000) pSub -= 1000;
            if (pIdle > 1000) pIdle -= 1000;
            float x = saw(pEng) * .5f + saw(pSub) * .5f + tri(pIdle) * .25f + noise() * .10f * cur.throttle;
            x = lEng.run(std::tanh(x * (1.1f + cur.throttle)), 260 + 1500 * cur.rpm * (.35f + .65f * cur.throttle));
            float v = (.13f + .16f * cur.throttle + .05f * cur.rpm) * std::min(1.f, cur.rpm * 12);
            L += x * v;
            R += x * v;
        }
        float n = noise();
        if (cur.skid > .01f) {
            float s = lSkid.run(n, 2600);
            s = (s * .5f + sn(pEng * 9.7f) * .06f + saw(i * .023f + pSub * 11) * .05f) * cur.skid * .5f;
            L += s;
            R += s;
        }
        float w = lWind.run(n, 300 + cur.speed * 16) * cur.speed * .009f;
        L += w;
        R += w;
        if (cur.jet > .004f) {  // the roar of a jet, and the whine of its fans
            float s = lJet.run(noise(), 260 + 900 * cur.jet) * cur.jet * 1.5f + (sn(pJet) * .5f + sn(pJet * 1.51f) * .3f) * cur.jet * .035f;
            pJet += (900 + 900 * cur.jet) / SR;
            if (pJet > 1000) pJet -= 1000;
            L += s * (1 - .6f * std::max(0.f, cur.jetPan));
            R += s * (1 + .6f * std::min(0.f, cur.jetPan));
        }
        float tr = lTraf.run(noise(), 170) * (.10f + .45f * cur.traffic);
        L += tr;
        R += tr * .85f;
        if (cur.siren > .005f) {
            pSirL += .55f / SR;
            if (pSirL > 1) pSirL -= 1;
            pSir += (610 + 330 * (.5f - .5f * std::cos(pSirL * 2 * PI))) / SR;
            if (pSir > 1000) pSir -= 1000;
            float s = (tri(pSir) * .7f + sn(pSir * 2) * .2f) * cur.siren * .17f;
            L += s;
            R += s * .9f;
        }
        if (cur.rain > .01f) {
            float s = (n - lRain.run(n, 900)) * cur.rain * .11f;
            L += s;
            R += (noise() * .5f + s * 4) * .2f * cur.rain;
        }
        seaT += .11f / SR;
        if (seaT > 1) seaT -= 1;
        if (cur.sea > .01f) {
            float s = lSea.run(noise(), 420) * cur.sea * (.35f + .65f * (.5f - .5f * std::cos(seaT * 2 * PI))) * 1.3f;
            L += s;
            R += s;
        }
        if (cur.night > .3f && cur.traffic < .5f) {
            static float ct = 0;
            ct += 1.f / SR;
            if (ct > 1.4f) ct = 0;
            float s = ct < .35f ? sn(4100 * ct) * (sn(27 * ct) > 0) * .010f * cur.night : 0;
            L += s * .4f;
            R += s;
        }
        if (radio && station && cur.driving) {
            float m = radio->run(station) * .42f;
            L += m;
            R += m;
        }
        for (int k = 0; k < 24; k++)
            if (voices[k].s >= 0) {
                bool done;
                float s = voiceSample(voices[k], done) * voices[k].vol * .6f;
                voices[k].t += 1.f / SR;
                L += s * std::min(1.f, 1 - voices[k].pan);
                R += s * std::min(1.f, 1 + voices[k].pan);
                if (done) voices[k].s = -1;
            }
        out[i * 2] = (short)(std::tanh(L * masterGain) * 30000);
        out[i * 2 + 1] = (short)(std::tanh(R * masterGain) * 30000);
    }
}
void soundScene(const SoundScene &s) {
    goal = s;
}
void soundPlay(Sfx s, float vol, float pan) {
    if (rHead - rTail >= 60) return;
    Req r = {s, clampf(vol, 0, 1.5f), clampf(pan, -.8f, .8f)};
    ring[rHead % 64] = r;
    rHead = rHead + 1;
}
void soundMute(bool m) {
    muted = m;
}
bool soundMuted() {
    return muted;
}
int radioNext(int by) {
    station = (station + by + RADIO_KINDS) % RADIO_KINDS;
    return station;
}
void radioSet(int k) { station = k; }
int radioNow() { return station; }
const char *radioName(int k) { return STATIONS[k]; }
const char *radioName() {
    return STATIONS[station];
}

// ---------- output device ----------
static const int CHUNK = 1024;
static void prepare() {
    for (int i = 0; i < 24; i++) voices[i].s = -1;
    if (!radio) radio = new Radio;
}
#ifdef _WIN32
static HWAVEOUT dev;
static HANDLE thr, evt;
static WAVEHDR hdr[4];
static short buf[4][CHUNK * 2];
static DWORD WINAPI audioThread(LPVOID) {
    while (running) {
        for (int i = 0; i < 4; i++)
            if (hdr[i].dwFlags & WHDR_DONE) {
                hdr[i].dwFlags &= ~WHDR_DONE;
                soundRender(buf[i], CHUNK);
                waveOutWrite(dev, &hdr[i], sizeof(WAVEHDR));
            }
        WaitForSingleObject(evt, 50);
    }
    return 0;
}
bool soundInit() {
    prepare();
    WAVEFORMATEX f;
    std::memset(&f, 0, sizeof f);
    f.wFormatTag = WAVE_FORMAT_PCM;
    f.nChannels = 2;
    f.nSamplesPerSec = SR;
    f.wBitsPerSample = 16;
    f.nBlockAlign = 4;
    f.nAvgBytesPerSec = SR * 4;
    evt = CreateEvent(0, FALSE, FALSE, 0);
    if (waveOutOpen(&dev, WAVE_MAPPER, &f, (DWORD_PTR)evt, 0, CALLBACK_EVENT) != MMSYSERR_NOERROR) return false;
    for (int i = 0; i < 4; i++) {
        std::memset(&hdr[i], 0, sizeof(WAVEHDR));
        hdr[i].lpData = (LPSTR)buf[i];
        hdr[i].dwBufferLength = sizeof buf[i];
        waveOutPrepareHeader(dev, &hdr[i], sizeof(WAVEHDR));
        hdr[i].dwFlags |= WHDR_DONE;
    }
    running = true;
    thr = CreateThread(0, 0, audioThread, 0, 0, 0);
    SetThreadPriority(thr, THREAD_PRIORITY_HIGHEST);
    return true;
}
void soundClose() {
    if (!running) return;
    running = false;
    SetEvent(evt);
    WaitForSingleObject(thr, 500);
    waveOutReset(dev);
    waveOutClose(dev);
}
#else
typedef int (*OpenFn)(void **, const char *, int, int);
typedef int (*ParFn)(void *, int, int, unsigned, unsigned, int, unsigned);
typedef long (*WriteFn)(void *, const void *, unsigned long);
typedef int (*RecFn)(void *, int, int);
static void *pcm;
static WriteFn wr;
static RecFn rec;
static pthread_t th;
static void *audioThread(void *) {
    static short b[CHUNK * 2];
    while (running) {
        soundRender(b, CHUNK);
        long n = wr(pcm, b, CHUNK);
        if (n < 0) rec(pcm, (int)n, 1);
    }
    return 0;
}
bool soundInit() {  // ALSA, loaded at run time so nothing extra has to be linked
    prepare();
    void *so = dlopen("libasound.so.2", RTLD_NOW);
    if (!so) return false;
    OpenFn op = (OpenFn)dlsym(so, "snd_pcm_open");
    ParFn par = (ParFn)dlsym(so, "snd_pcm_set_params");
    wr = (WriteFn)dlsym(so, "snd_pcm_writei");
    rec = (RecFn)dlsym(so, "snd_pcm_recover");
    if (!op || !par || !wr || !rec || op(&pcm, "default", 0, 0) < 0 || par(pcm, 2, 3, 2, SR, 1, 60000) < 0)
        return false;
    running = true;
    return pthread_create(&th, 0, audioThread, 0) == 0;
}
void soundClose() {
    if (running) {
        running = false;
        pthread_join(th, 0);
    }
}
#endif
