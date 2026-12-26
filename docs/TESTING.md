# Testing

Testing began on 2026-12-08 on the development PC (Windows 11 Pro build 26300, Tailscale running, 9 tailnet peers). Targets that could not be tested are listed as such.

## 0.8.2 Android standby and tunnel status

1. Join a phone and tablet in standby on Wi-Fi. Compare the Android tunnel IP with the Settings label. Disconnect only the test VPN, wait for the waiting state, then reconnect. Check the header, dot and Settings label update without reopening the page. The local address does not imply peer availability.
2. Leave both on Home, put the screens to sleep and allow the audio streams to close. On a debuggable APK use run-as to sample /proc/<pid>/task/*/schedstat twice, about 18 seconds apart. Sum the first-field deltas for matching thread IDs, divide by elapsed nanoseconds and multiply by 100 for percent of one core. Check that the PID and sleep state stay unchanged. Keep build jobs idle during measurement.
3. Grant output control to the test tablet. Request playback while the phone sleeps and check that AAudio opens. Return to standby, check for stream closure, then wake the phone. Repeat suspend/resume and check that menus and meters refresh. Restore the previous grants.
4. Repeat on an unplugged physical device for a longer interval and check process exits, battery use and audio. Emulator CPU samples cannot predict battery life.

Short x86_64 debug samples from the development PC (percent of one core, rounded)

| Device | 0.8.1 baseline | Timer changes | With frame callback fix | Repeat |
| --- | ---: | ---: | ---: | ---: |
| Android 16 phone | 3.70 | 2.35 | 0.98 | 1.01 |
| Android 15 tablet | 5.04 | 2.22 | 1.00 | 0.88 |

The baseline phone and timer-only builds included temporary timer diagnostics. The final build excludes them. The timer thread and UI thread accounted for most CPU time. Check both the Android peer lifecycle callbacks and TimerThread when updating the bundled JUCE sources.

## 0.8.1 regression checks

1. Join two Android devices in standby. Turn off one screen, check that audio streams close and compare idle CPU over equal intervals. Start its output remotely, confirm the stream opens before success, then stop it and check that audio closes again.
2. Check Korean role and permission labels on a fresh build. Open notification settings from TailSON and verify the status on return.
3. With continuous audio, interrupt output connectivity for four seconds. Check media pauses after about 3.2 seconds without immediately losing the session. Restore the link and test a longer outage as well.
4. Use long names on a narrow phone. Check that the route to the local output uses the local label and wraps without covering other controls. Disconnect a muted sender, verify its mix controls disappear, then reconnect and check the saved mix.
5. Cancel Android capture and leave. Verify the old error clears. Repeat a remote command while pending, revoke control, and check that the affected device and failure are identifiable.

## 0.8.0 membership and remote control

Use a Windows PC, an Android phone and optionally a second controller. Start with quiet playback and metered Wi-Fi for data tests.

1. Upgrade a 0.7.8 sender and output with saved mixes. Check both return to standby without capture or playback. Confirm remembered approvals, gain and mute, then leave and restart to verify non-membership.
2. Join both. Check standby creates no media session. Confirm the peer IP before mutual approval. Verify no controls are enabled by approval alone. Pre-authorize the audio destination separately.
3. Grant only output control. Start the remote output, change its volume and mute. Verify system volume and saved peer mutes stay unchanged. Check that switching to input requires the other grant.
4. Grant input and start the PC from the phone. Confirm the destination and actual audio. Reverse roles without leaving. On Android test notification tap, denial, expiry, system capture cancellation and approval. Verify no microphone fallback. Repeat with notifications disabled using the in-app prompt.
5. Race controllers against a local change. Check stale commands fail. Revoke control during remote input. Leave and rejoin while a command is in flight. Verify no automatic restart.
6. Use two senders. Check both routes, individual mute, master mute, and **Stop all**. Verify authorized devices stay joined. Repeat with one offline and one lacking grants.
7. Lock the phone in standby. Check remote output and input requests. Switch to metered Wi-Fi while idle, during approval, during remote audio and during manual audio. Verify default blocking, optional standby, remote role shutdown, and the manual session warning. Disable standby access and verify traffic stops. Repeat with a disconnected tunnel.
8. Repeat the audio regressions below using **Join → Input** and **Join → Output**. Check a 0.7.8 peer can stream with explicit audio approval but exposes no remote controls.

## 0.7.8 audio and data regressions

The device policy tests exercise independent master and per-device mute, headset protection, stale audio callbacks, retry throttling, reduced discovery payloads, and data warning thresholds. For local integration, use two approved devices with a continuous test signal and the receive volume set low. Watch both endpoints in Statistics. Use metered Wi-Fi instead of a cellular plan for data tests.

1. With a stream playing, interrupt traffic for over seven seconds and mute the output during the gap. Restore traffic. Verify silence from the first block. Repeat with unmute during the outage. A separately muted peer should stay muted.
2. Interrupt traffic briefly around a mute or unmute action. Allow two ping periods for convergence. Audio traffic should stop while muted, with control traffic remaining. Verify the same after turning output off and on with a saved peer mute.
3. Lock the phone while it is the output with no sender. Join from the PC. Verify playback without unlocking. With a stopped output device verify that incoming audio pauses and restarts when callbacks resume.
4. On Android enable headphone protection and disconnect the headset during playback. Check immediate local mute on the route event and no automatic unmute on reconnect. Check default behavior with protection off.
5. Start with fresh permissions and join. Test capture consent granted and denied, then notification permission denied. Repeat after a rapid leave and rejoin. Verify the previous projection callback cannot stop the new session.
6. On metered Wi-Fi select a 10 MB warning in Statistics. Check that both send and receive count, only one threshold alert occurs, and returning to unmetered Wi-Fi pauses counting. End the role and start again to reset the session. Check that resetting the cumulative total leaves the current session intact.
7. From a device without approval verify that discovery shares no personal name, headset, joined state or peer list. Check the approval prompt still identifies the output by its address. Confirm normal details after mutual approval.

## 0.7.8 Android handoff alerts

Run the standalone state tests from the repository root with a JDK.

```
javac -d build/handoff Source/android/java/com/sonosaurus/sonobus/DataHandoff.java tests/DataHandoffTest.java
java -cp build/handoff com.sonosaurus.sonobus.DataHandoffTest
```

On Android, allow notifications and start a manual session on Wi-Fi. Lock the screen and switch to cellular. Check for one alert, continuing audio, and a working tap back into TailSON. Check that returning to Wi-Fi or ending the role clears the alert. Repeat for the opposite role. Check that starting directly on cellular, switching while idle and losing all connectivity do not trigger a cellular warning. With notifications denied, verify that capture consent and playback still work.

## 0.7.7 Android data checks

Two Windows processors on local Tailscale ports simulated an output turning off while the sender had not learned of the change. The harness disabled discovery traffic and counted outgoing bytes at the former output after a short settling interval. With both roles off, 0.7.6 sent 298,364 bytes in 2.814 seconds (543 packets received by its peer). Under the same conditions 0.7.7 removed the peer and sent 0 bytes in 2.811 seconds. These are application measurements in a controlled test. Android carrier usage and VPN overhead still require device testing.

* The policy tests cover manual, automatic and stale roles, including a trusted output with no active sender. Check both endpoints with silence suppression off so it cannot hide a routing failure.
* On a phone, mark a test Wi-Fi network as metered and turn mobile data off to avoid charges. Leave and disable output. Confirm the paused message, reopen the app and connect headphones. Check that no session starts and the PC shows no sustained audio traffic. Repeat with the phone in the background. Compare Android's per-app byte counters before and after, allowing for reporting delays and inbound traffic from other peers.
* Select output manually, send from the PC and turn output off during playback. Repeat in the other direction using Join and Leave. Verify immediate local teardown, then start another session. With an active manual role, switch between metered and unmetered Wi-Fi and verify recovery.
* Interrupt connectivity without announcing a role change. Verify the sending endpoint suspends audio after the seven-second contact timeout and the next policy tick. Reconnect and check playback and mute state.

## 0.7.6 verification (2026-12-19)

* Windows Release and Android debug and unsigned release builds report 0.7.6. The debug signing certificate matches 0.7.5.
* Tests cover clock offset and directional delay estimates, the 60-second window, stale and invalid samples, jitter, loss, audio returns and timeouts at 44.1 and 48 kHz.
* A local Windows harness ran two processors on different UDP ports with simulated discovery and a 30 ms capture queue. Both directions reported timing data. Each endpoint initiated three audio echoes and rejected a second concurrent request. The output role did not change. The 250 ms receive buffers produced a round trip of about 520 ms in this setup.
* On a phone and PC, install 0.7.6 on both devices, join as usual and open Statistics. Check the graph during playback and silence. Start a measurement from either side. Confirm that no pulse is audible and ordinary playback continues. Repeat with devices swapped and check that a long Bluetooth name wraps. Real device audio and Bluetooth playback delays are outside the local harness.

## 0.7.5 verification (2026-12-19)

* Windows Release, Android debug and unsigned release builds report 0.7.5. The debug signing certificate matches the local 0.7.4 build.
* Two Windows engines on separate local Tailscale UDP ports used simulated discovery and capture with a synthetic signal injected at the sender. The same 125 callback blocks of silence produced 92 bytes with suppression and 138,092 bytes in continuous mode in one run. A one-sample pulse of 0.8 after silence decoded at 0.799988 on the receiver. These are local test figures, not a mobile data estimate.
* The harness exercised preference save and reload, six role reversals, volume restoration and recovery after a traffic gap. Home, settings and statistics were rendered at 350 × 660. The unit test for the gate simulates eight hours of silent blocks. The two-engine resource test lasted about 80 seconds.
* To record an eight-hour Windows run, open TailSON and run `./scripts/measure_runtime.ps1 -OutputFile ./build/usage.csv` in PowerShell. Use a new filename per run. Compare private memory, handle count and thread count after warm-up and after multiple reconnects. The CPU column uses one logical core as 100%. The script records no audio.
* Still to check on phones are screen-off battery use, Wi-Fi to cellular handoff, and very short notifications from actual capture sources. Compare with continuous transmission using the same volume, codec, buffer and network.

## 0.7.4 role reversal and recovery (2026-12-19)

* Two Windows processors on separate UDP ports used simulated capture and discovery with real AOO packets. Six reversals passed across three orders (old output off first, off with an intervening discovery tick, and new output on first). Packet counts increased after every switch.
* Dropping traffic for longer than the 7 s silence threshold and then restoring it kept the original session alive. Packet counts increased over seven follow-up observations without a forced reconnect.
* All 11 local integration checks for approval, audio frames, mute, revocation and blocking passed. The local Tailscale UDP round trip and WASAPI capture passed. The FIFO test checks 10 ms capture chunks, initial headroom, and fallback after starvation.
* To repeat on devices, join a PC to a phone output, turn output off on the phone and on at the PC without pressing Leave. Join from the phone and grant capture and output consent as requested. Check playback, then reverse the roles. Repeat with a pause between toggles and with the new output enabled first.
* With each side acting as output, switch the phone from Wi-Fi to mobile data during playback. Listen for a second interruption after sound returns. Compare Android-to-PC latency using the same PC playback buffer and network as 0.7.3. Phone measurements are pending.

## 0.7.3 verification on Windows (2026-12-18)

* Windows Release executable and Android debug and unsigned release APKs built. All report 0.7.3. The debug APK signature verified.
* Run TailSONTests with `--tunnel-smoke` for a local UDP round trip on the Tailscale adapter. Passed.
* WASAPI process loopback with `--capture-smoke --expect-signal` and a short 440 Hz tone passed with peak 0.0214 and zero underruns.
* A temporary two-processor test used separate settings and UDP ports on one PC with background discovery disabled. All 11 checks passed, including pending approval, handshake, AOO frames, mute, revocation and removal of the last remembered device on block.
* For a cross-device check, upgrade a joined pair. Accept the output on the sender and verify incoming approval survives. Advertise a second output and decline it. Verify the first keeps playing. Approve the second after rejoining and check that master and peer mutes survive the switch. Revoke approval during playback, restart both apps and verify no automatic reconnection. Repeat with the VPN off and on.
* Cross-device checks, Android runtime and Linux builds remain unverified for this revision.

## Automated

`build\TailSONTests_artefacts\Release\TailSONTests.exe` — **PASS, 48 groups / 813 checks, 0 failures** (0.7.6, 2026-12-19, including approval, output handoff, mute, session expiry and tunnel address checks)

| Test | What it proves |
|---|---|
| CaptureFifo: priming | silence until target fill, then sample-accurate pass-through |
| CaptureFifo: fast producer (+1000 ppm, 200 s simulated) | no underrun/overrun, fill bounded, ratio > 1 and ≤ 1.002 |
| CaptureFifo: slow producer (−500 ppm) | no underrun, ratio < 1 |
| CaptureFifo: underrun | outputs silence, counts, re-primes (no stutter loop) |
| CaptureFifo: overflow | writer drops excess, never corrupts |
| TailscaleStatus: JSON | Running state, self/peers, IPv4 preferred, online-first sort, direct vs DERP vs idle |
| TailscaleStatus: garbage | error reported, no crash |
| Address ranges | 100.64.0.0/10 and fd7a:115c:a1e0::/48 |
| ReconnectPolicy (8 cases) | Invite backoff from 2 to 60 s, stale session detection, randomized delay of 1.2 to 2.4 s before disconnect, at least 1 s before a retry, cancellation when the stream responds or the peer reconnects |

On 0.7.3, real devices recovered after Wi-Fi to cellular handoff and airplane mode. A second interruption sometimes followed the handoff. The 0.7.4 recovery change has been tested locally on Windows.

## Automatic output switching manual test (0.6.0)

Status: **not tested with real earbuds.** Unit tests: `AutoOutputTests` (debounce, claim/release, rejoin, step-down) and presence JSON with headphone fields. `--output-probe` on this PC: `supported: 1`, default output *Voicemeeter Input*, headphones 0 (no Bluetooth audio device here).

Needs the phone (P), a laptop or PC (L) and Bluetooth earbuds, TailSON on both, the setting on.
1. Earbuds on P, P is the output, L joined and playing on P.
2. Connect the earbuds to L (disconnect them from P). Within ~5 s: L shows *Headphones: …* and becomes the output, P steps down. Music on L now plays locally on the earbuds.
3. Connect the earbuds back to P. P becomes the output, L steps down and joins again by itself, its audio plays on P.
4. Disconnect the earbuds from L while L is the output (step 2): L stops being the output and joins again.
5. Turn the setting off on L: connecting the earbuds to L does nothing.

## Device roles manual test (output / Join)

Status: **not tested on real devices.** Unit tests: `PresenceTests` (JSON round trip, staleness, claims + clock skew, join decision). Windows: app launches, the home screen lists the tailnet devices from `tailscale status` (seen 2026-12-13).

Needs two Windows PCs (A, B) and the phone (P), all on the tailnet, TailSON running everywhere.
1. P: tick **Use this device as the output**. A, B: the home list shows P as *Output* within ~5 s.
2. A: press **Join**. P shows *"A wants to join"* → **Allow**. A shows *Sending to P*; music on A plays on P. P's list shows A *Joined - playing* with volume/mute.
3. B: **Join** → Allow on P. Both play mixed on P. Volume/mute per device on P work.
4. Restart the app on A: it rejoins P without a popup. Reboot P: A and B reconnect when P is back.
5. A: tick output. P steps down (checkbox clears within ~5 s); B moves to A (popup on A once). A's own Join is turned off.
6. A: untick output. B shows *Joined - waiting for an output device*; ticking output on P again brings B back to P.
7. P: **Deny** a new device C: no popup again for C until P restarts; C is listed in Settings → pending.
8. Leave on A: P's list shows A as *TailSON open*; no audio from A.

## Android capture manual test (phone → PC)

Status: **tested by the user on a real phone (2026-12-13), steps 1–4.** Audio from Instagram, a music player and Blue Archive played on the PC. A patched YouTube build (ReVanced Extended) and Minecraft stayed silent. The patched build lacks the capture-allowed flag (checked over adb; the official YouTube app has it — see `KNOWN_LIMITATIONS.md`); the Minecraft cause is not yet found. Steps 5–9 and the Android 14 whole-screen consent are not yet recorded.

Needs a PC and an Android 10+ phone on the tailnet, TailSON running on both.
1. PC: tick **Use this device as the output**.
2. Phone: press **Join**. Allow the microphone permission (first time), then **Start now** in the system *recording/casting* dialog.
3. PC: **Allow** the phone in the join popup. Phone shows *Sending to PC*.
4. Play music in YouTube Music / Spotify / a local player on the phone; it plays on the PC. Note which apps stay silent (they opt out — expected).
5. Phone screen off for 10 min: audio keeps playing on the PC.
6. Decline the system dialog on a new Join: the phone leaves Join and shows *Screen/audio capture consent was declined*.
7. While sharing, tap *stop sharing* in the status bar: the phone leaves Join with *Sharing was stopped from the system*.
8. Untick output on the PC and tick it on the phone: phone capture stops (system casting indicator disappears).
9. Android 9 device (if available): Join is disabled.

## Auto-reconnect manual test

On the PC press **Connect** for the phone once (the phone approves). Then, for each case, note how long until audio is back:

1. **PC sleep → wake**: expect *Offline - will reconnect* during sleep and audio back within ~5–10 s after wake.
2. **Phone app killed and reopened**: PC row shows *Offline* after ~7 s, audio returns ~1–5 s after the app is open again (approval is remembered on the phone).
3. **Phone app killed and reopened within 5 s**: known gap — may stay silent; record the result.
4. **Phone Wi-Fi → mobile data** (or another Wi-Fi): audio back after the interruption.
5. **Tailscale off for 30 s on either device, then on**: same.
6. **Pending approval**: remove the PC from the phone's approved list, press Connect on the PC, approve on the phone — audio should start without pressing Connect again.
7. **Disconnect (×) on the PC**: the device must *not* come back. **Mute**: must stay muted.
8. Turn *Reconnect automatically* off in Devices, repeat 2: no reconnect.

## Hardware smoke tests (done)

| Test | Result |
|---|---|
| `TailSONTests.exe --capture-smoke` while a 440 Hz tone (amplitude 3000/32768) plays via another process | mode **WASAPI process loopback (excludes TailSON)**, 293/300 blocks with audio, peak **0.0916** (= 3000/32768 expected), 0 underruns |
| `tailscale status --json` on this PC | BackendState Running, 9 peers parsed |
| Original SonoBus 1.7.2 build (before changes) | builds after making ASIO optional |
| TailSON `SonoBus.exe` launch (before the rename) | runs 8 s without crash, 64 MB working set, bound UDP **11000** |
| Android debug + release APK build | success (Gradle 8.14.3 / AGP 8.13 / NDK 27) |
| Android launch on emulator (API 36) | **not run** — the AVD has a lock-screen PIN, the user profile stayed locked |

## Real-device result (user report, 2026-12-12)

| Test | Result |
|---|---|
| Windows PC → Android phone → Galaxy Buds, music playback | **works** — no crackle, dropouts or pops reported |
| End-to-end latency (YouTube latency test video, by ear) | **~700 ms** — above the 0.3–0.6 s estimate. Causes found: ~85 ms extra capture queue, buffer mode that only grew. Fixed in the "Lower latency" change; re-measure with each Delay preset (set on the phone) and note dropouts |

## Simple main screen (2026-12-12)

| Test | Result |
|---|---|
| Windows build + launch, simple screen shown by default | renders: Tailscale state, share toggle, send quality (PCM 16 bit · 48 kHz), empty device list, master volume |
| Devices tab, Advanced ↔ Simple view switching, peer rows with live peers | **not checked visually** (needs interaction with real peers; see manual steps below) |
| Android APK with simple screen | builds (arm64-v8a + x86_64); **not run on a phone yet** |

## Linux (CI, 2026-12-12, GitHub Actions ubuntu-24.04)

| Test | Result |
|---|---|
| Build `SonoBus_Standalone` + `TailSONTests` (GCC) | success, first try |
| Unit tests | **PASS, 9 groups / 42 checks** |
| `--capture-smoke --expect-signal` with headless PulseAudio, null sink as default, `module-sine` 440 Hz | mode **PulseAudio/PipeWire monitor**, peak **0.50**, 0 underruns, drift ratio 1.0007, 97/300 blocks with audio (audio started late in the 3 s window on the CI VM; cause not investigated) |
| Real desktop (PipeWire), Linux → Android playback | **not tested** |

Manual Linux sender check: build per `docs/BUILD.md`, play music, run `--capture-smoke` (expect a non-zero peak), then start `tailson`, enable *Share this device's audio* and connect to the phone as in the Windows procedure below. Do not play the phone's stream back on the Linux machine (it would be re-captured).

## Windows tray / autostart (2026-12-13, this PC)

| Test | Result |
|---|---|
| `TailSON.exe --tray` | process stays up with no visible window, tray icon, UDP 11000 bound, ~59 MB |
| Second launch while running | exits immediately (code 0) and brings the running window to the front |
| Window close (WM_CLOSE) with *Keep running in the system tray* on | window hidden, process keeps running |
| *Start with Windows* | unit test: writes `"<exe>" --tray` to `HKCU\...\Run\TailSON`, refreshes a stale path, removes it when off. **Real logon not tested** |
| Tray icon menu (Open / Quit), sleep → resume reconnect | **not checked by hand** |

## Discovery and rename (user report + this PC, 2026-12-13)

| Test | Result |
|---|---|
| Two Android phones, never connected to each other, PC running `TailSON.exe` | **works** — each phone lists the other (passed along by the PC) |
| Same, while the PC was running an old `SonoBus.exe` left in the build folder | phones did **not** see each other: the old exe has no peer passing. Since 0.7.1 the build deletes old `SonoBus.exe` / `TailSONcale.exe` next to `TailSON.exe` |
| Two Android phones after a restart with the PC off (remembered devices) | **works** (user report) |
| Two Android phones that never met, same Wi-Fi, no PC (0.7.2 NSD discovery) | **not checked yet** |
| `TailSON.exe` file properties | product TailSON, version 0.7.1 (before 0.7.1 the version resource could stay at an older version) |
| Settings copied from `%APPDATA%\SonoBus` to `%APPDATA%\TailSON`, old *start with Windows* entry moved | works on this PC (0.7.0) |

## Not tested (no hardware available)

* Android screen off playback, Doze
* 8 h continuous playback, memory leak over time
* 2+ PCs sending simultaneously
* Wi-Fi change, Tailscale down/up, sleep/resume, app restart (auto-reconnect), earbud disconnect/reconnect
* packet loss / jitter injection (e.g. with `clumsy` on Windows)

## Manual test procedure (Phase 1 MVP)

Prereqs: Tailscale logged in on PC and phone, same tailnet; phone paired with Bluetooth earbuds.

1. PC: run TailSON (`TailSON.exe`). Audio settings: output = any device, sample rate 48 kHz.
2. Phone: install `app-debug_-debug.apk`, open, allow microphone permission prompt (required by SonoBus' audio engine to open the duplex stream; mic is not sent). Set output to the Bluetooth device if not default.
3. Phone: open the **Devices** tab, note "this device" is *not* shown (no CLI on Android) — read the phone's Tailscale IP in the Tailscale app.
4. PC: **Devices** → the phone appears in the device list (from `tailscale status`) → **Connect**.
5. Phone: **Home** shows "Wants to connect: <pc>" → **Approve**.
6. PC: press **Connect** again. Expected: the peer appears under *Connected devices* on **Home** on both devices, with volume / Mute / Disconnect.
7. PC: **Home** → tick **Share this device's audio**. Status shows `Sharing - playing` once something plays.
8. Play music on the PC (YouTube, Spotify). Expected: audible on the earbuds after ~0.3–0.6 s; PC speakers keep playing too (Local + Remote — see KNOWN_LIMITATIONS).
9. Turn the phone screen off for 10 min. Expected: no dropouts (foreground notification "TailSON" visible).
10. On **Home** check the peer's detail line (codec, measured kbps, buffer ms, drops); record values. **Advanced** opens the full SonoBus mixer, **Simple view** returns.
11. Feedback check: on the PC also receive audio from the phone (phone mic is off by default — use a second PC instead) and verify the received audio is **not** sent back (peak meter of the send stays at the music level).

## Manual test: several senders into one output (Phase 2)

Prereqs: 2 senders (e.g. PC + Linux laptop, or PC + phone) and 1 output device, same tailnet.

1. Output device: **This device → Use as output** on.
2. Each sender: press **Join**. Approve each on the output device when asked.
3. Play different audio on both senders at the same time. Expected: both audible, mixed, no crackle.
4. On the output device: change one sender's volume and mute it. Expected: only that sender changes.
5. Play loud audio on both. Expected: no hard clipping distortion (note: SonoBus sums streams; a limiter is not added yet — report if it distorts).
6. Stop one sender (**Leave**). Expected: the other keeps playing without a gap.
7. Put one sender to sleep for 1 min, wake it. Expected: it rejoins by itself within ~30 s.

Report results by copying this table into an issue with pass/fail and notes.
