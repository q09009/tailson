// SPDX-License-Identifier: GPLv3-or-later
#include "Presence.h"

namespace tailsoncale {

namespace {
    juce::var claimToVar (const OutputClaim& c)
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("t", c.timeMs);
        o->setProperty ("id", c.id);
        return juce::var (o);
    }

    OutputClaim claimFromVar (const juce::var& v)
    {
        OutputClaim c;
        if (v.isObject())
        {
            c.timeMs = (juce::int64) v.getProperty ("t", 0);
            c.id = (juce::int64) v.getProperty ("id", 0);
        }
        return c;
    }
}

juce::String PresenceInfo::toJson() const
{
    auto* o = new juce::DynamicObject();
    o->setProperty ("v", 1);
    o->setProperty ("name", name.substring (0, 64));
    o->setProperty ("dev", deviceId);
    o->setProperty ("out", isOutput);
    if (isOutput && claim.isValid()) o->setProperty ("claim", claimToVar (claim));
    if (newestClaim.isValid()) o->setProperty ("newest", claimToVar (newestClaim));
    o->setProperty ("joined", joined);
    o->setProperty ("send", canSend);
    if (headphones)
    {
        o->setProperty ("hp", true);
        if (headphonesName.isNotEmpty()) o->setProperty ("hpn", headphonesName.substring (0, 64));
    }
    o->setProperty ("auto", autoOutput);
    if (participating())
    {
        o->setProperty ("session", session);
        o->setProperty ("rev", revision);
        o->setProperty ("stamp", stamp);
        o->setProperty ("grants", grants);
        o->setProperty ("ready", remoteAvailable);
        if (pending) o->setProperty ("pending", true);
        if (joined) o->setProperty ("target", target);
        if (isOutput) {
            o->setProperty ("vol", volume);
            o->setProperty ("mute", muted);
        }
        if (request.id.isNotEmpty()) {
            o->setProperty ("rid", request.id);
            o->setProperty ("dest", request.session);
            o->setProperty ("base", request.revision);
            o->setProperty ("at", request.stamp);
            o->setProperty ("action", (int) request.action);
            o->setProperty ("value", request.value);
        }
        if (ack.isNotEmpty()) {
            o->setProperty ("ack", ack);
            o->setProperty ("result", (int) result);
        }
    }
    if (! peers.isEmpty())
    {
        juce::Array<juce::var> a;
        for (const auto& p : peers)
        {
            if (a.size() >= maxPeers) break;
            if (p.isNotEmpty() && p.length() <= 45) a.add (p);
        }
        o->setProperty ("peers", a);
    }
    return juce::JSON::toString (juce::var (o), true);
}

bool PresenceInfo::fromJson (const juce::String& json, PresenceInfo& out)
{
    juce::var v;
    if (json.length() > 4096 || juce::JSON::parse (json, v).failed() || ! v.isObject()) return false;
    if ((int) v.getProperty ("v", 0) < 1) return false;

    PresenceInfo p;
    p.name = v.getProperty ("name", {}).toString().substring (0, 64);
    p.deviceId = (juce::int64) v.getProperty ("dev", 0);
    p.isOutput = (bool) v.getProperty ("out", false);
    p.claim = claimFromVar (v.getProperty ("claim", {}));
    if (! p.isOutput) p.claim = {};
    p.newestClaim = claimFromVar (v.getProperty ("newest", {}));
    p.joined = (bool) v.getProperty ("joined", false);
    p.canSend = (bool) v.getProperty ("send", false);
    p.headphones = (bool) v.getProperty ("hp", false);
    if (p.headphones) p.headphonesName = v.getProperty ("hpn", {}).toString().substring (0, 64);
    p.autoOutput = (bool) v.getProperty ("auto", false);
    p.session = v.getProperty ("session", {}).toString().substring (0, 40);
    if (p.participating() && p.deviceId > 0)
    {
        p.revision = (int) v.getProperty ("rev", 0);
        p.stamp = (juce::int64) v.getProperty ("stamp", 0);
        p.grants = (int) v.getProperty ("grants", 0) & 3;
        p.remoteAvailable = (bool) v.getProperty ("ready", false);
        p.pending = (bool) v.getProperty ("pending", false);
        p.target = v.getProperty ("target", {}).toString().substring (0, 45);
        p.volume = juce::jlimit (0, 200, (int) v.getProperty ("vol", 100));
        p.muted = (bool) v.getProperty ("mute", false);
        p.request.id = v.getProperty ("rid", {}).toString().substring (0, 40);
        p.request.session = v.getProperty ("dest", {}).toString().substring (0, 40);
        p.request.revision = (int) v.getProperty ("base", 0);
        p.request.stamp = (juce::int64) v.getProperty ("at", 0);
        p.request.action = (ControlAction)(int) v.getProperty ("action", 0);
        p.request.value = (int) v.getProperty ("value", -1);
        p.ack = v.getProperty ("ack", {}).toString().substring (0, 40);
        p.result = (ControlResult)(int) v.getProperty ("result", 0);
    }
    else p.session.clear();
    const auto peersValue = v.getProperty ("peers", {});
    if (auto* a = peersValue.getArray())
        for (const auto& e : *a)
        {
            if (p.peers.size() >= maxPeers) break;
            const auto s = e.toString();
            if (e.isString() && s.isNotEmpty() && s.length() <= 45) p.peers.addIfNotAlreadyThere (s);
        }
    out = p;
    return true;
}

