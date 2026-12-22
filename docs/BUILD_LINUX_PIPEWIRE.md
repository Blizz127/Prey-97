# Linux PipeWire build

[reconstructed] The verified Linux runtime was built with Homebrew GCC 16.2 and SDL3 3.4.22. The source tree must provide C++20 standard headers and a linkable C++ runtime.

```bash
brew install gcc
cmake -S . -B build/linux-gcc16 -G Ninja \
  -DCMAKE_CXX_COMPILER=g++-16 \
  -DPREY_FETCH_DEPS=OFF \
  -DCMAKE_PREFIX_PATH=/home/linuxbrew/.linuxbrew/Cellar/sdl3/3.4.22
cmake --build build/linux-gcc16 -j2
ctest --test-dir build/linux-gcc16 --output-on-failure
```

With generated WAV files in the ignored `sounds/` directory, launch using the active desktop session.

```bash
XDG_RUNTIME_DIR=/run/user/1000 \
SDL_AUDIODRIVER=pipewire \
build/linux-gcc16/prey_gpu98 --scene=combat_lab --sounds=./sounds --volume=100
```

Verified output is `sound: pipewire, 24 recorded, 0 built in`.
