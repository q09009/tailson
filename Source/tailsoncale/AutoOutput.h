// SPDX-License-Identifier: GPLv3-or-later
// TailSONcale - automatic output switching. Pure logic (no engine, no OS calls).
//
// The device where headphones / earbuds get connected becomes the output (it claims output with the
// normal presence claim, so the previous output steps down and joined devices follow). When the
// headphones go away again, a device that became the output this way gives the output role up.
// Only connect / disconnect *events* act: headphones that are already connected when the app starts
// never take the output away from another device.

#pragma once

namespace tailsoncale {

/** Debounces the polled "headphones connected" state and reports changes. */
class HeadphoneTransitions
{
public:
    enum class Event { None, Connected, Disconnected };

    /** readings that must agree before a change counts (one reading every ~2 s) */
    static constexpr int stableReadings = 2;

    Event update (bool headphonesNow)
    {
        if (! initialised)
        {
            initialised = true;
            stable = headphonesNow;
            return Event::None;
        }

        if (headphonesNow == stable)
        {
            count = 0;
            return Event::None;
        }

        if (++count < stableReadings)
            return Event::None;

        count = 0;
        stable = headphonesNow;
        return stable ? Event::Connected : Event::Disconnected;
    }

    bool connected() const { return stable; }

private:
    bool initialised = false;
    bool stable = false;
    int count = 0;
};

struct AutoOutputState
{
    bool autoClaimed = false;   // this device became the output because headphones were connected
    bool rejoinAfter = false;   // it was sharing its audio before and should go back to that afterwards
};

enum class AutoOutputAction { None, ClaimOutput, ReleaseOutput, ReleaseOutputAndRejoin };

/** What to do after a headphone event. canRejoin: this platform can start sharing again without
    asking the user (not Android, where sharing needs the system consent screen every time). */
inline AutoOutputAction decideAutoOutput (HeadphoneTransitions::Event event, bool autoEnabled, bool isOutput,
                                          bool isJoined, bool canRejoin, AutoOutputState& state)
{
    using Event = HeadphoneTransitions::Event;

    if (event == Event::Connected)
    {
        if (! autoEnabled || isOutput) return AutoOutputAction::None;
        state.autoClaimed = true;
        state.rejoinAfter = isJoined && canRejoin;
        return AutoOutputAction::ClaimOutput;
    }

    if (event == Event::Disconnected)
    {
        if (! autoEnabled || ! isOutput || ! state.autoClaimed) return AutoOutputAction::None;
        const bool rejoin = state.rejoinAfter;
        state = {};
        return rejoin ? AutoOutputAction::ReleaseOutputAndRejoin : AutoOutputAction::ReleaseOutput;
    }

    return AutoOutputAction::None;
}

/** Another device claimed output and this one stepped down. Returns true if it should share its audio again. */
inline bool autoOutputSteppedDown (AutoOutputState& state)
{
    const bool rejoin = state.autoClaimed && state.rejoinAfter;
    state = {};
    return rejoin;
}

} // namespace tailsoncale
