// Musik-Playlist (gestreamte MP3s aus assets/soundtrack) ueber SDL3_mixer.
// Ohne Audiogeraet laeuft das Spiel stumm weiter.
#pragma once
#include <string>

namespace audio {
bool init(const std::string& soundtrackDir, unsigned seed);
void shutdown();
void update(); // einmal pro Frame: naechstes Stueck starten, wenn das aktuelle zu Ende ist
void next();
void prev();
void setVolume(float v); // 0..1
const std::string& trackName();
} // namespace audio
