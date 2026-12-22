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

namespace {
std::string findFile(const std::vector<std::string>& folders, const std::string& name) {
  std::error_code ignored;
  for (const std::string& f : folders)
    if (std::filesystem::path p = std::filesystem::path(f) / name; !f.empty() && std::filesystem::exists(p, ignored)) return p.string();
  return {};
}
}  // namespace

SoundBank loadSounds(const std::string& folder, int& loaded, const VoiceScript& script, const std::vector<std::string>& recordings) {
  SoundBank bank;
  loaded = 0;
  for (int i = 0; i < kSoundCount; ++i) {
    Samples& out = bank[size_t(i)];
    std::string name = kSoundNames[size_t(i)];
    std::string file;
    if (auto r = script.sounds.find(name); r != script.sounds.end()) file = findFile(recordings, r->second);
    if (file.empty() && !folder.empty()) file = findFile({folder}, name + ".wav");
    if (!file.empty()) out = loadWav(file);
    if (!out.empty()) ++loaded;
    else out = synthesize(Sound(i));
  }
  return bank;
}

Voices loadVoices(const VoiceScript& script, const std::vector<std::string>& folders, std::string set) {
  auto has = [&](const std::string& wanted) {
    return std::any_of(script.lines.begin(), script.lines.end(), [&](const auto& l) { return l.set == wanted && !findFile(folders, l.file).empty(); });
  };
  if (!has(set))
    for (const auto& line : script.lines)
      if (has(line.set)) { set = line.set; break; }
  Voices v;
  v.set = set;
  for (const auto& line : script.lines) {
    std::string file = line.set == set ? findFile(folders, line.file) : "";
    if (file.empty()) continue;
    Samples s = loadWav(file);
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
