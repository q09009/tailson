// SPDX-License-Identifier: GPLv3-or-later
#pragma once
#include "TailscaleStatus.h"

namespace tailsoncale {

struct DataUsage
{
    // Count TailSON datagrams in both directions, including UDP/IP headers.
    // Only the message thread updates session state and drains pending bytes.
    std::atomic<bool> count { false };
    std::atomic<juce::int64> pending { 0 };
    juce::int64 session = 0, total = 0, saved = 0;
    bool active = false;
    int warned = 0;

    void add(int bytes) { if (count && bytes > 0) pending += bytes; }

    int update(bool manual, int thresholdMB)
    {
        const auto bytes = pending.exchange(0);
        total += bytes;
        if (manual && !active) { session = 0; warned = 0; }
        session += bytes;
        active = manual;
        if (!active || thresholdMB <= 0 || warned == thresholdMB
            || session < (juce::int64)thresholdMB * 1000000) return 0;
        warned = thresholdMB;
        return warned;
    }
};

// The processor guards this snapshot with mPresenceLock. Only explicit UI
// actions grant trust. Reconnect and discovery are readers of this policy.
struct DevicePolicy
{
    juce::StringArray approved, outputs, blocked;

    bool mayConnect (const juce::String& ip) const
    {
        return approved.contains (ip) && ! blocked.contains (ip);
    }

    bool approve (const juce::String& ip, bool output)
    {
        if (ip.isEmpty() || TailscaleStatus::transportAddress (ip) != ip || blocked.contains (ip)) return false;
        approved.addIfNotAlreadyThere (ip);
        if (output) outputs.addIfNotAlreadyThere (ip);
        return true;
    }

    bool mayRoute (const juce::String& ip, bool sharing, const juce::String& target) const
    {
        return sharing && ip == target && outputs.contains (ip) && mayConnect (ip);
    }

    static bool allowTraffic (bool unmeteredLocal, bool manual, bool joined, bool output)
    {
        return unmeteredLocal || (manual && (joined || output));
    }

    void revoke (const juce::String& ip)
    {
        approved.removeString (ip);
        outputs.removeString (ip);
    }

    void block (const juce::String& ip)
    {
        blocked.addIfNotAlreadyThere (ip);
        revoke (ip);
    }

    static bool retryReceive (bool want, int remoteInvite, juce::uint32 incoming,
                              juce::uint32 requested, juce::uint32 now)
    {
        if (now - requested < 2000u) return false;
        return (remoteInvite >= 0 && (remoteInvite != 0) != want)
            || (!want && incoming != 0 && now - incoming < 2500u);
    }

    static bool canReceive (bool output, bool masterMuted, bool peerEnabled,
                            bool unsafeRoute, juce::uint32 lastBlock, juce::uint32 now)
    {
        return output && !masterMuted && peerEnabled && !unsafeRoute
            && lastBlock != 0 && now - lastBlock < 1500u;
    }

    static bool canSend (bool roleAllows, bool masterMuted, bool peerEnabled)
    {
        return roleAllows && ! masterMuted && peerEnabled;
    }

    // Pause media before declaring the session lost. Keep the control
    // channel alive so a late reply can restart audio without a new invite.
    static constexpr double mediaTimeoutMs = 3200.0;
    static bool mediaReady (bool confirmed, double lastHeard, double now)
    {
        return confirmed && now >= lastHeard && now - lastHeard < mediaTimeoutMs;
    }

    static bool needsAudio (bool background, bool input, bool output, bool waking)
    {
        return !background || input || output || waking;
    }

    static bool connected (bool confirmed, double lastHeard, double now, double timeout)
    {
        return confirmed && now - lastHeard < timeout;
    }
};

} // namespace tailsoncale
