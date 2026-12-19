# TailSON architecture

```
 Windows sender                                         Android receiver
 ┌──────────────────────────────┐                       ┌──────────────────────────────┐
 │ apps (browser, Spotify, ...) │                       │                              │
 │        │ render             │                       │                              │
 │        ▼                     │                       │                              │
 │ WASAPI process loopback      │                       │                              │
 │ (excludes TailSON itself)│                       │                              │
 │        │ capture thread      │                       │                              │
 │        ▼                     │                       │                              │
 │ CaptureFifo (drift control)  │                       │                              │
 │        │ audio callback      │   UDP 11000 inside    │                              │
 │        ▼                     │   the WireGuard tunnel │                              │
 │ SonobusAudioProcessor        │──── (Tailscale) ─────▶│ AOO sink: jitter buffer 250ms│
 │  input group (stereo)        │   PCM16 / Opus        │  reorder, resend, resample   │
 │  → AOO source per peer       │                       │        ▼                     │
 └──────────────────────────────┘                       │ per-peer gain/mute → mix     │
                                                        │        ▼                     │
                                                        │ Oboe/AAudio → Bluetooth A2DP │
                                                        └──────────────────────────────┘
```

Every instance can send and receive. Multiple senders are mixed by the existing SonoBus per-peer mixer.

## Components

| Component | File | Notes |
|---|---|---|
| Audio engine | `Source/SonobusPluginProcessor.*` (upstream) | unchanged core; hooks marked `TailSON` |
| System capture | `Source/tailsoncale/SystemAudioCapture.*` | WASAPI loopback thread, event driven, OS does format/SRC conversion (`AUTOCONVERTPCM`) to the engine sample rate |
| Capture → callback bridge | `Source/tailsoncale/CaptureFifo.h` | lock-free SPSC ring. Capture runs on the *render* device clock, the callback on the *selected* device clock; a smoothed proportional controller varies the read ratio by ≤ ±0.2 % (linear interpolation) to hold 40 ms plus one audio block. Android starts at 20 ms plus one audio block and raises the margin to 40 ms after an underrun |
| Tailscale | `Source/tailsoncale/TailscaleStatus.*` | runs the installed client's `tailscale status --json`; reports backend state, peers, online, *direct* (`CurAddr` set) vs *relay (DERP)*; MagicDNS via normal `getaddrinfo` |
| Approval | `SonobusAudioProcessor::{is,add,remove}ApprovedAddress`, `getPendingApprovalAddresses` | allow-list in `GlobalState.xml`. In standalone tailnet mode, DevicePolicy checks approvals before audio and tracks output trust separately. An unknown invite is listed as pending |
| Auto-reconnect | `Source/tailsoncale/AutoReconnect.*` (pure policy) + `SonobusAudioProcessor::tsAutoReconnectTick` (1 s message-thread timer) | per-address `auto` flag on the approved entry (set by Connect, cleared by Disconnect/Revoke). Each peer records when it last answered a SonoBus ping (`tsLastHeardMs`), counts returns after ≥ 7 s silence (`tsResumeCount`) and whether the aoo session is up (`tsSessionUp`). A stream-specific AOO ping after a gap cancels a pending disconnect. A fresh handshake cancels a pending retry. Stale peers that only answer generic pings are re-invited |
| UI | `Source/tailsoncale/SimpleMainView.*` (default overlay over the SonoBus editor; **Advanced** ↔ **Simple view**) and `TailnetView.*` (its Devices tab) | Tailscale state, capture toggle, per-peer volume/mute/disconnect + live stats, approvals, master volume, device list, connect, manual add |

