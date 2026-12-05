#include "audio.h"
#include <SDL3/SDL.h>
#include <SDL3_mixer/SDL_mixer.h>
#include <algorithm>
#include <atomic>
#include <random>
#include <thread>
#include <vector>

namespace audio {
namespace {
MIX_Mixer* g_mixer = nullptr;
MIX_Track* g_track = nullptr;
MIX_Audio* g_current = nullptr;
std::vector<std::string> g_order; // gemischte Reihenfolge (volle Pfade)
int g_index = -1;
std::string g_name;
float g_volume = 0.5f;
bool g_started = false; // es wurde schon einmal ein Stueck gestartet

// Das Oeffnen einer MP3 kann einige zehn Millisekunden dauern -> im Hintergrund laden,
// damit beim Titelwechsel kein Bild ausfaellt.
struct Load {
    std::thread th;
    std::atomic<bool> done{false};
    MIX_Audio* audio = nullptr;
    int serial = 0;
};
Load* g_load = nullptr;
int g_serial = 0;

std::string baseName(const std::string& path) {
    size_t slash = path.find_last_of("/\\");
    std::string n = slash == std::string::npos ? path : path.substr(slash + 1);
    size_t dot = n.find_last_of('.');
    if (dot != std::string::npos) n = n.substr(0, dot);
    return n;
}

void finishLoad(bool start) {
    if (!g_load) return;
    g_load->th.join();
    MIX_Audio* a = g_load->audio;
    bool current = g_load->serial == g_serial;
    delete g_load;
    g_load = nullptr;
    if (!a) return;
    if (!start || !current) {
        MIX_DestroyAudio(a);
        return;
    }
    MIX_StopTrack(g_track, 0);
    MIX_SetTrackAudio(g_track, a);
    if (g_current) MIX_DestroyAudio(g_current);
    g_current = a;
    MIX_SetTrackGain(g_track, g_volume);
    MIX_PlayTrack(g_track, 0);
    g_started = true;
}

void play(int index) {
    if (!g_mixer || g_order.empty()) return;
    const int n = (int)g_order.size();
    g_index = ((index % n) + n) % n;
    g_name = baseName(g_order[g_index]);
    g_serial++;
    if (g_load) {
        // ein noch laufender Ladevorgang gehoert zu einem ueberholten Titel
        g_load->th.join();
        if (g_load->audio) MIX_DestroyAudio(g_load->audio);
        delete g_load;
        g_load = nullptr;
    }
    g_load = new Load();
    g_load->serial = g_serial;
    std::string path = g_order[g_index];
    Load* l = g_load;
    MIX_Mixer* mixer = g_mixer;
    l->th = std::thread([l, mixer, path]() {
        l->audio = MIX_LoadAudio(mixer, path.c_str(), false);
        if (!l->audio) SDL_Log("Musik konnte nicht geladen werden: %s (%s)", path.c_str(), SDL_GetError());
        l->done.store(true);
    });
}
} // namespace

bool init(const std::string& dir, unsigned seed) {
    if (!MIX_Init()) {
        SDL_Log("MIX_Init fehlgeschlagen: %s", SDL_GetError());
        return false;
    }
    g_mixer = MIX_CreateMixerDevice(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, nullptr);
    if (!g_mixer) {
        SDL_Log("Kein Audiogeraet - Spiel laeuft stumm (%s)", SDL_GetError());
        return false;
    }
    g_track = MIX_CreateTrack(g_mixer);
    if (!g_track) return false;

    int count = 0;
    char** files = SDL_GlobDirectory(dir.c_str(), "*.mp3", SDL_GLOB_CASEINSENSITIVE, &count);
    if (files) {
        for (int i = 0; i < count; i++) g_order.push_back(dir + files[i]);
        SDL_free(files);
    }
    std::sort(g_order.begin(), g_order.end());
    std::mt19937 eng(seed);
    std::shuffle(g_order.begin(), g_order.end(), eng);
    if (!g_order.empty()) play(0);
    return true;
}

void shutdown() {
    if (g_load) {
        g_load->th.join();
        if (g_load->audio) MIX_DestroyAudio(g_load->audio);
        delete g_load;
        g_load = nullptr;
    }
    if (g_mixer) MIX_DestroyMixer(g_mixer); // gibt Track und Audio mit frei
    g_mixer = nullptr;
    g_track = nullptr;
    g_current = nullptr;
    MIX_Quit();
}

void update() {
    if (!g_mixer) return;
    if (g_load) {
        if (g_load->done.load()) finishLoad(true);
        return;
    }
    if (g_started && !g_order.empty() && !MIX_TrackPlaying(g_track)) play(g_index + 1);
}

void next() { play(g_index + 1); }
void prev() { play(g_index - 1); }

void setVolume(float v) {
    g_volume = std::clamp(v, 0.0f, 1.0f);
    if (g_track) MIX_SetTrackGain(g_track, g_volume);
}

const std::string& trackName() { return g_name; }

} // namespace audio
