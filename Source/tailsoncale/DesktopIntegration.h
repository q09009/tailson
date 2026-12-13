// SPDX-License-Identifier: GPLv3-or-later
// TailSON - desktop integration helpers (start with Windows, Linux desktop scale).
// Header-only so the Android/mobile project does not need another source file.

#pragma once

#include <JuceHeader.h>

#if JUCE_LINUX
 #include <dlfcn.h>
#endif

namespace tailsoncale {

/** Linux: follow the desktop's font DPI (KDE "Scale", GNOME "Large text"/fractional scaling).
    These are published as Xft.dpi in the X resource database, which JUCE ignores - it only
    rounds the monitor DPI, so at 125 % everything was drawn at 100 % and the text was tiny.
    libX11 is loaded at runtime like JUCE itself does. */
inline void applyLinuxDesktopScale()
{
   #if JUCE_LINUX && JUCE_MODULE_AVAILABLE_juce_gui_basics
    auto* x11 = dlopen ("libX11.so.6", RTLD_NOW | RTLD_LOCAL);
    if (x11 == nullptr) return;

    using OpenFn = void* (*) (const char*);
    using ResFn = char* (*) (void*);
    using CloseFn = int (*) (void*);
    auto openFn = (OpenFn) dlsym (x11, "XOpenDisplay");
    auto resFn = (ResFn) dlsym (x11, "XResourceManagerString");
    auto closeFn = (CloseFn) dlsym (x11, "XCloseDisplay");

    double dpi = 0.0;
    if (openFn && resFn && closeFn)
    {
        if (auto* display = openFn (nullptr))
        {
            if (auto* res = resFn (display))
                for (auto& line : ::juce::StringArray::fromLines (::juce::String::fromUTF8 (res)))
                    if (line.startsWith ("Xft.dpi:"))
                        dpi = line.fromFirstOccurrenceOf (":", false, false).trim().getDoubleValue();
            closeFn (display);
        }
    }
    dlclose (x11);

    if (dpi <= 96.0 || dpi > 96.0 * 4) return;

    double alreadyApplied = 1.0;
    if (auto* d = ::juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
        alreadyApplied = d->scale;

    const auto extra = (dpi / 96.0) / alreadyApplied;
    if (extra > 1.05)
        ::juce::Desktop::getInstance().setGlobalScaleFactor ((float) extra);
   #endif
}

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
