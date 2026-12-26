// SPDX-License-Identifier: GPLv3-or-later
// TailSON - finds TailSON devices on the same local network (Wi-Fi) and learns their Tailscale address.
//
// Android: NSD / mDNS (NearbyDevices.java). Phones cannot list the tailnet, so this is how two phones
//          that never met find each other at home. The addresses found are only queried with the usual
//          presence message over Tailscale; a device that answers is remembered like any other.
// Other platforms: not used (the tailscale CLI lists the tailnet).

#pragma once

#include <JuceHeader.h>

namespace tailsoncale {

struct LanDiscovery
{
    static bool isSupported();
    static void captureNotice(bool);
    static bool notificationSettings(bool open = false);
    inline static std::atomic<bool> noisy { false };
    enum Network { unknown, wifi, ethernet, cellular, metered, offline };
    // Android has no Tailscale CLI. A bound local tunnel is not proof that a
    // particular peer is online. Never show a stale binding as usable offline.
    enum class TunnelState { offline, paused, waiting, connected };
    static TunnelState tunnelState(Network link, bool paused, bool bound)
    {
        if (link == offline) return TunnelState::offline;
        if (paused) return TunnelState::paused;
        return bound ? TunnelState::connected : TunnelState::waiting;
    }

    static Network network(bool manualSession, bool canPrompt, int warningMB);

    /** Message thread, every few seconds. Starts announcing this device / searching on first use and
        returns the Tailscale addresses of TailSON devices seen on the local network. */
    static juce::StringArray poll (int port);

    /** Stops announcing and searching. */
    static void stop();

    /** One address per line -> unique Tailscale IPv4 / IPv6 addresses (anything else dropped). */
    static juce::StringArray parseAddresses (const juce::String& lines);
};

} // namespace tailsoncale
