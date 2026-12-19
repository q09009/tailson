// SPDX-License-Identifier: GPLv3-or-later
#pragma once
#include "TailscaleStatus.h"

namespace tailsoncale {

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

    static bool canSend (bool roleAllows, bool masterMuted, bool peerEnabled)
    {
        return roleAllows && ! masterMuted && peerEnabled;
    }

    static bool connected (bool confirmed, double lastHeard, double now, double timeout)
    {
        return confirmed && now - lastHeard < timeout;
    }
};

} // namespace tailsoncale
