# Native Linux host for Burner Edition

The Linux game is an x86-64 ELF built from the same 128 translated Xbox partitions and title hooks as the Windows 0.5.3 baseline. Its platform layer uses SDL3, Vulkan, glslang, Linux files and sockets, OpenSSL and libcurl. The installer uses Python 3. AppRun, setup and the game all run on Linux without Wine or Proton.

For player instructions see [the package README](launcher/README.md). For release conventions see [RecompLauncher’s developer guide](https://github.com/elripalda/RecompLauncher/blob/main/docs/DEVELOPERS.md#releases-that-install-cleanly). The Windows package retains its own setup manifest. The native packager derives a separate manifest with Linux commands from the shared choices. Use the AppImage as the Linux download. Keep the tarball as a fallback. Existing Proton installs and Windows downloads stay separate.

## Inputs

Build on x86-64 Linux with SSE4.1. The test environment used Ubuntu 22.04, Clang 22, LLD, Ninja, CMake 3.22+, Python 3.10 and pkg-config. Install development headers for Vulkan, zlib, libpng, OpenSSL 3, libcurl, Cairo and SDL3's X11, Wayland and audio backends. Install binutils and squashfs-tools for packaging. Use a Linux filesystem for the build directory.

This is a host build from a prepared project. It needs the existing private translation in `build/xbe-full-integration-20261014`, including `assets/Default.xbe`, `generated/game`, the common and compatibility sources, and `integration-status.json`. The Windows translation is based on XboxXBERecomp `c1f7d60c8728c6151bcfbb1d05e397eaf0618dc7`. The unchanged SDK notices in `build/upstream-review-xboxxbe-20261014` are needed for packaging. A player disc alone does not regenerate this developer tree. Keep game files, profiles and the translation out of source archives.

Prepare the following sources under `$deps`. The build performs no network fetches. CMake also accepts `-DXBE_LINUX=...`, `-DSDL_SOURCE=...`, `-DTOML_SOURCE=...` and `-DTITLE=...` for existing checkouts.

| Folder | Repository | Revision |
| --- | --- | --- |
| XboxXBERecomp | [digitalpigskin/XboxXBERecomp](https://github.com/digitalpigskin/XboxXBERecomp/tree/9b77d24ce19b9330f73f33dd2c89f48d7f465244) | `9b77d24ce19b9330f73f33dd2c89f48d7f465244` |
| SDL | libsdl-org/SDL | `fa2c02bb6e21974a89ea9824bc53c9932abe5f9c` |
| tomlplusplus | marzer/tomlplusplus | `30172438cee64926dc41fdd9c11fb3ba5b2ba9de` |
| imgui | ocornut/imgui | `f5befd2d29e66809cd1110a152e375a7f1981f06` |
| glslang | KhronosGroup/glslang | `168d452a4f460d24b588fed08477a81c44ee27a1` |
| stb | nothings/stb | `21866938dc8288aec83f31bb02e655a0d3847cd7` |

## Build and verify

Run from the project root. For the optional Roll Call Vulkan and PCM test, add `-DUC_ROLL_CALL_TEST_ROOT=/path/to/xbe-runtime` at configure time. That directory must contain the privately imported `roll-call` content.

```sh
b="$HOME/urbanchaos-native/build"
deps="$HOME/urbanchaos-native/deps"
cmake -S linux -B "$b" -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_C_COMPILER=clang-22 -DCMAKE_CXX_COMPILER=clang++-22 \
  -DDEPS="$deps" -DBUILD_TESTING=ON
cmake --build "$b" --parallel 6
ctest --test-dir "$b" --output-on-failure
```

CMake stages host adaptations under `$b/platform`. Leave the shared Windows tree untouched. The paired input test checks normalized hashes for the translation and Linux runtime. Review changed title patches and rerun the Windows tests before updating those pins. For a new SDK revision, check guest surface ownership, visibility queries, compressed mip extents, presentation scaling and input dispatch in addition to the offline tests.

## Package and test the update

Supply `$deps/runtime-x86_64` and `$deps/appimage-license.txt` from [AppImage/type2-runtime](https://github.com/AppImage/type2-runtime) revision `fedfad51acc2860b2916a1eef32ba4a500ff31ef`. The packager checks both SHA-256 values, strips the game, inspects ELF dependencies and checks each file in both unpacked formats. Choose a new destination each time.

```sh
python3 -B linux/launcher/package_native.py --build "$b" \
  --output "$HOME/urbanchaos-native/candidate"
```

Run the unpacked AppRun from a different working directory with `RECOMPLAUNCHER=1` and a fresh absolute `RECOMPLAUNCHER_DATA`. Prepare with an original ISO or extracted folder. Play, create a disposable profile, quit, replace only the application folder, then replay with the same data path and source disconnected. Verify saved settings, the profile and the native game process. Do not share account partitions or put installation-specific identity in cloud saves.

For graphics acceptance, check 16:9 and 16:10, HD toggles, campaign load through Hope Street, movement, shooting, menus, split screen and both optional previews. Inspect the Vulkan validation output and check audio independently. Test on physical SteamOS hardware before claiming Steam Deck performance or controller acceptance. Live online multiplayer needs independent signed-in peers.
