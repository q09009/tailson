# TailSON

**One tailnet. One headset. All your devices.**

> *"son why are you still switching bluetooth devices 😭😭😭😭"*

That's where the name comes from: **Tail**scale + **SON**oBus, and the son who keeps re-pairing his earbuds every time he moves from the PC to the phone. Not anymore.

TailSON streams the system audio of your devices over your own [Tailscale](https://tailscale.com/) network to the one device your headphones are connected to. Galaxy Buds paired with your phone, music playing on your desktop, a video on your laptop — you hear all of it on the Buds without re-pairing anything. Several devices can play at once; they are mixed together.

It is a free, GPL-licensed fork of [SonoBus](https://github.com/sonosaurus/sonobus) (base: 1.7.2) and reuses its audio engine (AOO transport, PCM/Opus, jitter buffer, packet-loss handling, per-peer mixing).

* No accounts, no ads, no subscriptions, no telemetry, no central server.
* Audio goes device-to-device inside your tailnet (WireGuard-encrypted by Tailscale).
* Devices must be **approved** before they can connect.
* Only system audio is shared — the microphone is never opened or sent.

## Status

| | Windows 10/11 | Android |
|---|---|---|
| Share system audio | ✅ WASAPI process loopback (does not re-capture its own output) | ✅ Android 10+, media/game audio of apps that allow capture (consent each time sharing starts; some apps and patched builds block it) |
| Receive & play (incl. Bluetooth) | ✅ | ✅ verified (Windows → Android → Galaxy Buds) |
| Find other devices | ✅ via `tailscale status` + presence | ✅ on the same Wi-Fi, through devices it has met or that others know (otherwise first time: add one by IP) |
| Tray / start with Windows | ✅ | — (foreground service notification) |
| Switch output when headphones connect | 🟡 implemented, not yet tested with real earbuds | 🟡 same |

Linux sender: experimental. macOS / iOS: not yet. Read [docs/KNOWN_LIMITATIONS.md](docs/KNOWN_LIMITATIONS.md) before use, and [docs/TESTING.md](docs/TESTING.md) for what has and has not been tested.

## Quick start

1. Install Tailscale on every device and log in to the same tailnet.
2. Install TailSON on every device. It listens on UDP **11000** (Tailscale IPv4 on Windows, Linux and Android).
3. On the device you listen on (e.g. the phone with the earbuds) tick **Use this device as the output**. Confirm a new output on each device that should follow it.
4. On every computer (or Android 10+ phone) you want to hear, press **Join** (a phone asks for screen/audio capture consent — choose the whole screen; only audio is sent). On the sender, approve the output once, including after upgrading from 0.7.2. The output asks once *"X wants to join"* → **Allow**. Approvals persist across restarts.
5. Play something on the joined devices.

The home screen lists the devices on your tailnet with their role (Output / Joined / TailSON open / Online / Offline). On the output, joined devices get a volume slider and mute. **Settings** has manual add by IP / MagicDNS name, approvals, auto-reconnect, automatic output switching, theme, audio settings and **Advanced** (the full SonoBus mixer).

On Android 0.7.7, TailSON pauses discovery and reconnects on mobile, metered or unknown networks until you press **Join** or select **Use this device as output**. A session you started manually stays active when switching from Wi-Fi to mobile data. To stop, leave or turn off output. Automatic headphone switching and roles restored at startup only work on confirmed unmetered Wi-Fi or Ethernet. A VPN can hide the network type. Update both endpoints so the sender also stops audio when the receiver goes silent.

On Android 0.7.8, allow notifications for a warning when a manual session switches from Wi-Fi to cellular. Tap the warning to return to TailSON. Audio continues until you leave or disable output. If the active network hides its transport for three seconds, TailSON warns that mobile data may be in use.

The Android header shows network type and estimated session usage on mobile, metered and unidentified networks. **Statistics** shows the running total, a reset button and a session warning (100 MB by default, adjustable or off). This counts TailSON UDP traffic in both directions, including control packets. Network changes are sampled about once a second. VPN overhead, traffic outside TailSON and carrier accounting can differ. A warning does not stop playback.

In Android **Settings**, enable **Mute when headphones disconnect** to mute incoming audio if Android reports a noisy route change or TailSON detects a disconnect. Unmute manually when ready. Devices can route sound to a speaker before delivering the event, so keep media volume low when testing.

Update both devices for receive-state synchronization. A muted or stopped output asks the sender to pause audio. A small amount of control traffic continues. Before approval, TailSON only advertises a generic name and the output claim needed to request approval. A device address or name may still be visible through Tailscale.

Open **Statistics** to see traffic per device. Rates include control traffic, so a silent connection can still show a small transfer. The output remembers each approved device's volume and mute. Revoking the device removes these preferences.

With both devices on 0.7.6 or later, **Statistics** shows a rolling 60-second estimate of one-way app delay. It includes the capture queue, codec framing, network, receive buffer and one output block. Choose **Measure audio RTT** to average three round trips through the audio engine. The test uses a dedicated signal and requires no microphone. Neither figure includes the Bluetooth headset or the time sound takes to reach your ears.

After two seconds of digital silence, TailSON keeps the session alive and pauses audio packets. Disable **Settings → Pause audio transmission during silence** to stream continuously.

Defaults are tuned for music: stereo 48 kHz, PCM 16-bit, 250 ms jitter buffer that grows on dropouts (150 / 80 ms presets for less delay). Choose Opus (128–256 kbps/ch) when the link is a DERP relay or mobile data.

## Docs

* [Build](docs/BUILD.md) · [Architecture](docs/ARCHITECTURE.md) · [Upstream analysis](docs/UPSTREAM_ANALYSIS.md) · [Roadmap](docs/ROADMAP.md) · [Testing](docs/TESTING.md) · [Known limitations](docs/KNOWN_LIMITATIONS.md) · [Changelog](CHANGELOG.md)
* Original SonoBus README: [docs/SONOBUS_README.md](docs/SONOBUS_README.md)

## License

GPL-3.0-or-later with the SonoBus app-store exception (`LICENSE`, `LICENSE_EXCEPTION`). Third-party components: [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
TailSON is not affiliated with Tailscale Inc. or Sonosaurus LLC. "Tailscale" is a trademark of Tailscale Inc.
