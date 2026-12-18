# Known limitations (honest list)

## Platform support
| Feature | Windows 10/11 | Android | Linux/macOS | iOS |
|---|---|---|---|---|
| Receive + play (incl. Bluetooth output) | yes | yes (reused SonoBus path) | yes (upstream) | yes (upstream) |
| Send system audio | yes (WASAPI loopback) | Android 10+: other apps' media/game audio via AudioPlaybackCapture (consent each session; verified on a real phone; some apps block capture) | Linux: yes (PulseAudio / PipeWire monitor, CI-tested only); macOS: not yet | not possible for other apps |
| Tailscale device list | yes (CLI) | **no** — the Tailscale Android app exposes no API to other apps; add devices by IP / MagicDNS name | yes (CLI, untested) | no |
| Direct vs DERP display | yes (from `tailscale status`) | no | yes | no |

## Windows capture
* Process loopback (no feedback loop) needs **Windows 10 2004 (build 19041)+**. Older systems fall back to endpoint loopback, which also captures audio TailSON itself plays — do not play received audio on the same PC while sending in that mode.
* Loopback **does not mute local speakers**. "Remote only" output (PC silent, audio only on phone) needs either muting the PC's output device or a virtual audio device; not implemented.
* Only the *default* render device is captured (process loopback captures all render endpoints mixed for non-excluded processes).
* DRM-protected playback that Windows excludes from capture stays silent; this is intended and not bypassed.

## Android capture
* Needs **Android 10 (API 29)** or later. On older versions Join stays disabled (receive/output only).
* Uses the official AudioPlaybackCapture API: the user grants the microphone permission once and confirms the system *start recording/casting* dialog **each time sharing starts** (each Join, or app start while joined). Android offers no way to keep that consent; declining or tapping *stop sharing* in the status bar leaves Join with a message.
* The dialog is Android's screen-sharing (MediaProjection) consent because playback capture is tied to it; TailSON only records audio, never the screen. On Android 14+ it requests the whole display, so the "single app" choice (which would limit audio to that one app) is not offered; some vendor dialogs may still show it — choose *entire screen*.
* Only audio with usage **media, game or unknown** is captured. Apps that opt out (`allowAudioPlaybackCapture="false"`, or `ALLOW_CAPTURE_BY_NONE`), apps targeting Android 9 or lower that do not opt in, phone calls and **DRM-protected audio are never captured** — they stay silent; this is not bypassed. Many streaming apps opt out.
* Captured audio still plays on the phone's own speaker/headset; Android cannot mute it for other apps.
* TailSON's own playback is excluded (`excludeUid`), so audio received on the phone is not sent back.
* The capture runs as a foreground service of type `mediaProjection`; the system shows its own casting indicator while sharing.
* Tested on a real phone (2026-12-13): Instagram, a music player and Blue Archive were shared; a **patched YouTube build** (ReVanced Extended, `app.rvx.android.youtube`) and **Minecraft** stayed silent. While sharing is on but silent, the phone's status line mentions that some apps block sharing.
* **The official YouTube app does allow capture**; the silent one was the patched build. Checked over adb on that phone (Galaxy S22, Android 16): the official YouTube, YouTube Music, Instagram and Minecraft packages all have the `ALLOW_AUDIO_PLAYBACK_CAPTURE` flag, the patched YouTube does not. Its rebuilt manifest has no `allowAudioPlaybackCapture` attribute and places `<uses-sdk>` after `<application>`; its other default flags look like those of an app with an unknown (old) target SDK, so Android most likely applies the pre-Android 10 default (capture not allowed). The built-in screen recorder still records it because system apps are exempt. Fix on the user's side: use the official app or a browser, or a patched build whose manifest allows capture. Other capture apps report the official YouTube app working too.
* **Minecraft**: capture is allowed by its manifest, so the cause is something else (not yet found; possibly the low-latency AAudio path).
* The phone's media volume does not affect what is shared (verified: lowering it to 0 keeps the PC playing). But some apps do not play audio at all while muted — Instagram starts a reel muted when the media volume is 0, so that reel is silent on the PC until the volume is raised once.
* How to tell whether an app blocks capture: the built-in screen recorder is **not** a valid check (it is a system app). With adb: `adb shell dumpsys package <package> | grep privateFlags` — capture by ordinary apps is allowed only if `ALLOW_AUDIO_PLAYBACK_CAPTURE` is listed (a player can still opt out at run time). Without adb, use a third-party screen recorder with internal audio (same rules as TailSON).

