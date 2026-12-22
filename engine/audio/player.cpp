#include "player.hpp"

#include <algorithm>
#include <filesystem>
#include <iostream>

namespace prey {

Samples loadWav(const std::string& path) {
  Samples out;
  SDL_AudioSpec from{}, to{SDL_AUDIO_F32, 1, kSourceRate};
  Uint8 *raw = nullptr, *converted = nullptr;
  Uint32 size = 0;
  int bytes = 0;
  if (SDL_LoadWAV(path.c_str(), &from, &raw, &size) &&
      SDL_ConvertAudioSamples(&from, raw, int(size), &to, &converted, &bytes) && bytes >= 4) {
    const float* f = reinterpret_cast<const float*>(converted);
    out.assign(f, f + size_t(bytes) / sizeof(float));
  } else {
    std::cerr << "warning: cannot use " << path << ": " << SDL_GetError() << "\n";
  }
  SDL_free(raw);
  SDL_free(converted);
  return out;
}

SoundBank loadSounds(const std::string& folder, int& loaded, const VoiceScript& script, const std::string& recordings) {
  namespace fs = std::filesystem;
  SoundBank bank;
  loaded = 0;
  for (int i = 0; i < kSoundCount; ++i) {
    Samples& out = bank[size_t(i)];
    std::string name = kSoundNames[size_t(i)];
    std::error_code ignored;
    fs::path file = fs::path(folder) / (name + ".wav");
    if (folder.empty() || !fs::exists(file, ignored)) {
      auto r = script.sounds.find(name);
      file = r == script.sounds.end() || recordings.empty() ? fs::path() : fs::path(recordings) / r->second;
    }
    if (!file.empty() && fs::exists(file, ignored)) out = loadWav(file.string());
    if (!out.empty()) ++loaded;
    else out = synthesize(Sound(i));
  }
  return bank;
}

Voices loadVoices(const VoiceScript& script, const std::string& recordings) {
  Voices v;
  if (recordings.empty()) return v;
  std::error_code ignored;
  for (const auto& line : script.lines) {
    std::filesystem::path file = std::filesystem::path(recordings) / line.file;
    if (!std::filesystem::exists(file, ignored)) continue;
    Samples s = loadWav(file.string());
    if (s.empty()) continue;
    v.cues.push_back(line.cue);
    v.lines.push_back(std::move(s));
  }
  return v;
}

AudioPlayer::AudioPlayer(SoundBank bank, float volume, Voices voices)
    : mixer_(std::move(bank)), lines_(std::move(voices.lines)), narrator_(std::move(voices.cues)) {
  mixer_.volume = volume;
  if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) return;
  SDL_AudioSpec spec{SDL_AUDIO_F32, 2, kOutputRate};
  stream_ = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, feed, this);
  if (stream_) SDL_ResumeAudioStreamDevice(stream_);
}

AudioPlayer::~AudioPlayer() {
  if (stream_) SDL_DestroyAudioStream(stream_);
  SDL_QuitSubSystem(SDL_INIT_AUDIO);
}

void AudioPlayer::update(World& world) {
  if (!stream_) {
    world.sounds.clear();
    world.cues.clear();
    return;
  }
  SDL_LockAudioStream(stream_);  // keeps feed() out meanwhile
  mixer_.update(world);
  Uint64 now = SDL_GetTicks();
  int line = narrator_.next(world.cues, last_ ? float(now - last_) / 1000 : 0, mixer_.speaking());
  last_ = now;
  if (line >= 0) mixer_.speak(lines_[size_t(line)]);
  SDL_UnlockAudioStream(stream_);
  world.cues.clear();
}

void AudioPlayer::feed(void* self, SDL_AudioStream* stream, int needed, int) {
  float block[512 * 2];
  for (int frames = needed / int(2 * sizeof(float)); frames > 0;) {
    int n = std::min(frames, 512);
    static_cast<AudioPlayer*>(self)->mixer_.mix(block, n);
    SDL_PutAudioStreamData(stream, block, n * int(2 * sizeof(float)));
    frames -= n;
  }
}

}  // namespace prey
