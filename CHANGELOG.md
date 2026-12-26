# Changelog

## [0.8.2] — Android standby and Tailscale status

* Android batches timer callbacks while idle in the background and pauses screen refresh requests while the app is suspended. Remote output controls remain available in standby.
* The Android home screen and Settings now show the local Tailscale tunnel state. Settings displays the bound IP address when connected and clears it when the tunnel goes away. This fixes the misleading missing CLI error.

## [0.7.6] — Audio latency diagnostics (2026-12-19)

* Long headphone names wrap separately on the home screen and device rows.
* Statistics shows the estimated app-to-app delay with five components, a 60-second graph, minimum, mean, maximum, RTT jitter and connection stability.
* Each connected device has an audio round-trip test. Three synthetic pulses travel over a separate mono echo stream. The measurement excludes Bluetooth and acoustic playback.

## [0.7.5] — Silence, connection statistics and device preferences (2026-12-19)

* System audio senders pause audio packets after two seconds of near-digital silence. Stream timing and connectivity probes continue. Turn off *Pause audio transmission during silence* in Settings for continuous streaming.
* Android skips hidden UI refreshes and polls less frequently while idle. Receivers check for a replacement VPN address every second and let playback refill after a network gap before growing the jitter buffer.
* Statistics shows each device's live traffic, audio format, local sample rate, ping, receive buffer, lost and skipped blocks, session age and recovery count.
* The home screen distinguishes capture consent, output approval, silence, blocked connections and unreachable devices. Volume and mute choices are saved with approved addresses and cleared on revocation.

## [0.7.4] — Output handoff and network recovery (2026-12-19)

* Switching a joined sender into an output and then joining from the former output starts a fresh audio handshake. A leftover receive connection could previously leave the two devices silent.
* After a network interruption, an AOO stream response cancels the pending disconnect. A new handshake also cancels a queued retry. Generic connectivity replies alone still trigger recovery for stale sessions.
* Android starts capture with 20 ms less queued audio and restores the previous buffer target on the first underrun. End-to-end latency depends on the device, network and playback buffer.

## [0.7.3] — Device approval and audio routing (2026-12-18)

* Reconnecting requires prior approval. Each output needs a separate confirmation before automatic switching. Existing incoming approvals survive the upgrade.
* Revoking or blocking a device closes its sessions and cancels retries. Blocking also removes it from remembered devices, including the last entry.
* Automatic routing respects master and device mutes. Connected status requires a confirmed session and recent traffic.
* Windows, Linux and Android standalone audio uses the local Tailscale IPv4 address. Android Wi-Fi discovery remains available.
* Fixed the latency reply lookup and a redundant Windows thread priority call that could raise an invalid handle exception.

## [0.7.2] — Phones find each other on the same Wi-Fi, Linux fixes (2026-12-14)

### Added
* Android: phones and tablets on the same Wi-Fi find each other without a PC. Each device announces its Tailscale address on the local network (Android NSD / mDNS, service `_tailson._udp`) and asks the devices it sees with the usual presence message over Tailscale. A device that answers is remembered, so it is found again later on any network. Only the Tailscale address is announced (no name, no audio). Setting: *Find TailSON devices on the same Wi-Fi* (on by default).

### Fixed
* Linux: with a Korean, Japanese or Chinese system language no text was drawn at all (no font was found for the placeholder sans-serif name). These languages now use the bundled Go Noto Kurrent font.
* Linux: audio sent from a Linux PC stuttered on the receiver (playing and silence alternating). PipeWire can run its graph at 2048 frames (e.g. the "Pro Audio" profile); an ALSA output with the default 256-sample buffer was then drained at only ~65 % of real time, so TailSON sent too little audio. ALSA outputs that go through PipeWire / PulseAudio now use at least a 1024-sample buffer.
* Linux: the UI ignored the desktop scale (KDE *Scale* / `Xft.dpi`), so at 125 % all text was drawn at 100 % and was hard to read. The window now follows `Xft.dpi`.

