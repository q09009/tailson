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
3. Press **Join** on each device. This opens a standby session. Select **Output** on the device you want to listen on and **Input** on each sender. Android 10+ asks for capture consent on the phone. Choose the whole screen. Only audio is sent.
4. Approve the output on each sender and allow each sender on the output. Play audio. Select **Standby** to stop sharing or listening while staying available. **Leave** also ends remote control.

### Control from one device (0.8.0)

Update both ends, join, and open **…** next to each peer. Verify its Tailscale IP before approving audio on both devices. On the sender, enable **Trust as audio destination** for the intended receiver. This allows the sender to follow that output automatically. An existing output approval still works.

On the device you want to control, grant the controller **Allow control of my input** and/or **Allow control of my output**. Both start off. Input control lets that peer start sharing your system audio with a trusted output. Windows can start without another prompt. Android displays a request to review on the phone and still requires system capture consent. Output control includes TailSON playback volume and mute. Switching directly between active roles requires both permissions.

From the controller, select a role in the remote row. The arrow shows the sender's selected destination. Check connection and playback status separately. **Stop all** requests standby on devices you can control and stops local audio. Offline or unauthorized peers may keep playing. Revoke control in **…**. Restarting restores membership in standby and preserves device approvals, remote grants and saved mixes. Older clients retain the original audio protocol and cannot be controlled remotely.

On Android 0.8.1, joined devices in background standby release the audio device while keeping remote control available. Check notification access in Settings to open Android's notification controls. If a destination stops responding, media pauses after about three seconds while the connection has more time to recover.

### Mobile data

On Android, standby traffic is blocked on cellular, metered and unknown networks by default. **Settings → Allow standby on mobile data** opts in to presence traffic. Remote starts remain disabled there. Remotely started audio stops on a switch to mobile. To use mobile audio, select **Input** or **Output** on the phone yourself. A manual session can continue across a Wi-Fi handoff. Enable notifications for warnings. **Leave** stops both audio and mobile standby traffic.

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
