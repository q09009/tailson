# Building TailSON

## Version numbers

TailSON uses its own `MAJOR.MINOR.PATCH` version (unrelated to the SonoBus base version). Bump it for every build you hand out, so Android and app stores see an update:

```
python scripts/set_version.py 0.4.1      # set everywhere
python scripts/set_version.py --check    # show current values
```

The script edits the root `CMakeLists.txt`, `mobile/SonoBusMobile.jucer`, the Android manifest and `app/CMakeLists.txt`, and `mobile/JuceLibraryCode/*.h`. Android `versionCode` = major×10000 + minor×100 + patch (0.4.1 → 401), so it always increases; it must stay above 86 (the SonoBus value used before 0.4.0). Add a matching `CHANGELOG.md` entry.

Windows: JUCE does not rewrite `build\SonoBus_artefacts\JuceLibraryCode\SonoBus_resources.rc` on a version change, so the exe keeps the old file version. Delete that file and run `cmake build` before building.

## Windows (x64)

Requirements: Visual Studio 2022 or 2026 (Desktop C++ workload), CMake ≥ 3.22, Windows SDK 10.0.19041+.
Verified with: VS 2026 Community (MSVC 14.51), CMake 4.2, Windows SDK 10.0.26100.

```powershell
cmake -G "Visual Studio 18 2026" -A x64 -B build
```
```powershell
cmake --build build --config Release --target SonoBus_Standalone --parallel
```
```powershell
cmake --build build --config Release --target TailSONTests --parallel
```

Output: `build\SonoBus_artefacts\Release\Standalone\TailSON.exe` (CMake target names stay `SonoBus_*` to ease upstream merges), tests: `build\TailSONTests_artefacts\Release\TailSONTests.exe`.

ASIO: optional. Put the Steinberg ASIO SDK at `..\asiosdk` (next to this repo) to enable it; otherwise WASAPI only. TailSON needs only WASAPI.

Note: `cmake --build ... -- /m` fails with VS 2026 ("MSB1008"); use `--parallel`.

## Linux (x86_64, Debian/Ubuntu)

```sh
sudo apt-get install build-essential cmake pkg-config libasound2-dev libjack-jackd2-dev libopus-dev \
  libx11-dev libxext-dev libxinerama-dev libxrandr-dev libxcursor-dev libfreetype-dev libcurl4-openssl-dev
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --target SonoBus_Standalone TailSONTests -j"$(nproc)"
./build/TailSONTests_artefacts/Release/TailSONTests            # unit tests
./build/TailSONTests_artefacts/Release/TailSONTests --capture-smoke   # play something first
./build/SonoBus_artefacts/Release/Standalone/tailson
```

System audio capture needs PulseAudio or PipeWire with `pipewire-pulse` at run time (`libpulse0`, installed on desktop distros). No libpulse headers are needed to build. Install Tailscale (`/usr/bin/tailscale`) for the device list.

CI: `.github/workflows/linux.yml` builds on Ubuntu 24.04, runs the unit tests and a capture test against a headless PulseAudio null sink playing a 440 Hz tone, and uploads the `tailson` binary as an artifact.

## Android

Requirements: Android SDK (platform 35), NDK **27.0.12077973**, SDK CMake 3.22.1, JDK 17–21. Gradle 8.14.3 / AGP 8.13 (wrapper).

1. Create `mobile/Builds/Android/local.properties` (not committed):
   ```
   sdk.dir=C\:/Users/<you>/AppData/Local/Android/Sdk
   ```
2. Copy launcher icons (once):
   ```bash
   cd mobile/Builds/Android && bash fixup.sh
   ```
3. Build:
   ```powershell
   cd mobile\Builds\Android; .\gradlew.bat assembleDebug
   ```
   Debug APK: `app/build/outputs/apk/debug_/debug/app-debug_-debug.apk` (arm64-v8a + x86_64, debug-signed).
   Release: `.\gradlew.bat assembleRelease` → unsigned APK; to sign pass
   `-Ptailsoncale_keystore=<path> -Ptailsoncale_keystore_password=... -Ptailsoncale_key=<alias> -Ptailsoncale_key_password=...`
   (never commit keystores or passwords).

### Publishing a GitHub Release

Merging to main runs the Linux workflow. To publish, push a version tag such as `v0.8.2` on the intended commit after merging. The tag must match both the CMake project version and Android versionName. Add a matching `## [0.8.2]` section to `CHANGELOG.md` before tagging so the release includes notes.

The Release workflow publishes the Windows ZIP, Linux tarball, Android APK and `SHA256SUMS.txt` after all three builds pass. The release body links each package and includes a collapsible SHA-256 list generated from the same files as the manifest. To test packaging without publishing, run Release manually on a **branch**. A manual run on a matching tag can also publish. Pull requests that change the release workflow build artifacts without publishing.

### Release CI signing

`.github/workflows/release.yml` signs the APK with the same keystore you use for local / home-server builds, so CI releases install as updates over existing installs. Add four repository secrets (Settings → Secrets and variables → Actions), on a machine that has the keystore:

```bash
base64 -w0 /path/to/release.jks | gh secret set ANDROID_KEYSTORE_BASE64 -R q09009/tailson
gh secret set ANDROID_KEYSTORE_PASSWORD -R q09009/tailson   # prompts, not echoed
gh secret set ANDROID_KEY_ALIAS -R q09009/tailson
gh secret set ANDROID_KEY_PASSWORD -R q09009/tailson
```

Check the alias with `keytool -list -keystore /path/to/release.jks`. JKS and PKCS12 keystores both work. Without the secrets CI publishes a debug-signed APK with a throwaway key (cannot update an existing install).

Application id: `io.github.q09009.tailsoncale` — installs next to upstream SonoBus. Java package/JNI names stay `com.sonosaurus.sonobus` to keep the upstream merge small.

The Android build files are generated by Projucer from `mobile/SonoBusMobile.jucer`, then edited (Gradle/AGP/NDK versions, signing, androidx removal). If you regenerate with Projucer, re-apply `mobile/Builds/Android/app/build.gradle` changes from git history.
