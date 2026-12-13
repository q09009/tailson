// SPDX-License-Identifier: GPLv3-or-later
// TailSON never uses a hardware input (microphone): system audio capture is the only source.
// The device manager is opened output-only, also when a saved SonoBus setup still names an input.
// On Linux, ALSA outputs that go through a sound server get a minimum block size (see below).

#pragma once

#include <JuceHeader.h>

namespace tailsoncale {

// ALSA devices routed through PipeWire/PulseAudio are fed once per server quantum, which can be
// 2048 frames (e.g. the "Pro Audio" profile). JUCE's ALSA device uses 4 periods of the block size,
// so a 256-frame block (1024-frame buffer) is drained slower than real time: processBlock then runs
// at ~65% speed and the receivers hear audio alternating with silence. Returns the smallest block
// size that keeps such devices real-time, or 0 when no floor applies.
inline int soundServerMinimumBlockSize (const juce::String& deviceTypeName, const juce::String& outputDeviceName)
{
    if (deviceTypeName != "ALSA") return 0;
    const auto name = outputDeviceName.toLowerCase();
    const bool viaServer = name.contains ("pipewire") || name.contains ("pulse")
                        || name.startsWith ("default alsa output");
    return viaServer ? 1024 : 0;
}

#if JUCE_MODULE_AVAILABLE_juce_audio_devices
inline void applySoundServerBufferFloor (juce::AudioDeviceManager& dm)
{
    auto* type = dm.getCurrentDeviceTypeObject();
    if (type == nullptr) return;

    auto setup = dm.getAudioDeviceSetup();
    const auto floor = soundServerMinimumBlockSize (type->getTypeName(), setup.outputDeviceName);
    auto* device = dm.getCurrentAudioDevice();
    // ask once until the floor holds, so a device that refuses the size can't cause a reopen loop
    static juce::String lastAttempt;
    if (floor == 0 || device == nullptr || device->getCurrentBufferSizeSamples() >= floor)
    {
        lastAttempt.clear();
        return;
    }
    if (lastAttempt == setup.outputDeviceName) return;
    lastAttempt = setup.outputDeviceName;

    setup.bufferSize = floor;
    const auto err = dm.setAudioDeviceSetup (setup, true);
    if (err.isNotEmpty()) DBG ("TailSON: raising the sound server buffer size failed: " << err);
}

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
    if (err.isNotEmpty()) DBG ("TailSON: closing the hardware input failed: " << err);
}
#endif

} // namespace tailsoncale