### Docs
* The official YouTube app is not blocked: the silent one was a patched build (ReVanced Extended) whose manifest ends up without the capture-allowed flag (checked over adb). Known limitations, testing notes and the Android "silent" hint no longer name the YouTube app.

## [0.7.1] — Build fixes (2026-12-13)

### Fixed
* `TailSON.exe` file properties showed an old version (0.6.0) and name: JUCE only regenerated the Windows version resource when the icon changed. It now follows every version / name change (app, VST3 and test exe).
* The Windows / Linux build now deletes `SonoBus.exe` / `TailSONcale.exe` (`sonobus` / `tailsoncale`) left next to `TailSON.exe` by older builds, so the old app can't be packaged or launched by mistake. An old exe without peer passing was why phones did not find each other.

### Docs
* Testing: two Android phones find each other through a PC running TailSON (user report).

## [0.7.0] — New name: TailSON (2026-12-13)

### Changed
* **TailSONcale is now TailSON** (Tail*scale* + *SON*oBus — "son why are you still switching bluetooth devices 😭"). App, window, tray, notification and Android label; `TailSON.exe` on Windows, `tailson` on Linux. GitHub repository: `q09009/tailson`.
* Windows settings moved from `%APPDATA%\SonoBus` (shared with upstream SonoBus) to `%APPDATA%\TailSON`. The old folder is copied once on the first start, so devices, approvals and audio settings are kept; the old folder is left untouched. A *start with Windows* entry from before the rename is moved to the new name.
* Unchanged on purpose: the Android application id (`io.github.q09009.tailsoncale`, so the update installs over the old app and keeps its settings), the network protocol (old and new versions work together) and internal code names.

## [0.6.2] — Microphone never used (2026-12-13)

### Fixed
* **The microphone is no longer opened or sent.** The audio setup inherited from SonoBus opened the default input (the microphone) on every platform, and a device that shared without system capture, or that was not yet set as output / joined, could send it to connected devices (heard as the phone's microphone on the PC). The app now opens the audio device output-only (also when an older saved setup names an input), hides the input picker, no longer asks Android for the microphone just to start, and silences any hardware input before sending. System audio capture is the only source. Android still asks for the microphone permission when sharing starts, because AudioPlaybackCapture requires it; the microphone itself is not recorded.

## [0.6.1] — Device discovery without the Tailscale CLI (2026-12-13)

### Added
* **Discovery between phones and tablets**: every device now tells the others which TailSONcale devices it hears from (addresses only, inside the tailnet), and remembers the devices that have answered it. Android devices, which cannot list the tailnet, now find each other through any running device that knows them (e.g. a PC with the `tailscale` CLI), and a device connected once by IP is found again automatically after a restart - on both sides. Blocking a device removes it from discovery.

## [0.6.0] — Automatic output switching (2026-12-13)

### Added
* **Automatic output switching**: when Bluetooth earbuds or headphones are connected to a device, it becomes the output and the joined devices move there; when they are disconnected it stops being the output (a Windows PC that was sharing goes back to sharing). Settings → *Become the output when headphones connect here* (on by default). Windows and Android.
* Device list and this-device card show the connected headphones.
* Windows: playback follows the default playback device (e.g. earbuds connected to the PC) while TailSONcale plays to the default device.
* `TailSONcaleTests.exe --output-probe` prints what the detection sees.

### Changed
* Settings and the first close bubble explain where the Windows 11 tray icon is (hidden icons, ^).

## [0.5.1] — New look, light theme (2026-12-13)

### Changed
* Main screen and Settings restyled: cards, initials avatars with a status dot, switch-style toggles, rounded buttons and lists, a Tailscale status chip.
* Light and dark theme. By default it follows the system setting; **Settings → Theme** can force light or dark.

## [0.5.0] — Tray, autostart, TailSONcale name (2026-12-13)

### Added
* Windows: system tray icon (left click opens the window, right click → Open / Quit). Closing the window keeps TailSONcale running in the tray (Settings toggle, on by default); a one-time hint says how to quit.
* Windows: *Start with Windows (in the tray)* toggle in Settings (per-user `Run` registry entry, no admin rights). The app starts hidden with `--tray`.
* Windows: only one copy runs; starting it again brings the running window to the front.
* Manual multi-sender test procedure in `docs/TESTING.md`.

### Changed
* The program is now called TailSONcale everywhere: `TailSONcale.exe` on Windows, `tailsoncale` on Linux, plugin/app name. Existing settings are kept (same settings folder).

## [0.4.1] — Android capture hint (2026-12-13)

### Changed
* Android: when sharing is on but silent, the status line says that some apps (e.g. the YouTube app) do not allow their audio to be shared. Android capture verified on a real phone.

## [0.4.0] — Own version numbers (2026-12-13)

First numbered TailSONcale release. Earlier entries below were unnumbered; they correspond roughly to 0.1 (MVP), 0.2 (simple UI, lower latency), 0.3 (auto-reconnect, device roles) and 0.4 (Korean UI, phone → PC).

### Changed
* TailSONcale has its own version (0.4.0, Android versionCode 400) instead of SonoBus 1.7.2 / 86, so app stores and Android detect updates. `scripts/set_version.py` updates every place the version is stored (see `docs/BUILD.md`).
* Android 14+: the sharing consent asks for the whole screen, so audio from all apps is shared (choosing "single app" captured only that app). The screen itself is never recorded.
* The inherited SonoBus update check is disabled (no automatic check, no menu item, no settings toggle): it looked at upstream SonoBus releases and would have offered to replace TailSONcale with SonoBus.

## [Unreleased] — Korean UI + phone → PC (2026-12-13)

### Added
* Android 10+ can **Join**: the phone's audio (other apps' media/game audio) is captured with the official AudioPlaybackCapture API (MediaProjection consent + `mediaProjection` foreground service, `Source/android/java/.../PlaybackCapture.java`) and sent to the output, e.g. the PC. TailSONcale's own playback is excluded. Not yet tested on a real phone.

