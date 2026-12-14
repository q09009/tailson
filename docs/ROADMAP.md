# Roadmap

Status legend: ✅ done · 🟡 partial · ⬜ not started

## Phase 0 — Analysis
* ✅ Upstream analysed (`docs/UPSTREAM_ANALYSIS.md`), base 1.7.2 / `35f1062d`
* ✅ Original builds on Windows (ASIO made optional)
* ✅ Android build modernised (Gradle 8.14, AGP 8.13, NDK 27, no androidx)

## Phase 1 — MVP
* ✅ Windows system audio capture (WASAPI process loopback, feedback-safe)
* ✅ Windows → Android transfer — verified by the user on a real phone (no artifacts; first ~700 ms, later lowered — see below)
* ✅ Direct connect by Tailscale IP / MagicDNS name, fixed port 11000
* ✅ Android Bluetooth output — via OS default routing; verified with Galaxy Buds
* ✅ PCM 16-bit default, Opus selectable
* ✅ 250 ms default jitter buffer, adaptive (grows on dropouts, shrinks back), Delay presets 250/150/80 ms
* ✅ Device approval (allow-list + pending)
* ✅ Basic UI: simple main screen with per-device volume/mute, master volume, sharing toggle
* ✅ Latency: ~700 ms analysed — capture queue fixed (−85 ms), buffer no longer only grows, Delay presets added; the user confirmed on real hardware that latency is much lower (no new number measured)

## Phase 2 — Multi-device
* 🟡 multiple senders + mixing (SonoBus engine mixes per-peer streams with per-device volume/mute; manual procedure in `docs/TESTING.md`; not tested with 2+ real senders)
* 🟡 auto-reconnect to connected devices after sleep / app restart / network outage (implemented, unit-tested; in daily use by the user, sleep/resume not explicitly tested)
* ✅ Windows tray icon, close to tray, start with Windows (`--tray`), single instance (smoke-tested on Windows; real logon autostart not tested)
* ✅ Android: system audio capture (MediaProjection + AudioPlaybackCapture, Android 10+) — verified on a real phone; apps that block capture stay silent (the official YouTube app is allowed; Minecraft is silent for a reason not yet found)
* ✅ product/binary renamed to TailSONcale, own icon, upstream auto-updater disabled (0.4.0)
* ✅ renamed to **TailSON** (0.7.0): `TailSON.exe`, Linux `tailson`, Android label; Windows settings moved to `%APPDATA%\TailSON` (copied once from the old `SonoBus` folder). Android application id unchanged so updates install over the old app

## Phase 3 — Automation
* ⬜ playback detection → send only when audio is present (capture already reports silence)
* ✅ device discovery: tailnet devices from `tailscale status` (Windows/Linux) + presence answers show which ones run TailSON
* ✅ discovery on Android (0.6.1): devices pass along the TailSON devices they hear from and remember the ones that answered. Verified with two phones finding each other through the PC, and again with the PC off (remembered)
* 🟡 same-Wi-Fi discovery on Android (0.7.2): NSD / mDNS announces the Tailscale address, so phones that never met find each other without a PC. Not tested on phones yet
* 🟡 headphone / Bluetooth output detection, polled every 2 s (Windows: default playback device via MMDevice API; Android: `AudioManager.getDevices`). Linux: not yet. Not tested with real earbuds yet
* 🟡 automatic output switching: connecting headphones makes that device the output, disconnecting them gives it back (0.6.0, setting on by default). Not tested with real earbuds yet
* 🟡 Windows: follows the default playback device while TailSON plays to the default (e.g. earbuds connected to the PC)
* 🟡 single output device on the tailnet + one-button Join that follows the output (presence protocol)
* ⬜ priorities between several headphones / fallback output chosen by the user
* ⬜ several outputs at once (multi-room). Not true surround: devices are not sample-synchronised

## Phase 4 — Optimization
* ⬜ silence suppression on the wire, battery tuning, adaptive buffer improvements, 8 h soak tests

## Phase 5 — Cross-platform
* ✅ Linux sender: PulseAudio/PipeWire monitor capture, CI build + capture test on Ubuntu 24.04; used on a real KDE / PipeWire desktop (0.7.2 fixes: CJK font, PipeWire stutter, desktop scale)
* ⬜ macOS (ScreenCaptureKit audio, 13+), iOS receive-only, Linux packaging (AppImage/.deb)

## UI redesign (cross-phase)
* ✅ role-based main screen — this-device card (output toggle / Join), tailnet device list with roles, volume/mute for joined devices, one-time approval popup, Settings page. In use by the user on Windows + Android
* ⬜ settings + statistics screens using real per-peer stats (settings currently reuse the SonoBus audio settings panel)
* ✅ new look (cards, avatars, switches, rounded controls) and light / dark theme following the system, with a manual choice in Settings (0.5.1). Checked by screenshots on Windows; Android not yet checked on a real phone
