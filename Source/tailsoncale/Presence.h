// SPDX-License-Identifier: GPLv3-or-later
// TailSON - device roles on the tailnet. Pure logic (no engine, no network).
//
// Every TailSON instance answers a small presence query (/sb/tsq -> /sb/tsr, JSON payload) with
// its name, whether it is the output device and whether it has joined. One device in the tailnet is
// the output; turning output on creates a claim (time, device id) that is passed along in every
// query/reply, so an older output sees the newer claim and steps down. A joined device sends its
// audio to whichever device currently answers as the output.

#pragma once

#include <JuceHeader.h>
#include <map>

namespace tailsoncale {

struct OutputClaim
{
    juce::int64 timeMs = 0;   // wall clock (ms since epoch) when output was turned on; 0 = none
    juce::int64 id = 0;       // device id of the claimant (tie-break)

    bool isValid() const { return timeMs > 0; }
    bool newerThan (const OutputClaim& o) const { return timeMs != o.timeMs ? timeMs > o.timeMs : id > o.id; }
    bool operator== (const OutputClaim& o) const { return timeMs == o.timeMs && id == o.id; }
};

struct PresenceInfo
{
    juce::String name;
    juce::int64 deviceId = 0;
    bool isOutput = false;
    OutputClaim claim;          // this device's claim, valid while isOutput
    OutputClaim newestClaim;    // newest claim this device knows of (its own or someone else's)
    bool joined = false;
    bool canSend = false;       // this platform can capture and send its audio
    bool headphones = false;    // headphones / earbuds are connected to it
    juce::String headphonesName;
    bool autoOutput = false;    // it becomes the output when headphones get connected to it
    juce::StringArray peers;    // addresses of other TailSON devices it hears from (discovery)

    static constexpr int maxPeers = 24;

    juce::String toJson() const;
    juce::String discoveryJson() const
    {
        // Only a live output needs an identity for the approval handshake.
        PresenceInfo minimal;
        minimal.name = "TailSON";
        minimal.isOutput = isOutput;
        minimal.deviceId = isOutput ? deviceId : 0;
        if (isOutput) minimal.claim = claim;
        return minimal.toJson();
    }
    static bool fromJson (const juce::String& json, PresenceInfo& out);
};

class PresenceTable
{
public:
    /** a device that has not answered for this long is shown as not running */
    static constexpr double staleMs = 10000.0;
    /** entries not heard from for this long are dropped */
    static constexpr double forgetMs = 3600.0 * 1000.0;

    void update (const juce::String& address, const PresenceInfo& info, double nowMs);
    bool isRunning (const juce::String& address, double nowMs) const;
    bool get (const juce::String& address, PresenceInfo& out) const;

    /** fresh device answering as output with the newest claim, empty if none */
    juce::String currentOutput (double nowMs) const;

    /** newest claim anyone has told us about */
    OutputClaim newestClaim() const;

    juce::StringArray addresses() const;
    void forgetOld (double nowMs);
    void erase (const juce::String& address) { entries.erase (address); }
    PresenceTable trustedOutputs (const juce::StringArray& trusted, double nowMs) const;

private:
    struct Entry { PresenceInfo info; double lastSeenMs = 0; };
    std::map<juce::String, Entry> entries;
};

/** Claim for turning output on now: never older than a claim already seen (clock skew between devices). */
OutputClaim makeOutputClaim (juce::int64 nowWallMs, juce::int64 deviceId, const OutputClaim& newestSeen);

/** true if this output device must step down because someone claimed output later */
bool shouldStepDown (const OutputClaim& mine, const OutputClaim& newestSeen);

struct JoinDecision
{
    enum class Kind { Stay, Switch, Leave };
    Kind kind = Kind::Stay;
    juce::String target;      // for Switch
};

/** What a device should do with its join target. currentTarget = address it currently sends to (or empty). */
JoinDecision decideJoin (bool joined, bool isOutput, const juce::String& currentTarget,
                         const PresenceTable& table, double nowMs);

} // namespace tailsoncale
