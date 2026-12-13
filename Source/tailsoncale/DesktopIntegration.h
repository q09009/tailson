// SPDX-License-Identifier: GPLv3-or-later
// TailSON - desktop integration helpers (start with Windows).
// Header-only so the Android/mobile project does not need another source file.

#pragma once

#include <JuceHeader.h>

namespace tailsoncale {

/** Start TailSON (hidden in the tray) when the user signs in to Windows.
    Uses the per-user HKCU Run key, so no administrator rights are needed. The registry
    value itself is the source of truth, so the toggle always shows the real state. */
struct LaunchAtLogin
{
    static constexpr const char* trayArgument = "--tray";

    static bool isSupported()
    {
       #if JUCE_WINDOWS
        return true;
       #else
        return false;
       #endif
    }

    static bool isEnabled()
    {
       #if JUCE_WINDOWS
        return ::juce::WindowsRegistry::valueExists (key());
       #else
        return false;
       #endif
    }

    static bool setEnabled (bool shouldBeEnabled)
    {
       #if JUCE_WINDOWS
        if (shouldBeEnabled)
            return ::juce::WindowsRegistry::setValue (key(), command());
        if (::juce::WindowsRegistry::valueExists (key()))
            ::juce::WindowsRegistry::deleteValue (key());
        return ! ::juce::WindowsRegistry::valueExists (key());
       #else
        ::juce::ignoreUnused (shouldBeEnabled);
        return false;
       #endif
    }

    /** if enabled, points the entry at the currently running executable (the app may have been moved
        or renamed); an entry from before the rename to TailSON is moved over */
    static void refreshPathIfEnabled()
    {
       #if JUCE_WINDOWS
        if (::juce::WindowsRegistry::valueExists (legacyKey()))
        {
            ::juce::WindowsRegistry::deleteValue (legacyKey());
            ::juce::WindowsRegistry::setValue (key(), command());
        }
        if (isEnabled() && ::juce::WindowsRegistry::getValue (key()) != command())
            ::juce::WindowsRegistry::setValue (key(), command());
       #endif
    }

private:
   #if JUCE_WINDOWS
    static ::juce::String key()
    {
        return "HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Run\\TailSON";
    }

    static ::juce::String legacyKey()
    {
        return "HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Run\\TailSONcale";
    }

    static ::juce::String command()
    {
        auto exe = ::juce::File::getSpecialLocation (::juce::File::currentExecutableFile).getFullPathName();
        return "\"" + exe + "\" " + trayArgument;
    }
   #endif
};

} // namespace tailsoncale
