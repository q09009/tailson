// SPDX-License-Identifier: GPLv3-or-later
// TailSON - simple main screen shown instead of the SonoBus collaboration UI.
//
// Home: "This device" card (use as output / join), the devices on the tailnet with their role,
// per-device volume and mute for devices playing here, and a one-time approval popup.
// Settings: the Tailnet panel (manual add, approvals, auto-reconnect), audio settings and the
// full SonoBus mixer ("Advanced").
// Every value shown is read from the running engine, the presence protocol or tailscaled.

#pragma once

#include <JuceHeader.h>
#include <set>
#include <map>
#include "TailscaleStatus.h"
#include "Theme.h"
#include "LatencyDiagnostics.h"

class SonobusAudioProcessor;

namespace tailsoncale {

class TailnetView;

class SimpleMainView : public Component, private ::juce::Timer, private ::juce::DarkModeSettingListener
{
public:
    explicit SimpleMainView (SonobusAudioProcessor& p);
    ~SimpleMainView() override;

    void paint (::juce::Graphics& g) override;
    void resized() override;
    void visibilityChanged() override;

    std::function<void()> onShowAdvanced;
    std::function<void()> onShowSettings;

private:
    enum class Page { Home, Settings, Stats };
    void updateStats();
    struct CounterSample { double ms; int64_t sent, received; };
    std::map<::juce::String, CounterSample> counters;
    double lastStats = 0;
    ::juce::TextButton statsButton { TRANS ("Statistics") };
    ::juce::ToggleButton skipSilence { TRANS ("Pause audio transmission during silence") };
   #if JUCE_ANDROID
    ::juce::TextButton notifications;
    ::juce::ToggleButton protect { TRANS ("Mute when headphones disconnect") };
    ::juce::Label dataLabel, totalLabel;
    ::juce::ComboBox warning;
    ::juce::TextButton resetUsage { TRANS ("Reset total") };
   #endif
    ::juce::Viewport statsViewport;
    struct StatsList : public Component
    {
        struct Item {
            ::juce::String name, detail, state, tx, rx, txTotal, rxTotal;
            bool connected = false, outgoing = false, running = false;
            double result = 0;
            DelaySummary history;
            ::juce::StringArray values;
        };
        static constexpr int stride = 760;
        ::juce::OwnedArray<::juce::TextButton> buttons;
        void drawDelay (::juce::Graphics&, ::juce::Rectangle<int>, const Item&);
        ::juce::Array<Item> items;
        Palette colours = Palette::dark();
        void paint (::juce::Graphics&) override;
    } statsList;

    struct DeviceItem
    {
        ::juce::String address, name, status, headphones;
        ::juce::Colour dot;
        bool participant = false, mix = false, muted = false, canSend = false;
        int grants = 0, volume = 0;
        bool localMix = false;
        int peerIndex = -1;       // connected SonoBus peer, -1 if none
        int order = 0;            // sort: output, joined, running, online, offline
    };

    struct DeviceRow : public Component
    {
        ::juce::Label name, detail, headphones;
        int extraHeight = 0, detailHeight = 0;
        ::juce::Slider volume { ::juce::Slider::LinearHorizontal, ::juce::Slider::NoTextBox };
        ::juce::TextButton mute { TRANS ("Mute") };
        ::juce::Colour dot;
        bool hasControls = false, participant = false;
        ::juce::TextButton input { TRANS ("Input") }, output { TRANS ("Output") },
                           idle { TRANS ("Standby") }, access { "..." };
        const Palette* palette = nullptr;
        void paint (::juce::Graphics& g) override;
        void resized() override;
    };

    struct ApprovalPopup : public Component
    {
        ::juce::Label text, hint;
        ::juce::TextButton allow { TRANS ("Allow") }, deny { TRANS ("Deny") };
        const Palette* palette = nullptr;
        void paint (::juce::Graphics& g) override;
        void resized() override;
    };

    void timerCallback() override;
    void darkModeSettingChanged() override;
    void applyTheme();
    void applyColours();
    const Palette& pal() const { return laf.palette(); }
    void showPage (Page p);
    void refreshAll();
    void updateHeader();
    void updateThisDevice();
    void updateDevices();
    void updateApproval();
    void updateBufferBox();
    ::juce::Array<DeviceItem> collectDevices();
    ::juce::String nameForAddress (const ::juce::String& ip) const;
    ::juce::String peerAddress (int peerIndex) const;
    bool peerPlaying (int peerIndex) const;
    ::juce::String captureText() const;

    SonobusAudioProcessor& processor;
    TsLookAndFeel laf;   // declared before every child component so it outlives them
    bool darkTheme = true;
    Page page = Page::Home;
    TailnetStatus status;
    const bool hasTailscaleCli;

    ::juce::Label title, tsState;
    ::juce::TextButton settingsButton { TRANS ("Settings") };

    // ---- this device
    ::juce::Label deviceTitle, deviceName;
    ::juce::TextButton outputToggle { TRANS ("Output") }, inputButton { TRANS ("Input") },
                       idleButton { TRANS ("Standby") }, stopAllButton { TRANS ("Stop all") };
    ::juce::ToggleButton mobile { TRANS ("Allow standby on mobile data") };
    ::juce::TextButton joinButton { TRANS ("Join") };
    ::juce::Label roleStatus, qualityLabel;
    ::juce::Label masterLabel;
    ::juce::Slider masterSlider { ::juce::Slider::LinearHorizontal, ::juce::Slider::NoTextBox };
    ::juce::TextButton masterMute { TRANS ("Mute") };
    ::juce::Label bufferLabel;
    ::juce::ComboBox bufferBox;
    std::unique_ptr<::juce::AudioProcessorValueTreeState::SliderAttachment> masterAttachment;
    std::unique_ptr<::juce::AudioProcessorValueTreeState::ButtonAttachment> masterMuteAttachment;

    // ---- devices
    ::juce::Label devicesHeader, emptyLabel;
    ::juce::Viewport deviceViewport;
    Component deviceContainer;
    ::juce::OwnedArray<DeviceRow> deviceRows;
    ::juce::StringArray rowKeys;

    // ---- approval
    ApprovalPopup approval;
    ::juce::String approvalAddress, captureToken;
    bool approvingOutput = false, approvingCapture = false;
    std::set<::juce::String> declinedOutputs;
    std::set<::juce::String> deniedThisSession;

    // ---- settings page
    std::unique_ptr<TailnetView> tailnetView;
    ::juce::Label themeLabel;
    ::juce::ComboBox themeBox;
    ::juce::TextButton audioSettingsButton { TRANS ("Audio settings") }, advancedButton { TRANS ("Advanced (SonoBus mixer)") };

    ::juce::Rectangle<int> deviceCardBounds, chipBounds, avatarBounds;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SimpleMainView)
};

} // namespace tailsoncale