### Changed
* The UI defaults to Korean (Settings → language → "Default (Korean)"); the TailSONcale screens are translated. Android uses the bundled Noto font for Hangul.

## [Unreleased] — Device roles: output + Join (2026-12-13)

### Added
* Role-based home screen: **This device** card with *Use this device as the output* (only one output on the tailnet; the newest claim wins and the previous output steps down) or a single **Join** / **Leave** button; tailnet device list with role/status; volume + mute for joined devices on the output.
* One-time approval popup on the output (*X wants to join — Allow / Deny*). Allow approves the device and connects back right away; Deny hides it for this session (still listed under Settings → pending).
* Presence protocol on the existing SonoBus UDP port: `/sb/tsq` query and `/sb/tsr` reply with a small JSON (name, device id, output claim, joined, can-send). Only answered for Tailscale addresses that are not blocked. Old SonoBus versions ignore it.
* Output and join state are remembered; a joined device rejoins the current output after restarts and follows it when the output moves.
* While a device is the output or joined, it sends its audio only to its join target (no echo back to other joined devices).
* Unit tests for presence/claims/join decisions (`PresenceTests`).

### Changed
* Settings page replaces the Home/Devices tabs: Tailnet panel, Audio settings, Advanced.
* The tailnet status is polled once in the engine (15 s) instead of by each view.

## [Unreleased] — Auto-reconnect (2026-12-12)

### Added
* Devices connected with **Connect** are remembered and reconnected automatically after sleep/resume, an app restart on either side, or a network/Tailscale outage, until you press **Disconnect** or **Revoke**. Toggle: *Reconnect automatically* in the Devices tab (on by default).
* Liveness comes from the existing 2 s SonoBus ping: 7 s without an answer marks the device offline; when it answers again the stale session is dropped and re-invited (random 0.5–3 s delay so two devices do not collide, skipped if the other side already reconnected).
* A device that is reachable but has not accepted yet (e.g. waiting for approval) is re-invited with backoff (2 s doubling to 60 s), so approving on the phone completes the connection without pressing Connect again.
* Simple screen rows show *Reconnecting...* / *Offline - will reconnect when it is back*.
* Unit tests for the reconnect policy (`ReconnectPolicy`, 7 cases).