## Linux capture
* Captures the monitor of the **default output** (`@DEFAULT_MONITOR@`) through `libpulse-simple.so.0`, loaded at runtime. Works with PulseAudio and with PipeWire via `pipewire-pulse` (default on current Ubuntu/Fedora). Without either, "Share this device's audio" shows an error; JACK-only / bare ALSA setups are not supported.
* The monitor **includes TailSON's own playback** (Pulse has no per-process exclusion). Do not play received audio on the same Linux machine while sharing it, or it echoes back to the sender. The status line warns about this.
* Changing the default output while sharing is not followed until sharing is toggled off/on.
* Tested only in CI (headless PulseAudio, null sink + 440 Hz tone); not yet on a real desktop session with PipeWire.
* Upstream SonoBus provides the Linux receive side; the TailSON simple screen on Linux has only been compiled, not looked at.

## Networking
* Windows, Linux and Android standalone audio requires a Tailscale IPv4 adapter. Public SonoBus groups, LAN audio and IPv6-only connections are unavailable in this mode. Android identifies the VPN by a tun interface with a 100.64.0.0/10 address. Another VPN using the same range may match.
* Approval is keyed by Tailscale IP. Tailscale IPs are stable per device but change if a device is removed and re-added to the tailnet.
* `tailscale status` is polled every 10 s while the simple screen is visible; no polling otherwise.
* Port 11000 must be free. If taken, SonoBus binds the next free port and peers must use `ip:port` — the Devices tab only connects to 11000.

## Auto-reconnect
* Only the device that pressed **Connect** reconnects (normally the sender). It keeps a device until **Disconnect** (×) or **Revoke**. Devices approved before this version are not remembered until Connect is pressed once more.
* After approval on the other side the sender completes the connection by itself (re-invites with backoff 2 s → 60 s), no second Connect needed.
* Outage detection: no answer to the 2 s SonoBus ping for 7 s. A restart of the *other* app that finishes in under 7 s is not noticed; that stream stays silent until that side reconnects (it does if it is the side that pressed Connect).
* "Network change" is detected only through that silence (no OS network-change notifications). A change that keeps pings flowing needs nothing; one that interrupts them for 7 s triggers a full reconnect.
* If the other device muted or blocked you, the sender keeps retrying once per 60 s (one small UDP packet).
* A muted send stays muted across automatic reconnection.
* Off while connected to a SonoBus group server (only direct connections are managed).
* **Not tested on real devices yet** (sleep/resume, phone app restart, Wi-Fi change, Tailscale down/up); the policy is covered by unit tests only.

## Device roles (output / Join)
* **Not tested on real devices yet.** Covered by unit tests (presence/claims/join decision) and a Windows launch test only.
* Presence answers expose this device's name, role and whether it can send to every device on the tailnet that runs TailSON (only Tailscale addresses are answered; blocked addresses are ignored). No audio and no credentials are in it.
* Device discovery needs a starting point: on Windows/Linux the `tailscale` CLI lists tailnet peers. On Android the tailnet cannot be listed by apps (the Tailscale app offers no API to other apps, and tailnet addresses are not scannable), so a phone finds other TailSON devices through (a) devices that query it, (b) the list of TailSON devices any running device passes along (0.6.1), (c) devices it has heard from before (remembered) and (d) since 0.7.2 TailSON devices on the same Wi-Fi (Android NSD / mDNS). Two Android devices that have never met, are not on the same Wi-Fi and see no other running TailSON device: connect once by Tailscale IP / MagicDNS name - after that both remember each other.
* Same-Wi-Fi discovery announces the device's Tailscale address (only that, no name and no audio) to everyone on the local network. Turn off *Find TailSON devices on the same Wi-Fi* in Settings on untrusted networks. Some routers / guest networks block mDNS between devices; then this path finds nothing. Whether mDNS works while the Tailscale VPN is on may depend on the phone (not tested yet).
* Android can **Join** on Android 10+ (see *Android capture*); older Android versions are output-only.
* Two devices turning output on within the same second: the claim with the later timestamp (then the higher random id) wins; device clocks that are minutes apart can make the "newest" choice surprising, and devices that have yet to approve each other can remain outputs.
* Moving the output takes up to ~3–10 s for joined devices to follow (query interval + staleness).
* While output or joined, a device sends only to its target. A device that is neither keeps the classic SonoBus behavior (Settings → Advanced).

