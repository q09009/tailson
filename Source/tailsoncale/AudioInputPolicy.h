// SPDX-License-Identifier: GPLv3-or-later
// TailSONcale never uses a hardware input (microphone): system audio capture is the only source.
// The device manager is opened output-only, also when a saved SonoBus setup still names an input.

#pragma once

#include <JuceHeader.h>

namespace tailsoncale {

inline void closeHardwareInput (juce::AudioDeviceManager& dm)
{
    auto setup = dm.getAudioDeviceSetup();
    if (setup.inputChannels.isZero() && ! setup.useDefaultInputChannels
        && (setup.inputDeviceName.isEmpty() || setup.inputDeviceName == setup.outputDeviceName))
        return;

    setup.inputChannels.clear();
    setup.useDefaultInputChannels = false;
    // device types with one device for input and output keep the name, with no input channels
    if (auto* type = dm.getCurrentDeviceTypeObject())
        if (type->hasSeparateInputsAndOutputs()) setup.inputDeviceName = {};

    const auto err = dm.setAudioDeviceSetup (setup, true);
    if (err.isNotEmpty()) DBG ("TailSONcale: closing the hardware input failed: " << err);
}

} // namespace tailsoncale
