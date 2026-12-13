// SPDX-License-Identifier: GPLv3-or-later
// TailSON - where the app keeps its settings.
// Windows (0.7.0+): %APPDATA%\TailSON. Earlier versions shared %APPDATA%\SonoBus with upstream SonoBus;
// those files are copied over once (the old folder is left alone, upstream SonoBus may still use it).
// Other platforms keep the upstream location so nothing is lost.

#pragma once

#include <JuceHeader.h>

namespace tailsoncale {

/** applicationName for PropertiesFile::Options (settings file and support folder) */
inline juce::String settingsAppName()
{
   #if JUCE_WINDOWS
    if (juce::JUCEApplicationBase::isStandaloneApp()) return "TailSON";
   #endif
    return "SonoBus";
}

/** one-time copy of %APPDATA%\SonoBus to %APPDATA%\TailSON; call before any settings are read */
inline void migrateSettingsFolder()
{
   #if JUCE_WINDOWS
    if (! juce::JUCEApplicationBase::isStandaloneApp()) return;

    const auto appData = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory);
    const auto newDir = appData.getChildFile ("TailSON");
    const auto oldDir = appData.getChildFile ("SonoBus");
    if (newDir.exists() || ! oldDir.isDirectory()) return;

    // copy into a temporary folder first so an interrupted copy is never taken as finished
    const auto tmp = appData.getChildFile ("TailSON.migrating");
    tmp.deleteRecursively();
    if (! oldDir.copyDirectoryTo (tmp)) { tmp.deleteRecursively(); return; }

    const auto oldSettings = tmp.getChildFile ("SonoBus.settings");
    if (oldSettings.existsAsFile()) oldSettings.moveFileTo (tmp.getChildFile ("TailSON.settings"));
    tmp.getChildFile ("SENTINEL").deleteFile(); // crash marker of a run that may still be going on

    if (! tmp.moveFileTo (newDir)) tmp.deleteRecursively();
   #endif
}

} // namespace tailsoncale
