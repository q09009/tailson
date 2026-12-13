// SPDX-License-Identifier: GPLv3-or-later
// TailSONcale - what this device is playing to right now (headphones or not).
//
// Windows: the default playback device (MMDevice API). It counts as headphones when it is a
//          Bluetooth device or reports the Headphones / Headset form factor. USB DACs that report
//          "Speakers" are not recognised.
// Android: AudioManager.getDevices(): Bluetooth A2DP / LE audio, wired and USB headsets.
// Other platforms: not supported (supported == false).

#pragma once

#include <JuceHeader.h>

namespace tailsoncale {

struct LocalOutputState
{
    bool supported = false;          // this platform can tell
    bool headphones = false;         // headphones / earbuds are connected and used for output
    bool bluetooth = false;
    juce::String headphonesName;     // e.g. "Galaxy Buds2 Pro"
    juce::String defaultOutputName;  // Windows: default playback device as named by JUCE's WASAPI backend

    bool operator== (const LocalOutputState& o) const
    {
        return supported == o.supported && headphones == o.headphones && bluetooth == o.bluetooth
            && headphonesName == o.headphonesName && defaultOutputName == o.defaultOutputName;
    }
    bool operator!= (const LocalOutputState& o) const { return ! operator== (o); }
};

/** Message thread. Cheap (a few OS calls), meant to be polled every couple of seconds. */
LocalOutputState queryLocalOutput();

} // namespace tailsoncale