| Device roles / presence | `Source/tailsoncale/Presence.*` (pure: claims, presence table, join decision) + `SonobusAudioProcessor::tsRolesTick` (1 s, after auto-reconnect) and `tsHandlePresence` (network thread) | every 3 s the app sends `/sb/tsq` (OSC, JSON string) from its SonoBus UDP socket to known tailnet devices (tailscale status peers, presence table, approved addresses); TailSON instances answer `/sb/tsr`. The output holds a claim (wall-clock ms, random device id); an output steps down only for a fresh, directly heard, trusted output with a newer claim. A joined device picks the fresh trusted device answering as output with the newest claim, connects to it with the normal SonoBus invite + approval path, and marks it auto-reconnect. While output or joined, audio is sent only to the join target |

## Key decisions

* **No VPN code.** Tailscale provides addressing, NAT traversal and WireGuard encryption; TailSON only talks UDP to `100.x.y.z:11000`. No API keys, no control-plane calls.
* **No central server.** SonoBus' group server is not used; peers connect directly by Tailscale IP / MagicDNS name.
* **Fixed port 11000** in the standalone app so a device is addressable by name alone (configurable via SonoBus' "use specific UDP port").
* **Music first defaults**: PCM 16-bit, 250 ms jitter buffer, buffer mode *Auto* (grows one audio block on dropouts, shrinks back after 10 s without drops, never below the chosen value `tsBufferFloorMs`). The simple screen's **Delay** choice (250 / 150 / 80 ms) sets this value on the listening device via `SonobusAudioProcessor::setReceiveBufferMs`. Effects (EQ, gate, compressor) are off by default as in upstream.
* **Feedback-loop prevention**: process loopback in *exclude target process tree* mode — audio TailSON plays is never re-captured. Fallback endpoint loopback (pre-2004 Windows) cannot exclude it; the UI shows a warning.
* **Captured audio replaces the hardware input** and is never monitored locally (it is already audible on the PC). Microphone capture is therefore not active while sharing system audio.
* **Upstream mergeability**: new code in its own folder; upstream files edited minimally.

## Threads

| Thread | Work |
|---|---|
| capture thread (Windows) | `GetBuffer` loop, int16→float if needed, `CaptureFifo::write` |
| audio callback | `CaptureFifo::read` → input buffer → existing SonoBus pipeline |
| SonoBus send/recv threads | upstream (AOO network I/O) |
| message thread | UI; Tailscale CLI and DNS run on short-lived background threads |

## Streaming and statistics (0.7.5)

The sender evaluates the final per-peer system mix. Two seconds at or below a peak of 1e-7 enter a clock-only mode in the bundled AOO source. A null pointer and zero frames advance the timer without queuing encoded audio. This keeps stream pings active. On wake, a silent codec block absorbs the receiver fade-in before the first live samples. The user can opt out globally.

Statistics update while visible. Endpoint byte totals include UDP overhead and control messages since the endpoint was created. Lost and skipped blocks are separate AOO events. Session age starts at the first handshake for the peer and recoveries count returns after a silent gap. The displayed sample rate belongs to the local engine.

## Latency diagnostics (0.7.6)

The existing two OSC ping reply timestamps are followed by optional timing data on approved TailSON sessions. Earlier clients ignore the extra fields. A 0.7.6 peer needs these fields to populate its graph. Capture queue depth is sampled before the audio callback consumes it. The codec estimate includes half a codec frame and a 2.5 ms allowance for Opus. The output contribution is one local playback block. The receive buffer is the configured peer buffer with a one-block minimum.

The remote reply time provides a fourth timestamp. The network estimate uses the lowest-RTT clock-offset sample over a 15-second interval, assuming symmetric delay for that exchange. Routing asymmetry and clock drift can bias the result. Samples expire after 60 seconds. The current number disappears after 6 seconds without an update. RTT jitter is the average absolute change between consecutive round trips. After three samples, jitter at 10 ms or above marks a variable link. Jitter at 30 ms or above, observed local losses or a gap longer than 5 seconds marks it unstable.

Manual RTT uses the initiating audio callback's sample clock. A separate mono AOO path sends three short 1 kHz pulses and receives their echoes. It does not mix them into the speakers. The result includes both diagnostic buffers and excludes physical capture and playback. A timeout or sample rate change invalidates incomplete measurements.
