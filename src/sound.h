// Every sound is synthesized while the game runs. There are no audio files.
#pragma once
enum Sfx { S_ZAP, S_CRASH, S_DOOR, S_STEP, S_CASH, S_HORN, S_THUD, S_UI, S_SPLASH, S_WIN, S_LOSE_JINGLE, S_SHOT, S_SMG, S_BOOM, S_RIFLE, S_CLICK, S_RELOAD, S_COUNT };
struct SoundScene {  // continuous sounds, refreshed every frame
    bool driving, paused;
    float rpm, throttle, skid, speed, traffic, siren, rain, sea, night;
    float jet, jetPan;  // the closest aeroplane
    int engine;  // vehicle type, changes the engine's voice
};
bool soundInit();
void soundScene(const SoundScene &s);
void soundPlay(Sfx s, float volume = 1, float pan = 0);
void soundMute(bool m);
bool soundMuted();
int radioNext(int by = 1);  // 0 is off
void radioSet(int k);
int radioNow();
const int RADIO_KINDS = 3;
const char *radioName(int k);
const char *radioName();
void soundRender(short *stereo, int frames);  // used by the audio thread and by --wav
void soundClose();
