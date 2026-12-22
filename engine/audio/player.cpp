#include "player.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <optional>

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

std::string storyFile(const Voices& v, const World::Spoken& line, bool& recording) {
  std::string made = findFile({v.made}, "line_" + line.line + ".wav");
  // Whoever has no voice there yet may borrow one: that does not change anybody's voice.
  if (made.empty() && v.cast.find("\"" + line.who + "\"") == std::string::npos) made = findFile(v.folders, "line_" + line.line + ".wav");
  const std::string old = line.recording.empty() ? "" : findFile(v.folders, line.recording + ".wav");
  recording = !old.empty() && (made.empty() || v.recordingsFirst);
  return recording ? old : made;
}

Voices loadVoices(const VoiceScript& script, const std::vector<std::string>& folders, std::string set, float speed) {
  auto has = [&](const std::string& wanted) {
    return std::any_of(script.lines.begin(), script.lines.end(), [&](const auto& l) { return l.set == wanted && !findFile(folders, l.file).empty(); });
  };
  Voices v;
  v.recordingsFirst = set == "1998";
  v.speed = speed;
  // The first folder that has at least half of what we wrote; a voice changing within a level is worse than a line that is only read.
  const auto ours = std::count_if(script.lines.begin(), script.lines.end(), [](const auto& l) { return l.file.starts_with("new_"); });
  for (const std::string& f : folders)
    if (auto n = std::count_if(script.lines.begin(), script.lines.end(), [&](const auto& l) { return l.file.starts_with("new_") && !findFile({f}, l.file).empty(); }); v.made.empty() && n > 0 && n * 2 >= ours) v.made = f;
  if (std::ifstream in(v.made + "/made.json"); in) v.cast.assign(std::istreambuf_iterator<char>(in), {});
  if (set.empty()) {  // new voices if they have been made; the set also names recordings of 1998
    set = v.made.empty() ? "1998" : "new";
  }
  if (!has(set))
    for (const auto& line : script.lines)
      if (has(line.set)) { set = line.set; break; }
  v.set = set;
  v.folders = folders;
  if (std::string file = findFile(folders, "captions.txt"); !file.empty()) {
    std::ifstream in(file);
    v.captions = parseCaptions(in);
  }
  for (const auto& line : script.lines) {
    const bool own = line.file.starts_with("new_");
    std::string file = line.set != set ? "" : own ? findFile({v.made}, line.file) : findFile(folders, line.file);
    if (file.empty()) continue;
    Samples s = loadWav(file);
    if (s.empty()) continue;
    if (own) s = slower(s, 1.12f / speed);
    v.cues.push_back(line.cue);
    v.lines.push_back(std::move(s));
  }
  return v;
}

AudioPlayer::AudioPlayer(SoundBank bank, float volume, Voices voices)
    : mixer_(std::move(bank)), voices_(std::move(voices)), narrator_(voices_.cues) {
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

void AudioPlayer::pause(bool still) {
  if (!stream_) return;
  if (still) SDL_PauseAudioStreamDevice(stream_);
  else SDL_ResumeAudioStreamDevice(stream_);
}

void AudioPlayer::update(World& world) {
  // The newest line of the story takes the place of anything that is still being said.
  std::optional<Samples> story;
  for (const World::Spoken& line : world.spoken) {
    bool recording = false;
    const std::string file = storyFile(voices_, line, recording);
    if (file.empty()) continue;
    if (stream_) {
      story = loadWav(file);
      if (!recording) story = slower(*story, unhurried(line.words, line.who, float(story->size()) / kSourceRate) / voices_.speed);
      if (line.who == "machine") story = metallic(std::move(*story));
    }
    if (auto words = recording ? voices_.captions.find(line.recording) : voices_.captions.end(); words != voices_.captions.end()) {
      const float since = world.messageAt;
      world.say(words->second);
      world.messageAt = since;
    }
    if (story) {
      const float lasts = float(story->size()) / kSourceRate;
      world.messageFor = std::max(world.messageFor, lasts + 0.8f);
      world.talkingUntil = world.time + lasts + 0.45f;  // and a breath
    }
  }
  world.spoken.clear();
  if (!stream_) {
    world.sounds.clear();
    world.cues.clear();
    return;
  }
  SDL_LockAudioStream(stream_);  // keeps feed() out meanwhile
  mixer_.update(world);
  if (world.cutShort) {
    mixer_.speak({});
    narrator_.hush();
  }
  world.cutShort = false;
  if (story && !story->empty()) {
    mixer_.speak(std::move(*story));
    narrator_.hush();
  }
  Uint64 now = SDL_GetTicks();
  int line = narrator_.next(world.cues, last_ ? float(now - last_) / 1000 : 0, mixer_.speaking());
  last_ = now;
  if (line >= 0) mixer_.speak(voices_.lines[size_t(line)]);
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