## [Unreleased] — Linux sender (2026-12-12)

### Added
* Linux system audio capture: records the default output's monitor via PulseAudio / PipeWire (`pipewire-pulse`), `libpulse-simple` loaded at runtime (no build dependency). The capture includes this device's own playback; the UI warns about echo.
* Linux CI (`.github/workflows/linux.yml`): build, unit tests, capture test with a headless PulseAudio sine source, binary artifact.
* `TailSONcaleTests --capture-smoke --expect-signal` fails when only silence was captured.

## [Unreleased] — Lower latency (2026-12-13)

### Changed
* Capture FIFO target was 40 ms + the 4096-frame allocation size (~125 ms queued); it is now 40 ms + the actual audio block, saving ~85 ms on the sending PC. The capture thread polls every 10 ms (was 50 ms).
* Receive buffer mode default is now **Auto** (grows on dropouts, shrinks back after 10 s without drops) instead of *auto-increase only*, which never shrank during a session. It never shrinks below the chosen value. Existing installs are migrated once.
* A device's grown buffer is no longer restored from the per-peer cache on reconnect.

### Added
* **Delay** choice on the simple screen: Stable 250 ms (default) / Balanced 150 ms / Low 80 ms. It sets the receive buffer on the device it is changed on (the listening device), for new and current connections.
## [Unreleased] — Simple main screen (2026-12-12)

### Added
* Simple main screen (`Source/tailsoncale/SimpleMainView.*`), shown by default on desktop and Android: Tailscale state, "Share this device's audio" toggle with status, send quality, connected devices with per-device volume / mute / disconnect and live stats (codec, measured kbps, buffer, drops, ping), connection approvals, master volume / mute-all, Devices tab (Tailnet device list).
* **Advanced** button switches to the full SonoBus UI; **Simple view** button there switches back. Choice is persisted.

### Changed
* The Tailnet panel is now the Devices tab of the simple screen (the callout from the SonoBus title bar was removed).
* New TailSONcale app icon (headphones + device dots, source `images/tailsoncale_icon.svg`) for Windows (`ICON_BIG`/`ICON_SMALL`) and Android (launcher, round, adaptive foreground/background, notification icon).

### Verified
* User test on real hardware: Windows → Android → Galaxy Buds works without audible artifacts; ~700 ms latency.

## [Unreleased] — Phase 0 + Phase 1 MVP (2026-12-08)

Base: SonoBus 1.7.2 (`35f1062d`).

### Added
* Windows system audio capture (`Source/tailsoncale/SystemAudioCapture.*`): WASAPI process loopback excluding TailSONcale's own process tree (no feedback loop), endpoint-loopback fallback with warning, OS sample-rate conversion.
* Drift-compensating capture FIFO (`CaptureFifo.h`) with ≤ ±0.2 % read-ratio control.
* Tailscale integration (`TailscaleStatus.*`): backend state, peers, online, direct vs DERP relay from `tailscale status --json`; MagicDNS name resolution.
* Device approval: allow-list + pending requests; unapproved direct invites are ignored (on by default).
* *Tailnet* panel in the main window: status, capture toggle, device list, approve/revoke, connect, manual add.
* Unit tests (`tests/TailSONcaleTests.cpp`, 42 checks) and `--capture-smoke` hardware test.
* Docs: README, ARCHITECTURE, UPSTREAM_ANALYSIS, ROADMAP, BUILD, TESTING, KNOWN_LIMITATIONS, THIRD_PARTY_NOTICES.

### Changed
* Defaults for music: PCM 16-bit send format, 250 ms jitter buffer, buffer mode "auto-increase only".
* Standalone binds fixed UDP port 11000.
* Windows: ASIO SDK optional (WASAPI-only build when absent).
* Android: Gradle 8.14.3, AGP 8.13, NDK 27, compileSdk 35; androidx removed; application id `io.github.q09009.tailsoncale`; app name TailSONcale; release signing via Gradle properties only.