## Automatic output switching (0.6.0)
* **Not tested with real earbuds yet.** Logic covered by unit tests; on this PC the Windows query reads the default playback device (`TailSONTests.exe --output-probe`).
* Only connect / disconnect *events* switch. Headphones that are already connected when the app starts do not take the output from another device (otherwise a PC starting at login would steal it from the phone).
* Windows counts a device as headphones when it is Bluetooth or reports the *Headphones* / *Headset* form factor, and only while it is the **default** playback device. USB DACs / dongles that report *Speakers* are not recognised. Android: Bluetooth A2DP / LE audio, wired and USB headsets.
* Earbuds connected to two devices at once (multipoint) count on both; whichever reported the connection last wins.
* A device that switched to output by itself goes back to *Join* when the earbuds leave — on Windows. On Android, sharing again needs the system consent screen, so the phone does not rejoin by itself; press **Join**.
* When the earbuds disconnect everywhere, nothing becomes the output automatically; no fallback order yet.
* Windows: TailSON follows the default playback device only while it was playing to the default. A device picked by hand in Audio settings is kept.
* Linux / macOS: not detected (setting hidden).
* Several outputs at once (like surround speakers) is not supported. Devices have different buffers and Bluetooth delays and are not sample-synchronised, so real surround is not realistic; "the same music in several rooms" may come later.

## Audio
* The microphone is never opened or sent (0.6.2); only system audio capture is shared. Android shows the microphone permission because AudioPlaybackCapture is tied to it.
* Total latency is dominated by the jitter buffer (250 ms default; 150 / 80 ms presets, set on the listening device) plus Bluetooth (~150–250 ms for A2DP); the Bluetooth part is outside TailSON. Lower presets can drop out on weak Wi-Fi; the buffer then grows automatically and shrinks back after 10 s without drops.
* PCM 16-bit stereo 48 kHz ≈ 1.6 Mbit/s per stream. Over a DERP relay or mobile data choose Opus (≥128 kbps/ch).

## UI
* The simple main screen (default) is an overlay on top of the SonoBus editor; **Settings → Advanced** shows the full SonoBus UI, **Simple view** returns. The choice is remembered. The hidden SonoBus UI still runs its update timers underneath (small CPU cost).
* Theme follows the system light/dark setting by default (Settings → Theme to force one). The **Advanced** SonoBus mixer keeps its original dark look. A statistics screen is not done — **Settings → Audio settings** opens the SonoBus audio settings panel.
* Windows 11 puts new tray icons into the hidden icons (^) next to the clock; apps cannot move themselves onto the taskbar. Drag the icon there once (hint shown in Settings and in the first close bubble).
* System tray, close-to-tray and *Start with Windows* are **Windows only**. On Linux closing the window quits the app (no tray yet); on Android the foreground service keeps audio running. Quit from the tray icon menu on Windows.
* Several senders are summed by the SonoBus mixer without an extra limiter; very loud sources at once may clip. Turn one down per device.

## Testing gaps
See `docs/TESTING.md` — the Windows→Android→Galaxy Buds path was verified by the user on real hardware (works; first ~700 ms, much lower after the latency changes, no new number measured). Long-run, screen-off, multi-sender and network-change tests are still open.