//==============================================================================
void PresenceTable::update (const juce::String& address, const PresenceInfo& info, double nowMs)
{
    auto& e = entries[address];
    e.info = info;
    e.lastSeenMs = nowMs;
}

bool PresenceTable::isRunning (const juce::String& address, double nowMs) const
{
    auto it = entries.find (address);
    return it != entries.end() && nowMs - it->second.lastSeenMs < staleMs;
}

bool PresenceTable::get (const juce::String& address, PresenceInfo& out) const
{
    auto it = entries.find (address);
    if (it == entries.end()) return false;
    out = it->second.info;
    return true;
}

juce::String PresenceTable::currentOutput (double nowMs) const
{
    juce::String best;
    OutputClaim bestClaim;
    for (const auto& [addr, e] : entries)
    {
        if (nowMs - e.lastSeenMs >= staleMs || ! e.info.isOutput) continue;
        if (best.isEmpty() || e.info.claim.newerThan (bestClaim))
        {
            best = addr;
            bestClaim = e.info.claim;
        }
    }
    return best;
}

PresenceTable PresenceTable::trustedOutputs (const juce::StringArray& trusted, double nowMs) const
{
    PresenceTable result;
    for (const auto& [addr, e] : entries)
    {
        if (! trusted.contains (addr) || ! isRunning (addr, nowMs)) continue;
        auto info = e.info;
        // Discovery gossip is not authority to move a stream or release an output.
        info.newestClaim = {};
        if (! info.claim.isValid() || info.claim.id != info.deviceId) info.isOutput = false;
        if (! info.isOutput) info.claim = {};
        result.update (addr, info, e.lastSeenMs);
    }
    return result;
}

OutputClaim PresenceTable::newestClaim() const
{
    OutputClaim n;
    for (const auto& [addr, e] : entries)
    {
        if (e.info.claim.newerThan (n)) n = e.info.claim;
        if (e.info.newestClaim.newerThan (n)) n = e.info.newestClaim;
    }
    return n;
}

juce::StringArray PresenceTable::addresses() const
{
    juce::StringArray a;
    for (const auto& [addr, e] : entries) a.add (addr);
    return a;
}

void PresenceTable::forgetOld (double nowMs)
{
    for (auto it = entries.begin(); it != entries.end();)
        it = (nowMs - it->second.lastSeenMs > forgetMs) ? entries.erase (it) : std::next (it);
}

//==============================================================================
OutputClaim makeOutputClaim (juce::int64 nowWallMs, juce::int64 deviceId, const OutputClaim& newestSeen)
{
    OutputClaim c;
    c.id = deviceId;
    c.timeMs = juce::jmax (nowWallMs, newestSeen.timeMs < std::numeric_limits<juce::int64>::max()
                                      ? newestSeen.timeMs + 1 : nowWallMs);
    return c;
}

bool shouldStepDown (const OutputClaim& mine, const OutputClaim& newestSeen)
{
    return mine.isValid() && newestSeen.id != mine.id && newestSeen.newerThan (mine);
}

JoinDecision decideJoin (bool joined, bool isOutput, const juce::String& currentTarget,
                         const PresenceTable& table, double nowMs)
{
    JoinDecision d;
    if (! joined || isOutput)
    {
        if (currentTarget.isNotEmpty()) d.kind = JoinDecision::Kind::Leave;
        return d;
    }

    const auto out = table.currentOutput (nowMs);
    if (out.isNotEmpty() && out != currentTarget)
    {
        d.kind = JoinDecision::Kind::Switch;
        d.target = out;
        return d;
    }

    // the target is still answering but is no longer the output
    PresenceInfo info;
    if (currentTarget.isNotEmpty() && table.isRunning (currentTarget, nowMs)
        && table.get (currentTarget, info) && ! info.isOutput)
        d.kind = JoinDecision::Kind::Leave;

    // otherwise keep the target, also while it is offline: auto-reconnect brings it back
    return d;
}

} // namespace tailsoncale
