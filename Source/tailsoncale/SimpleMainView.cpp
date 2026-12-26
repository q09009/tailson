// SPDX-License-Identifier: GPLv3-or-later
#include "SimpleMainView.h"
#include "TailnetView.h"
#include "../SonobusPluginProcessor.h"

namespace tailsoncale {

namespace {
    void styleLabel (juce::Label& l, float size, bool bold, juce::Colour c)
    {
        l.setFont (juce::Font (size, bold ? juce::Font::bold : juce::Font::plain));
        l.setColour (juce::Label::textColourId, c);
        l.setInterceptsMouseClicks (false, false);
        l.setMinimumHorizontalScale (0.75f);
    }

    int wrappedHeight (const juce::Label& label, int width)
    {
        if (label.getText().isEmpty() || width <= 12) return 0;
        juce::AttributedString text;
        text.append (label.getText(), label.getFont());
        text.setWordWrap (juce::AttributedString::WordWrap::byChar);
        juce::TextLayout layout;
        layout.createLayout (text, (float) (width - 12));
        return juce::jmax (20, layout.getNumLines() * (int) std::ceil (label.getFont().getHeight() + 3) + 4);
    }

    void styleSlider (juce::Slider& s)
    {
        s.setRange (0.0, 2.0, 0.0);
        s.setSkewFactor (0.5);
        s.setDoubleClickReturnValue (true, 1.0);
        s.setScrollWheelEnabled (false);
        s.textFromValueFunction = [] (double v) {
            return v <= 0.0001 ? juce::String ("-inf dB") : juce::String (juce::Decibels::gainToDecibels (v), 1) + " dB";
        };
        s.setPopupDisplayEnabled (true, false, nullptr);
    }

    juce::String separator()
    {
        return juce::String ("  ") + juce::String::charToString ((juce::juce_wchar) 0x00b7) + "  ";
    }

    juce::String initialsOf (const juce::String& name)
    {
        auto words = juce::StringArray::fromTokens (name.replaceCharacters ("-_.", "   "), " ", "");
        words.removeEmptyStrings();
        if (words.isEmpty()) return "?";
        juce::String s = words[0].substring (0, 1);
        if (words.size() > 1 && ! juce::CharacterFunctions::isDigit (words[1][0])) s << words[1].substring (0, 1);
        else if (words[0].length() > 1 && juce::CharacterFunctions::isLetter (words[0][1]) && words[0][0] < 0x80) s << words[0].substring (1, 2);
        return s.toUpperCase();
    }

    // round avatar with initials and an optional status dot at the bottom right
    void drawAvatar (juce::Graphics& g, juce::Rectangle<int> area, const juce::String& name, juce::Colour fill,
                     juce::Colour textCol, juce::Colour dot, juce::Colour ring)
    {
        auto a = area.toFloat();
        g.setColour (fill);
        g.fillEllipse (a);
        g.setColour (textCol);
        g.setFont (juce::Font (a.getHeight() * 0.38f, juce::Font::bold));
        g.drawText (initialsOf (name), area, juce::Justification::centred, false);
        if (! dot.isTransparent())
        {
            const float d = juce::jmax (9.0f, a.getHeight() * 0.3f);
            auto dr = juce::Rectangle<float> (d, d).withPosition (a.getRight() - d + 1.0f, a.getBottom() - d + 1.0f);
            g.setColour (ring);
            g.fillEllipse (dr.expanded (2.0f));
            g.setColour (dot);
            g.fillEllipse (dr);
        }
    }

    juce::String normalizeIp (juce::String ip)
    {
        return ip.startsWithIgnoreCase ("::ffff:") ? ip.substring (7) : ip;
    }

    struct BufferPreset { int id; const char* name; int ms; };
    const BufferPreset receiveBufferPresets[] = { { 1, "Stable", 250 }, { 2, "Balanced", 150 }, { 3, "Low", 80 } };
}

//==============================================================================
SimpleMainView::SimpleMainView (SonobusAudioProcessor& p)
    : processor (p), hasTailscaleCli (TailscaleStatus::findCli().isNotEmpty())
{
    setOpaque (true);
    setLookAndFeel (&laf);

    title.setText ("TailSON", juce::dontSendNotification);
    addAndMakeVisible (title);
    addAndMakeVisible (tsState);

    settingsButton.onClick = [this] { showPage (page == Page::Home ? Page::Settings : Page::Home); };
    addAndMakeVisible (settingsButton);
    statsButton.onClick = [this] { showPage (Page::Stats); };
    addAndMakeVisible (statsButton);
    statsViewport.setViewedComponent (&statsList, false);
    statsViewport.setScrollBarsShown (true, false);
    addChildComponent (statsViewport);
    skipSilence.setToggleState (processor.skipSilence(), juce::dontSendNotification);
    skipSilence.onClick = [this] { processor.setSkipSilence (skipSilence.getToggleState()); };
    addChildComponent (skipSilence);
   #if JUCE_ANDROID
    protect.setToggleState (processor.protectHeadphones(), juce::dontSendNotification);
    protect.onClick = [this] { processor.setProtectHeadphones (protect.getToggleState()); };
    dataLabel.setText (TRANS ("Session data warning"), juce::dontSendNotification);
    warning.addItem (TRANS ("Off"), 1);
    for (int mb : { 10, 50, 100, 250, 500, 1000 })
        warning.addItem (juce::String (mb) + " MB", mb + 1);
    warning.setSelectedId (processor.warningMB() + 1, juce::dontSendNotification);
    warning.onChange = [this] { processor.setWarningMB (warning.getSelectedId() - 1); };
    resetUsage.onClick = [this] { processor.resetDataTotal(); updateHeader(); };
    mobile.setToggleState (processor.mobileStandby(), juce::dontSendNotification);
    mobile.onClick = [this] { processor.setMobileStandby (mobile.getToggleState()); };
    notifications.onClick = [] { LanDiscovery::notificationSettings (true); };
    addChildComponent (notifications);
    addChildComponent (mobile);
    addChildComponent (protect);
    addChildComponent (dataLabel);
    addChildComponent (warning);
    addChildComponent (totalLabel);
    addChildComponent (resetUsage);
   #endif

    // ---- this device
    deviceTitle.setText (TRANS ("This device"), juce::dontSendNotification);
    addAndMakeVisible (deviceTitle);
    addAndMakeVisible (deviceName);

    outputToggle.onClick = [this] { processor.setOutputDeviceByUser (true); refreshAll(); };
    inputButton.onClick = [this] { processor.setInputDevice (true); refreshAll(); };
    idleButton.onClick = [this] { processor.standby(); refreshAll(); };
    stopAllButton.onClick = [this] { processor.stopAll(); refreshAll(); };
    for (auto* button : {&inputButton, &idleButton, &outputToggle, &stopAllButton})
        addAndMakeVisible (button);

    joinButton.onClick = [this] {
        declinedOutputs.clear();
        processor.setJoined (! processor.isJoined());
        refreshAll();
    };
    addAndMakeVisible (joinButton);

    addAndMakeVisible (roleStatus);
    addAndMakeVisible (qualityLabel);

    masterLabel.setText (TRANS ("Volume"), juce::dontSendNotification);
    addAndMakeVisible (masterLabel);
    styleSlider (masterSlider);
    masterSlider.setTooltip (TRANS ("Volume of everything played here"));
    addAndMakeVisible (masterSlider);
    masterMute.setClickingTogglesState (true);
    masterMute.setTooltip (TRANS ("Mute everything received from other devices"));
    addAndMakeVisible (masterMute);

    bufferLabel.setText (TRANS ("Delay"), juce::dontSendNotification);
    addAndMakeVisible (bufferLabel);
    for (const auto& preset : receiveBufferPresets)
        bufferBox.addItem (TRANS (preset.name) + " - " + juce::String (preset.ms) + " ms", preset.id);
    bufferBox.setTooltip (TRANS ("Receive buffer. Smaller = less delay, but a weak Wi-Fi connection may cause dropouts. "
                                 "It grows by itself on dropouts and comes back once stable."));
    bufferBox.onChange = [this] {
        for (const auto& preset : receiveBufferPresets)
            if (preset.id == bufferBox.getSelectedId())
                processor.setReceiveBufferMs ((float) preset.ms);
        updateBufferBox();
    };
    addAndMakeVisible (bufferBox);

    auto& vts = processor.getValueTreeState();
    masterAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (vts, SonobusAudioProcessor::paramWet, masterSlider);
    masterMuteAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (vts, SonobusAudioProcessor::paramMainRecvMute, masterMute);

    // ---- devices
    devicesHeader.setText (TRANS ("Devices"), juce::dontSendNotification);
    addAndMakeVisible (devicesHeader);
    emptyLabel.setJustificationType (juce::Justification::centred);
    addAndMakeVisible (emptyLabel);
    deviceViewport.setViewedComponent (&deviceContainer, false);
    deviceViewport.setScrollBarsShown (true, false);
    addAndMakeVisible (deviceViewport);

    // ---- settings page
    themeLabel.setText (TRANS ("Theme"), juce::dontSendNotification);
    addChildComponent (themeLabel);
    themeBox.addItem (TRANS ("Same as system"), 1 + (int) ThemeMode::System);
    themeBox.addItem (TRANS ("Dark"), 1 + (int) ThemeMode::Dark);
    themeBox.addItem (TRANS ("Light"), 1 + (int) ThemeMode::Light);
    themeBox.setSelectedId (1 + processor.getUiTheme(), juce::dontSendNotification);
    themeBox.onChange = [this] {
        processor.setUiTheme (themeBox.getSelectedId() - 1);
        applyTheme();
    };
    addChildComponent (themeBox);

    audioSettingsButton.setTooltip (TRANS ("Audio output device, sample rate and other settings"));
    audioSettingsButton.onClick = [this] { if (onShowSettings) onShowSettings(); };
    addChildComponent (audioSettingsButton);
    advancedButton.setTooltip (TRANS ("Show the full SonoBus mixer (codecs, buffers, effects, groups)"));
    advancedButton.onClick = [this] { if (onShowAdvanced) onShowAdvanced(); };
    addChildComponent (advancedButton);

    // ---- approval popup (on top of everything)
    approval.text.setJustificationType (juce::Justification::centred);
    approval.hint.setJustificationType (juce::Justification::centred);
    approval.allow.onClick = [this] {
        if (approvingCapture) {
            if (processor.captureRequest() == approvalAddress && captureToken == processor.captureRequestId()) processor.answerCapture (true);
        }
        else if (approvingOutput) processor.approveOutput (approvalAddress);
        else if (processor.getPendingApprovalAddresses().contains (approvalAddress))
            processor.approveJoinRequest (approvalAddress);
        approvalAddress.clear();
        updateApproval();
    };
    approval.deny.onClick = [this] {
        if (approvingCapture) {
            if (processor.captureRequest() == approvalAddress && captureToken == processor.captureRequestId()) processor.answerCapture (false);
        }
        else if (approvingOutput)
            declinedOutputs.insert (approvalAddress);
        else if (approvalAddress.isNotEmpty())
        {
            deniedThisSession.insert (approvalAddress);
            processor.clearPendingApproval (approvalAddress);
        }
        approvalAddress.clear();
        updateApproval();
    };
    for (auto* c : std::initializer_list<Component*> { &approval.text, &approval.hint, &approval.allow, &approval.deny })
        approval.addAndMakeVisible (c);
    addChildComponent (approval);

    juce::Desktop::getInstance().addDarkModeSettingListener (this);
    applyTheme();
    showPage (Page::Home);
    refreshAll();
}

SimpleMainView::~SimpleMainView()
{
    juce::Desktop::getInstance().removeDarkModeSettingListener (this);
    stopTimer();
    masterAttachment.reset();
    masterMuteAttachment.reset();
    setLookAndFeel (nullptr);
}

void SimpleMainView::darkModeSettingChanged()
{
    if (processor.getUiTheme() == (int) ThemeMode::System)
        applyTheme();
}

void SimpleMainView::applyTheme()
{
    darkTheme = themeIsDark ((ThemeMode) processor.getUiTheme());
    laf.setPalette (darkTheme ? Palette::dark() : Palette::light());
    applyColours();
    rowKeys.clear();   // rebuild device rows with the new colours
    sendLookAndFeelChange();
    refreshAll();
    repaint();
}

void SimpleMainView::applyColours()
{
    const auto& p = pal();
    styleLabel (title, 22.0f, true, p.text);
    styleLabel (tsState, 12.5f, false, p.dim);
   #if JUCE_ANDROID
    styleLabel (dataLabel, 13.5f, false, p.text);
    styleLabel (totalLabel, 13.0f, false, p.dim);
   #endif
    styleLabel (deviceName, 17.0f, true, p.text);
    styleLabel (deviceTitle, 12.5f, false, p.dim);
    styleLabel (roleStatus, 13.0f, false, p.dim);
    styleLabel (qualityLabel, 12.0f, false, p.dim);
    styleLabel (masterLabel, 13.5f, true, p.text);
    styleLabel (bufferLabel, 13.5f, true, p.text);
    styleLabel (devicesHeader, 13.0f, true, p.dim);
    styleLabel (emptyLabel, 13.0f, false, p.dim);
    styleLabel (themeLabel, 14.0f, true, p.text);
    statsList.colours = p;
    styleLabel (approval.text, 16.0f, true, p.text);
    styleLabel (approval.hint, 13.0f, false, p.dim);
    roleStatus.setMinimumHorizontalScale (1.0f);

    settingsButton.setColour (juce::TextButton::buttonColourId, page == Page::Home ? p.raised : p.accent);
    settingsButton.setColour (juce::TextButton::textColourOffId, page == Page::Home ? p.text : p.onAccent);
    for (auto* b : { &inputButton, &idleButton, &outputToggle }) {
        b->setColour (juce::TextButton::buttonOnColourId, p.accent);
        b->setColour (juce::TextButton::textColourOnId, p.onAccent);
    }
    joinButton.setColour (juce::TextButton::buttonColourId, p.accent);
    joinButton.setColour (juce::TextButton::textColourOffId, p.onAccent);
    joinButton.setColour (juce::TextButton::buttonOnColourId, p.danger);
    joinButton.setColour (juce::TextButton::textColourOnId, juce::Colours::white);
    masterMute.setColour (juce::TextButton::buttonOnColourId, p.danger);
    masterMute.setColour (juce::TextButton::textColourOnId, juce::Colours::white);
    approval.allow.setColour (juce::TextButton::buttonColourId, p.accent);
    approval.allow.setColour (juce::TextButton::textColourOffId, p.onAccent);
    approval.palette = &laf.palette();
}

void SimpleMainView::visibilityChanged()
{
    if (isVisible())
    {
        refreshAll();
        startTimerHz (4);
    }
    else
        stopTimer();
}

void SimpleMainView::timerCallback()
{
    if (! isShowing() || processor.appBackground()) return;
    refreshAll();
}

void SimpleMainView::refreshAll()
{
    status = processor.getTailnetStatus();
    updateHeader();
    updateThisDevice();
    if (page == Page::Home) updateDevices();
   #if JUCE_ANDROID
    if (page == Page::Settings)
        notifications.setButtonText (LanDiscovery::notificationSettings()
            ? TRANS ("Notifications on - manage") : TRANS ("Notifications off - open settings"));
   #endif
    if (page == Page::Stats) updateStats();
    updateApproval();
}

//==============================================================================
void SimpleMainView::paint (juce::Graphics& g)
{
    const auto& p = pal();
    g.fillAll (p.bg);

    // Tailscale status chip
    g.setColour (p.raised);
    g.fillRoundedRectangle (chipBounds.toFloat(), chipBounds.getHeight() * 0.5f);
   #if JUCE_ANDROID
    const auto state = LanDiscovery::tunnelState (processor.networkType(), processor.dataPaused(), processor.tunnelReady());
    auto c = state == LanDiscovery::TunnelState::connected ? p.ok
           : state == LanDiscovery::TunnelState::offline ? p.off : p.warn;
   #else
    auto c = status.isRunning() ? p.ok : (status.available ? p.warn : p.off);
   #endif
    drawDot (g, chipBounds.withWidth (chipBounds.getHeight()).translated (3, 0), c, 8);

    if (page == Page::Home)
    {
        drawCard (g, deviceCardBounds, p);
        const bool output = processor.isOutputDevice();
        const bool joined = processor.isInputDevice();
        drawAvatar (g, avatarBounds, processor.getDeviceName(), output || joined ? p.accent : p.raised,
                    output || joined ? p.onAccent : p.text, juce::Colours::transparentBlack, p.card);
    }
}

void SimpleMainView::resized()
{
    const int pad = getWidth() < 420 ? 12 : 18;
    auto r = getLocalBounds().reduced (pad, 12);

    auto top = r.removeFromTop (36);
    const int sw = juce::jmax (84, juce::Font (14.0f, juce::Font::bold).getStringWidth (settingsButton.getButtonText()) + 32);
    settingsButton.setBounds (top.removeFromRight (sw).withSizeKeepingCentre (sw, 32));
    if (page == Page::Home)
        statsButton.setBounds (top.removeFromRight (juce::jmin (98, top.getWidth() / 2)).reduced (4, 2));
    title.setBounds (top);
    r.removeFromTop (6);

    auto chip = r.removeFromTop (26);
    const int chipW = juce::jmin (chip.getWidth(), juce::Font (12.5f).getStringWidth (tsState.getText()) + 40);
    chipBounds = chip.withWidth (chipW);
    tsState.setBounds (chipBounds.withTrimmedLeft (24).withTrimmedRight (8));
    r.removeFromTop (14);

    approval.setBounds (getLocalBounds().withSizeKeepingCentre (juce::jmin (getWidth() - 24, 420), 168));

    if (page == Page::Stats)
    {
       #if JUCE_ANDROID
        auto alerts = r.removeFromTop (36);
        auto totals = r.removeFromTop (36);
        const int side = juce::jmin (124, alerts.getWidth() * 2 / 5);
        warning.setBounds (alerts.removeFromRight (side).reduced (0, 2));
        resetUsage.setBounds (totals.removeFromRight (side).reduced (0, 2));
        dataLabel.setBounds (alerts);
        totalLabel.setBounds (totals);
        r.removeFromTop (8);
       #endif
        statsViewport.setBounds (r);
        lastStats = 0;
        updateStats();
        return;
    }

    if (page == Page::Settings)
    {
        auto themeRow = r.removeFromTop (34);
        themeLabel.setBounds (themeRow.removeFromLeft (juce::jmin (140, themeRow.getWidth() / 3)));
        themeBox.setBounds (themeRow.removeFromLeft (juce::jmin (220, themeRow.getWidth())));
        skipSilence.setBounds (r.removeFromTop (34));
       #if JUCE_ANDROID
        notifications.setBounds (r.removeFromTop (36).reduced (0, 2));
        mobile.setBounds (r.removeFromTop (34));
        protect.setBounds (r.removeFromTop (34));
       #endif
        r.removeFromTop (6);
        auto bottom = r.removeFromBottom (40);
        const int w = (bottom.getWidth() - 10) / 2;
        audioSettingsButton.setBounds (bottom.removeFromLeft (w));
        advancedButton.setBounds (bottom.removeFromRight (w));
        r.removeFromBottom (12);
        if (tailnetView) tailnetView->setBounds (r);
        return;
    }

    const bool output = processor.isOutputDevice();
    const int statusH = juce::jlimit (22, 68, wrappedHeight (roleStatus, r.getWidth() - 32));
    const int cardH = 132 + statusH + (output ? 82 : 0) + (qualityLabel.getText().isNotEmpty() ? 20 : 0);
    const int headsetExtra = juce::jmax (0, wrappedHeight (deviceTitle, juce::jmax (88, r.getWidth() - 174)) - 20);
    deviceCardBounds = r.removeFromTop (cardH + headsetExtra);
    {
        auto c = deviceCardBounds.reduced (16, 16);
        auto head = c.removeFromTop (44 + headsetExtra);
        avatarBounds = head.removeFromLeft (44).withHeight (44);
        head.removeFromLeft (12);
        joinButton.setBounds (head.removeFromRight (84).withHeight (38));
        deviceName.setBounds (head.removeFromTop (24));
        deviceTitle.setBounds (head);
        c.removeFromTop (10);
        auto roles = c.removeFromTop (36);
        const int width = roles.getWidth() / 3;
        inputButton.setBounds (roles.removeFromLeft (width).reduced (2, 0));
        idleButton.setBounds (roles.removeFromLeft (width).reduced (2, 0));
        outputToggle.setBounds (roles.reduced (2, 0));
        c.removeFromTop (8);
        roleStatus.setBounds (c.removeFromTop (statusH));
        if (qualityLabel.getText().isNotEmpty()) qualityLabel.setBounds (c.removeFromTop (20));
        if (output)
        {
            c.removeFromTop (10);
            auto vol = c.removeFromTop (32);
            masterMute.setBounds (vol.removeFromRight (80));
            vol.removeFromRight (8);
            masterLabel.setBounds (vol.removeFromLeft (64));
            masterSlider.setBounds (vol);
            c.removeFromTop (8);
            auto buf = c.removeFromTop (32);
            bufferLabel.setBounds (buf.removeFromLeft (64));
            bufferBox.setBounds (buf.removeFromLeft (juce::jmin (240, buf.getWidth())));
        }
    }
    r.removeFromTop (10);
    auto caption = r.removeFromTop (34);
    stopAllButton.setBounds (caption.removeFromRight (104));
    devicesHeader.setBounds (caption);
    r.removeFromTop (6);
    deviceViewport.setBounds (r);
    emptyLabel.setBounds (r.withHeight (juce::jmin (r.getHeight(), 80)));

    const int w = deviceViewport.getMaximumVisibleWidth();
    int y = 0;
    for (auto* row : deviceRows)
    {
        row->extraHeight = wrappedHeight (row->headphones, w - 24);
        row->detailHeight = juce::jmax (0, wrappedHeight (row->detail, w - 74) - 18);
        const int h = (row->hasControls ? 104 : 64) + (row->participant ? 44 : 0) + row->extraHeight + row->detailHeight;
        row->setBounds (0, y, w, h);
        y += h + 8;
    }
    deviceContainer.setSize (w, juce::jmax (1, y));
}

void SimpleMainView::showPage (Page p)
{
    page = p;
    const bool home = (p == Page::Home);
    settingsButton.setButtonText (home ? TRANS ("Settings") : TRANS ("Done"));

    for (auto* c : std::initializer_list<Component*> { &deviceTitle, &deviceName, &outputToggle, &inputButton, &idleButton, &stopAllButton, &joinButton, &roleStatus,
                                                         &qualityLabel, &masterLabel, &masterSlider, &masterMute, &bufferLabel,
                                                         &bufferBox, &devicesHeader, &emptyLabel, &deviceViewport })
        c->setVisible (home);

    const bool settings = p == Page::Settings;
    title.setText (p == Page::Stats ? TRANS ("Statistics") : juce::String ("TailSON"), juce::dontSendNotification);
    statsButton.setVisible (home);
    statsViewport.setVisible (p == Page::Stats);
    skipSilence.setVisible (settings);
   #if JUCE_ANDROID
    notifications.setVisible (settings);
    mobile.setVisible (settings);
    protect.setVisible (settings);
    warning.setVisible (p == Page::Stats);
    dataLabel.setVisible (p == Page::Stats);
    totalLabel.setVisible (p == Page::Stats);
    resetUsage.setVisible (p == Page::Stats);
   #endif
    counters.clear();
    if (settings && tailnetView == nullptr)
    {
        tailnetView = std::make_unique<TailnetView> (processor, true);
        addChildComponent (*tailnetView);
    }
    if (tailnetView) tailnetView->setVisible (settings);
    themeLabel.setVisible (settings);
    themeBox.setVisible (settings);
    settingsButton.setColour (juce::TextButton::buttonColourId, home ? pal().raised : pal().accent);
    settingsButton.setColour (juce::TextButton::textColourOffId, home ? pal().text : pal().onAccent);
    audioSettingsButton.setVisible (settings);
    advancedButton.setVisible (settings);

    if (home) { rowKeys.clear(); refreshAll(); }
    approval.toFront (false);
    resized();
    repaint();
}

//==============================================================================
void SimpleMainView::updateStats()
{
    const auto now = juce::Time::getMillisecondCounterHiRes();
    if (lastStats > 0 && now - lastStats < 950) return;
    lastStats = now;
    statsList.items.clearQuick();
    decltype(counters) next;
    for (int i = 0; i < processor.getNumberRemotePeers(); ++i)
    {
        const auto ip = peerAddress (i);
        if (ip.isEmpty()) continue;
        const auto data = processor.streamStats (i);
        const auto old = counters.find (ip);
        next[ip] = { now, data.sent, data.received };
        auto rate = [&] (bool outgoing) -> juce::String {
            if (old == counters.end()) return "-";
            const auto& prev = old->second;
            return juce::String (kilobitsPerSecond (outgoing ? prev.sent : prev.received,
                outgoing ? data.sent : data.received, now - prev.ms), 1);
        };
        StatsList::Item item;
        item.name = nameForAddress (ip);
        item.connected = processor.getRemotePeerConnected (i);
        item.state = item.connected ? TRANS ("Connected")
                   : processor.isRemotePeerReconnecting (i) ? TRANS ("Reconnecting...") : TRANS ("Offline");
        if (item.name != ip) item.detail = ip;
        for (const auto& peer : status.peers)
            if (peer.ips.contains (ip) && peer.online)
                item.detail << (item.detail.isEmpty() ? juce::String() : separator()) << peer.connectionType();
        item.tx = rate (true) + " kbps";
        item.rx = rate (false) + " kbps";
        item.txTotal = juce::String (data.sent / 1.0e6, 2) + " MB";
        item.rxTotal = juce::String (data.received / 1.0e6, 2) + " MB";
        SonobusAudioProcessor::LatencyInfo latency {};
        const bool measured = processor.getRemotePeerLatencyInfo (i, latency) && latency.pingMs > 0;
        item.values.add (measured ? juce::String (latency.pingMs, 1) + " ms" : "-");
        item.values.add (juce::String (juce::roundToInt (processor.getRemotePeerBufferTime (i))) + " ms");
        SonobusAudioProcessor::AudioCodecFormatInfo format;
        juce::String codec;
        if (processor.isOutputDevice())
        {
            if (processor.getRemotePeerReceiveAudioCodecFormat (i, format)) codec = format.name;
        }
        else codec = processor.getAudioCodeFormatName (processor.getRemotePeerAudioCodecFormat (i));
        item.values.add (codec.isEmpty() ? "-" : codec + separator() + juce::String (processor.getSampleRate() / 1000., 1) + " kHz");
        item.values.add (juce::String ((juce::int64) data.lost));
        item.values.add (juce::String ((juce::int64) data.gaps));
        item.values.add (juce::String::formatted ("%02d:%02d:%02d", (int) data.seconds / 3600, (int) data.seconds / 60 % 60, (int) data.seconds % 60));
        item.values.add (juce::String ((int) data.resumes));
        const auto diagnostics = processor.delayStats (i);
        item.history = diagnostics.history;
        item.outgoing = !processor.isOutputDevice();
        item.running = diagnostics.running;
        item.result = diagnostics.audioRoundTrip;
        const int slot = statsList.items.size();
        if (slot >= statsList.buttons.size())
        {
            auto* button = statsList.buttons.add (new juce::TextButton());
            statsList.addAndMakeVisible (button);
        }
        auto* button = statsList.buttons[slot];
        button->setButtonText (item.running ? TRANS ("Measuring...") : TRANS ("Measure audio RTT"));
        button->setEnabled (item.connected && !item.running && processor.tunnelReady());
        button->onClick = [this, ip] {
            processor.startAudioProbe (ip);
            lastStats = 0;
        };
        statsList.items.add (item);
    }
    counters.swap (next);
    statsList.buttons.removeRange (statsList.items.size(), statsList.buttons.size() - statsList.items.size());
    const int height = juce::jmax (80, statsList.items.size() * StatsList::stride);
    const int bar = height > statsViewport.getHeight() ? statsViewport.getScrollBarThickness() + 4 : 0;
    statsList.setSize (juce::jmax (1, statsViewport.getWidth() - bar), height);
    for (int i = 0; i < statsList.buttons.size(); ++i)
        statsList.buttons[i]->setBounds (14, i * StatsList::stride + 427, statsList.getWidth() - 28, 34);
    statsList.repaint();
}

void SimpleMainView::StatsList::drawDelay (juce::Graphics& g, juce::Rectangle<int> area, const Item& item)
{
    const auto& p = colours;
    const auto& series = item.history;
    const auto now = juce::Time::getMillisecondCounterHiRes();
    const auto& current = series.latest();
    const bool valid = item.connected && series.current (now);
    const auto ms = [] (double n) { return juce::String (n, 1) + " ms"; };
    auto line = [&] (const juce::String& label, const juce::String& value, juce::Colour colour, int height = 20) {
        auto row = area.removeFromTop (height);
        g.setFont (13.0f);
        g.setColour (p.dim);
        g.drawFittedText (label, row.removeFromLeft (row.getWidth() * 55 / 100), juce::Justification::centredLeft, 1);
        g.setColour (colour);
        g.setFont (juce::Font (height > 24 ? 19.0f : 14.0f, juce::Font::bold));
        g.drawFittedText (value, row, juce::Justification::centredRight, 1);
    };
    line (item.outgoing ? TRANS ("Estimated send delay") : TRANS ("Estimated receive delay"),
          valid ? ms (current.total()) : "-", p.accent, 28);
    g.setColour (p.dim);
    g.setFont (12.0f);
    g.drawFittedText (valid ? TRANS ("App to app, excluding Bluetooth") : TRANS ("Waiting for timing data from both devices"),
                      area.removeFromTop (18), juce::Justification::centredLeft, 1);
    auto chart = area.removeFromTop (72);
    g.setColour (p.raised);
    g.fillRoundedRectangle (chart.toFloat(), 8);
    chart.reduce (8, 8);
    const double span = juce::jmax (10.0, series.high - series.low);
    const double base = (series.high + series.low - span) * 0.5;
    juce::Point<float> previous;
    g.setColour (p.accent);
    for (int i = 0; i < series.count; ++i)
    {
        const auto& sample = series.samples[(size_t) i];
        const float x = chart.getRight() - chart.getWidth() * (float) ((now - sample.time) / 60000.0);
        const float y = chart.getBottom() - chart.getHeight() * (float) ((sample.total() - base) / span);
        const juce::Point<float> point (x, y);
        if (i && sample.time - series.samples[(size_t) i - 1].time <= 5000)
            g.drawLine (juce::Line<float> (previous, point), 2.0f);
        g.fillEllipse (x - 2, y - 2, 4, 4);
        previous = point;
    }
    g.setColour (p.dim);
    g.setFont (12.0f);
    auto legend = area.removeFromTop (20);
    g.drawText (TRANS ("60 s ago"), legend, juce::Justification::centredLeft);
    g.drawText (TRANS ("Now"), legend, juce::Justification::centredRight);
    const juce::StringArray labels { TRANS ("Minimum"), TRANS ("Average"), TRANS ("Maximum") };
    const double values[] { series.low, series.mean, series.high };
    auto summary = area.removeFromTop (40);
    for (int i = 0; i < 3; ++i)
    {
        auto cell = summary.removeFromLeft (summary.getWidth() / (3 - i));
        g.setFont (12.0f);
        g.setColour (p.dim);
        g.drawText (labels[i], cell.removeFromTop (16), juce::Justification::centred);
        g.setFont (14.0f);
        g.setColour (p.text);
        g.drawFittedText (series.count ? ms (values[i]) : "-", cell, juce::Justification::centred, 1);
    }
    line (TRANS ("Capture queue"), valid ? ms (current.capture) : "-", p.text);
    line (TRANS ("Codec / framing"), valid ? ms (current.codec) : "-", p.text);
    line (TRANS ("Network, one way"), valid ? ms (current.network) : "-", p.text);
    line (TRANS ("Receive buffer"), valid ? ms (current.buffer) : "-", p.text);
    line (TRANS ("Output block"), valid ? ms (current.output) : "-", p.text);
    const bool ready = valid && series.count >= 3;
    const bool poor = series.interrupted || series.jitter >= 30;
    line (TRANS ("RTT jitter"), ready ? ms (series.jitter) : "-", p.text);
    line (TRANS ("Stability"), !ready ? TRANS ("Pending") : poor ? TRANS ("Unstable")
        : series.jitter >= 10 ? TRANS ("Variable") : TRANS ("Stable"),
        !ready ? p.dim : (poor || series.jitter >= 10) ? p.warn : p.ok);
    area.removeFromTop (6);
    line (TRANS ("Audio RTT (3 probes)"), item.running ? TRANS ("Measuring...") : item.result < 0
          ? TRANS ("Timed out") : item.result > 0 ? ms (item.result) : "-", p.accent, 26);
}

void SimpleMainView::StatsList::paint (juce::Graphics& g)
{
    const auto& p = colours;
    auto bounds = getLocalBounds();
    if (items.isEmpty())
    {
        g.setColour (p.dim);
        g.drawText (TRANS ("No active connections"), bounds, juce::Justification::centred);
        return;
    }
    const juce::StringArray labels { TRANS ("ping"), TRANS ("buffer"), TRANS ("Audio format"),
        TRANS ("Lost blocks"), TRANS ("Skipped blocks"), TRANS ("Session"), TRANS ("Recoveries") };
    for (const auto& item : items)
    {
        auto card = bounds.removeFromTop (stride).withTrimmedBottom (12);
        if (! g.clipRegionIntersects (card)) continue;
        drawCard (g, card, p);
        auto r = card.reduced (14, 12);
        auto head = r.removeFromTop (24);
        drawDot (g, head.removeFromLeft (16), item.connected ? p.ok : p.warn);
        g.setFont (juce::Font (16.0f, juce::Font::bold));
        g.setColour (p.text);
        g.drawText (item.name, head, juce::Justification::centredLeft);
        g.setColour (p.dim);
        g.setFont (13.0f);
        g.drawText (item.state + (item.detail.isEmpty() ? juce::String() : separator() + item.detail),
                    r.removeFromTop (22), juce::Justification::centredLeft);
        r.removeFromTop (8);
        drawDelay (g, r.removeFromTop (412), item);
        auto rates = r.removeFromTop (76);
        auto drawRate = [&] (juce::Rectangle<int> area, const juce::String& label,
                             const juce::String& speed, const juce::String& total) {
            g.setColour (p.raised);
            g.fillRoundedRectangle (area.toFloat(), 8.0f);
            area.reduce (10, 6);
            g.setColour (p.dim);
            g.setFont (13.0f);
            g.drawText (label, area.removeFromTop (18), juce::Justification::centredLeft);
            g.drawText (total, area.removeFromBottom (18), juce::Justification::centredLeft);
            g.setColour (p.accent);
            g.setFont (juce::Font (17.0f, juce::Font::bold));
            g.drawFittedText (speed, area, juce::Justification::centredLeft, 1);
        };
        drawRate (rates.removeFromLeft (rates.getWidth() / 2 - 4), TRANS ("Sent"), item.tx, item.txTotal);
        drawRate (rates.withTrimmedLeft (8), TRANS ("Received"), item.rx, item.rxTotal);
        r.removeFromTop (10);
        g.setFont (14.0f);
        for (int i = 0; i < labels.size(); ++i)
        {
            auto line = r.removeFromTop (24);
            g.setColour (p.dim);
            g.drawText (labels[i], line.removeFromLeft (line.getWidth() / 3), juce::Justification::centredLeft);
            g.setColour (p.text);
            g.drawFittedText (item.values[i], line, juce::Justification::centredRight, 1);
        }
    }
}

void SimpleMainView::updateHeader()
{
    juce::String s;
    if (processor.dataPaused())
        s = TRANS ("Data paused. Join or select output to connect.");
    else if (! processor.tunnelReady())
        s = TRANS ("Waiting for Tailscale");
    else if (! hasTailscaleCli)
        s = TRANS ("Make sure the Tailscale app is connected on this device");
    else if (! status.available)
        s = status.error.isNotEmpty() ? TRANS ("Tailscale: not reachable ({error})").replace ("{error}", status.error) : TRANS ("Tailscale: checking...");
    else if (status.isRunning())
    {
        s = TRANS ("Tailscale connected");
        if (status.self.primaryIp().isNotEmpty())
            s << separator() << status.self.primaryIp();
    }
    else
        s = "Tailscale: " + status.backendState;
   #if JUCE_ANDROID
    switch (processor.networkType())
    {
        case LanDiscovery::wifi:     s = "Wi-Fi"; break;
        case LanDiscovery::ethernet: s = TRANS ("Ethernet"); break;
        case LanDiscovery::cellular: s = TRANS ("Mobile data"); break;
        case LanDiscovery::metered:  s = TRANS ("Metered network"); break;
        case LanDiscovery::offline:  s = TRANS ("Offline"); break;
        default:                     s = TRANS ("Network unknown"); break;
    }
    const auto mb = [] (juce::int64 bytes) { return juce::String (bytes / 1000000.0, 1) + " MB"; };
    using State = LanDiscovery::TunnelState;
    switch (LanDiscovery::tunnelState (processor.networkType(), processor.dataPaused(), processor.tunnelReady()))
    {
        case State::offline: break;
        case State::paused: s << separator() << TRANS ("Data paused"); break;
        case State::waiting: s << separator() << TRANS ("Waiting for Tailscale"); break;
        case State::connected:
            if (processor.isInputDevice() || processor.isOutputDevice())
                s << separator() << TRANS ("Session estimate") << " " << mb (processor.sessionData());
            else
                s << separator() << TRANS ("Tailscale connected");
            break;
    }
    totalLabel.setText (TRANS ("Estimated total") + " " + mb (processor.totalData()), juce::dontSendNotification);
   #endif
    if (tsState.getText() != s)
    {
        tsState.setText (s, juce::dontSendNotification);
        resized();
        repaint();
    }
}

void SimpleMainView::updateBufferBox()
{
    const int ms = juce::roundToInt (processor.getReceiveBufferMs());
    int id = 0;
    for (const auto& preset : receiveBufferPresets)
        if (preset.ms == ms) id = preset.id;

    if (bufferBox.indexOfItemId (99) >= 0) bufferBox.changeItemText (99, TRANS ("Custom") + " - " + juce::String (ms) + " ms");
    else if (id == 0) bufferBox.addItem (TRANS ("Custom") + " - " + juce::String (ms) + " ms", 99);
    if (bufferBox.indexOfItemId (99) >= 0) bufferBox.setItemEnabled (99, false);
    bufferBox.setSelectedId (id != 0 ? id : 99, juce::dontSendNotification);
}

juce::String SimpleMainView::captureText() const
{
    const auto& cap = processor.getSystemAudioCapture();
    juce::String s;
    if (! cap.isRunning())
        s = TRANS ("starting capture...");
    else
        s = (cap.hasRecentSignal() ? TRANS ("audio playing") : TRANS ("silent"))
            + (cap.getMode() == SystemAudioCapture::Mode::EndpointLoopback ? " " + TRANS ("(fallback mode: may echo received audio)")
               : cap.getMode() == SystemAudioCapture::Mode::MonitorSource ? " " + TRANS ("(includes this device's playback)")
               : (cap.getMode() == SystemAudioCapture::Mode::AndroidPlaybackCapture && ! cap.hasRecentSignal())
                     ? " " + TRANS ("(some apps do not allow their audio to be shared)") : juce::String());
    auto err = cap.getLastError();
    if (err.isNotEmpty()) s << " - " << err;
    return s;
}

void SimpleMainView::updateThisDevice()
{
    const auto local = processor.getLocalOutputState();
    const auto subtitle = !local.headphones ? TRANS ("This device")
        : local.headphonesName.isEmpty() ? TRANS ("Headphones") : local.headphonesName;
    const bool headsetChanged = subtitle != deviceTitle.getText();
    deviceTitle.setText (subtitle, juce::dontSendNotification);
    deviceName.setText (processor.getDeviceName(), juce::dontSendNotification);

    const bool output = processor.isOutputDevice();
    const bool joined = processor.isInputDevice();
    const bool member = processor.isJoined();
    const bool layoutChanged = outputToggle.getToggleState() != output || joinButton.getToggleState() != member;
    joinButton.setButtonText (member ? TRANS ("Leave") : TRANS ("Join"));
    joinButton.setToggleState (member, juce::dontSendNotification);
    inputButton.setToggleState (joined, juce::dontSendNotification);
    idleButton.setToggleState (member && !output && !joined, juce::dontSendNotification);
    inputButton.setEnabled (member && !joined && SystemAudioCapture::isSupported());
    outputToggle.setEnabled (member && !output);
    idleButton.setEnabled (member);
    stopAllButton.setEnabled (member);
    outputToggle.setToggleState (output, juce::dontSendNotification);

    const bool home = page == Page::Home;
    for (auto* c : std::initializer_list<Component*> { &masterLabel, &masterSlider, &masterMute, &bufferLabel, &bufferBox })
        c->setVisible (home && output);
    joinButton.setVisible (home);
    qualityLabel.setVisible (home && ! output);

    juce::String s, q;
    if (output)
    {
        int playing = 0, joinedHere = 0;
        for (int i = 0; i < processor.getNumberRemotePeers(); ++i)
            if (processor.getRemotePeerConnected (i) && processor.getRemotePeerRecvAllow (i))
            {
                ++joinedHere;
                if (peerPlaying (i)) ++playing;
            }
        s = joinedHere == 0 ? TRANS ("Listening here - waiting for devices to join")
                            : TRANS ("Listening here - {n} device(s) connected, {p} playing")
                                  .replace ("{n}", juce::String (joinedHere)).replace ("{p}", juce::String (playing));
        updateBufferBox();
    }
    else
    {
        if (! joined)
        {
            s = !member ? TRANS ("Join to choose a role")
                : processor.dataPaused() ? TRANS ("Standby paused on mobile data")
                : TRANS ("Standby - no audio shared");
        }
        else
        {
            auto target = processor.getJoinTarget();
            const auto& capture = processor.getSystemAudioCapture();
            if (! capture.isRunning())
                s = capture.getLastError().isNotEmpty() ? capture.getLastError() : TRANS ("Waiting for audio capture permission");
            else if (processor.outputAwaitingConsent().isNotEmpty() && target.isEmpty())
                s = TRANS ("Approve an output device to start sharing");
            else if (target.isEmpty())
                s = TRANS ("Joined - waiting for an output device on the tailnet");
            else
            {
                const int idx = processor.findRemotePeerIndexByAddress (target);
                const auto name = nameForAddress (target);
                if (idx >= 0 && processor.getRemotePeerBlockedUs (idx))
                    s = TRANS ("Connection refused by the other device");
                else if (idx >= 0 && ! processor.getRemotePeerReachable (idx))
                    s = processor.isRemotePeerReconnecting (idx) ? TRANS ("Offline - will reconnect") : TRANS ("Device not responding");
                else if (idx >= 0 && processor.peerSkippingSilence (idx))
                    s = TRANS ("Connected - waiting for sound");
                else if (idx >= 0 && processor.getRemotePeerConnected (idx) && ! processor.getRemotePeerSendAllow (idx))
                    s = TRANS ("Sending paused");
                else if (idx >= 0 && processor.getRemotePeerConnected (idx) && processor.getRemotePeerSendActive (idx))
                    s = TRANS ("Sending to {name}").replace ("{name}", name) + " - " + captureText();
                else
                    s = TRANS ("Connecting to {name}... (allow it on {name} if asked)").replace ("{name}", name);
            }
            q = TRANS ("Quality:") + " " + processor.getAudioCodeFormatName (processor.getDefaultAudioCodecFormat());
            if (processor.getSampleRate() > 0)
                q << "  -  " << juce::String (processor.getSampleRate() / 1000.0, 1) << " kHz " << TRANS ("stereo");
        }
    }
    if (processor.dataPaused()) s = TRANS ("Data paused. Select input or output locally.");
    else if (! processor.tunnelReady()) s = TRANS ("Waiting for Tailscale");
    else if (processor.controlStatus().isNotEmpty()) s = processor.controlStatus();
    const bool linesChanged = roleStatus.getText() != s;
    roleStatus.setText (s, juce::dontSendNotification);
    const bool qualityChanged = linesChanged || qualityLabel.getText().isEmpty() != q.isEmpty();
    qualityLabel.setText (q, juce::dontSendNotification);

    if (headsetChanged || layoutChanged || qualityChanged) { resized(); repaint(); }
}

//==============================================================================
juce::String SimpleMainView::nameForAddress (const juce::String& ip) const
{
    for (auto& e : processor.getPresenceEntries())
        if (e.address == ip && e.info.name.isNotEmpty()) return e.info.name;
    for (auto& peer : status.peers)
        if (peer.ips.contains (ip)) return peer.hostName;
    auto label = processor.getApprovedAddressLabel (ip);
    if (label.isNotEmpty()) return label;
    return ip;
}

juce::String SimpleMainView::peerAddress (int i) const
{
    juce::String host; int port = 0;
    if (processor.getRemotePeerAddressInfo (i, host, port)) return normalizeIp (host);
    return {};
}

bool SimpleMainView::peerPlaying (int i) const
{
    if (auto* meter = processor.getRemotePeerRecvMeterSource (i))
        for (int ch = 0; ch < meter->getNumChannels(); ++ch)
            if (meter->getRMSLevel (ch) > 0.0005f) return true;
    return false;
}

juce::Array<SimpleMainView::DeviceItem> SimpleMainView::collectDevices()
{
    std::map<juce::String, DeviceItem> items;
    juce::StringArray selfIps = status.self.ips;
    // Android has no Tailscale CLI. Use the address bound by the audio socket.
    const auto bound = processor.localTunnelIP();
    if (bound.isNotEmpty()) selfIps.addIfNotAlreadyThere (bound);

    auto get = [&] (const juce::String& ip) -> DeviceItem& {
        auto& it = items[ip];
        if (it.address.isEmpty()) { it.address = ip; it.name = ip; it.order = 5; }
        return it;
    };

    std::map<juce::String, const TailnetPeer*> tailnetByIp;
    for (auto& peer : status.peers)
        if (peer.primaryIp().isNotEmpty())
        {
            auto& it = get (peer.primaryIp());
            it.name = peer.hostName;
            tailnetByIp[peer.primaryIp()] = &peer;
        }

    std::map<juce::String, SonobusAudioProcessor::PresenceEntry> presence;
    for (auto& e : processor.getPresenceEntries())
        if (! selfIps.contains (e.address))
        {
            auto& it = get (e.address);
            if (e.info.name.isNotEmpty()) it.name = e.info.name;
            presence[e.address] = e;
        }

    for (auto& ip : processor.getAllApprovedAddresses())
        if (! selfIps.contains (ip))
        {
            auto& it = get (ip);
            auto label = processor.getApprovedAddressLabel (ip);
            if (it.name == ip && label.isNotEmpty()) it.name = label;
        }

    for (int i = 0; i < processor.getNumberRemotePeers(); ++i)
    {
        auto ip = peerAddress (i);
        if (ip.isEmpty() || selfIps.contains (ip)) continue;
        auto& it = get (ip);
        it.peerIndex = i;
        auto user = processor.getRemotePeerUserName (i);
        if (it.name == ip && user.isNotEmpty()) it.name = user;
    }

    const bool iAmOutput = processor.isOutputDevice();
    const auto myTarget = processor.getJoinTarget();

    juce::Array<DeviceItem> out;
    for (auto& [ip, it] : items)
    {
        juce::StringArray parts;
        const int idx = it.peerIndex;
        const bool connected = idx >= 0 && processor.getRemotePeerConnected (idx);
        auto pit = presence.find (ip);
        const bool running = pit != presence.end() && pit->second.running;
        auto tit = tailnetByIp.find (ip);
        const TailnetPeer* tp = tit != tailnetByIp.end() ? tit->second : nullptr;

        if (running && pit->second.info.isOutput)
        {
            it.order = 0; it.dot = pal().accent;
            parts.add (TRANS ("Output"));
            if (ip == myTarget) parts.add (! connected ? TRANS ("connecting...")
                : processor.peerSkippingSilence (idx) ? TRANS ("silent")
                : processor.getRemotePeerSendActive (idx) ? TRANS ("receiving this device's audio") : TRANS ("Sending paused"));
        }
        else if (running && pit->second.info.joined)
        {
            it.order = 1;
            parts.add (TRANS ("Input"));
            if (pit->second.info.target.isNotEmpty()) {
                const auto target = pit->second.info.target;
                parts.set (0, TRANS ("Input") + juce::String::fromUTF8 (" \xe2\x86\x92 ")
                           + (selfIps.contains (target) ? TRANS ("This device") : nameForAddress (target)));
            }
            if (iAmOutput && connected)
            {
                const bool muted = ! processor.getRemotePeerRecvAllow (idx);
                const bool playing = peerPlaying (idx);
                parts.add (muted ? TRANS ("muted") : (playing ? TRANS ("playing") : TRANS ("silent")));
                it.dot = muted ? pal().danger : (playing ? pal().ok : pal().warn);
            }
            else
                it.dot = pal().warn;
        }
        else if (running)
        {
            it.order = 2; it.dot = pal().warn.withAlpha (0.6f);
            parts.add (pit->second.info.participating() ? TRANS ("Standby") : TRANS ("TailSON open"));
        }
        else if (connected)
        {
            it.order = 2; it.dot = pal().ok;
            parts.add (TRANS ("Connected"));
        }
        else if (idx >= 0 && processor.isRemotePeerReconnecting (idx))
        {
            it.order = 3; it.dot = pal().warn;
            parts.add (processor.getRemotePeerReachable (idx) ? TRANS ("Reconnecting...") : TRANS ("Offline - will reconnect"));
        }
        else if (tp != nullptr && tp->online)
        {
            it.order = 3; it.dot = pal().off;
            parts.add (TRANS ("Online - TailSON not detected"));
        }
        else if (tp != nullptr)
        {
            it.order = 4; it.dot = pal().off.withAlpha (0.5f);
            parts.add (TRANS ("Offline"));
        }
        else
        {
            it.order = 4; it.dot = pal().off.withAlpha (0.5f);
            parts.add (TRANS ("Not seen"));
        }


        if (running) {
            const auto& p = pit->second.info;
            it.participant = processor.isJoined() && processor.isAddressApproved (ip) && p.participating();
            if (it.participant) {
                it.grants = p.grants;
                if (processor.controlBusy (ip)) it.grants |= 32;
                it.canSend = p.canSend;
                if (p.pending) parts.add (TRANS ("Waiting for capture approval"));
                else if (!p.remoteAvailable) parts.add (TRANS ("Remote start disabled"));
                else it.grants |= 4;
                if (p.isOutput) it.grants |= 8;
                if (p.joined || p.pending) it.grants |= 16;
                it.mix = !iAmOutput && p.isOutput && (p.grants & 2);
                it.volume = p.volume;
                it.muted = p.muted;
                if (!(p.grants & 3)) parts.add (TRANS ("View only"));
            } else if (!processor.isAddressApproved (ip)) parts.add (ip);
        }
        if (running && pit->second.info.headphones)
            it.headphones = pit->second.info.headphonesName.isNotEmpty()
                ? pit->second.info.headphonesName : TRANS ("Headphones");
        if (tp != nullptr && tp->online && tp->connectionType() != "idle")
            parts.add (tp->connectionType());
        if (connected && iAmOutput)
        {
            SonobusAudioProcessor::LatencyInfo li;
            if (processor.getRemotePeerLatencyInfo (idx, li) && li.pingMs > 0.0f)
                parts.add (TRANS ("ping") + " " + juce::String (juce::roundToInt (li.pingMs)) + " ms");
            parts.add (TRANS ("buffer") + " " + juce::String (juce::roundToInt (processor.getRemotePeerBufferTime (idx))) + " ms");
        }
        it.localMix = iAmOutput && connected && (!running || pit->second.info.joined);
        if (processor.controlBusy (ip) && !(running && pit->second.info.pending))
            parts.insert (0, TRANS ("Waiting for remote device"));
        it.status = parts.joinIntoString (separator());
        out.add (it);
    }

    std::stable_sort (out.begin(), out.end(), [] (const DeviceItem& a, const DeviceItem& b) {
        return a.order != b.order ? a.order < b.order : a.name.compareIgnoreCase (b.name) < 0;
    });
    return out;
}

void SimpleMainView::updateDevices()
{
    auto items = collectDevices();

    juce::StringArray keys;
    for (auto& it : items)
        keys.add (it.address + "|" + juce::String (it.grants) + (it.canSend ? "s" : "") + (it.participant ? "p" : "") + (it.mix ? "m" : "") + "|" + it.headphones + "|" + juce::String (it.peerIndex) + "|" + (it.localMix ? "c" : ""));

    if (keys != rowKeys)
    {
        rowKeys = keys;
        deviceRows.clear();
        Component::SafePointer<SimpleMainView> safe (this);
        for (auto& it : items)
        {
            auto* row = deviceRows.add (new DeviceRow());
            styleLabel (row->name, 15.0f, true, pal().text);
            styleLabel (row->detail, 12.0f, false, pal().dim);
            row->detail.setMinimumHorizontalScale (1.f);
            row->detail.setText (it.status, juce::dontSendNotification);
            styleLabel (row->headphones, 13.0f, false, pal().text);
            row->headphones.setText (it.headphones, juce::dontSendNotification);
            row->addAndMakeVisible (row->headphones);
            row->palette = &laf.palette();
            row->participant = it.participant;
            row->hasControls = it.mix || it.localMix;
            const auto ip = it.address;
            row->addAndMakeVisible (row->access);
            row->access.setTooltip (TRANS ("Permissions"));
            row->access.onClick = [safe, ip, row] {
                if (!safe) return;
                auto& engine = safe->processor;
                const int mask = engine.controlGrant (ip);
                juce::PopupMenu menu;
                menu.addSectionHeader (ip);
                if (!engine.isAddressApproved (ip))
                    menu.addItem (1, TRANS ("Approve audio from this device"), !engine.isAddressBlocked (ip));
                else {
                    menu.addItem (5, TRANS ("Trust as audio destination"), row->participant || engine.trustsOutput (ip), engine.trustsOutput (ip));
                    menu.addItem (2, TRANS ("Allow control of my input"), row->participant, (mask & 1) != 0);
                    menu.addItem (3, TRANS ("Allow control of my output"), row->participant, (mask & 2) != 0);
                    menu.addItem (4, TRANS ("Revoke remote control"));
                    if (!row->participant) menu.addSectionHeader (TRANS ("Join and approve on both devices"));
                }
                menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&row->access),
                    [safe, ip, mask] (int id) {
                        if (!safe || !id) return;
                        auto& device = safe->processor;
                        if (id == 1) device.addApprovedAddress (ip);
                        else if (id == 5) device.trustOutput (ip, !device.trustsOutput (ip));
                        else if (id == 4) device.setControlGrant (ip, 0);
                        else if (device.controlGrant (ip) == mask)
                            device.setControlGrant (ip, mask ^ (id == 2 ? 1 : 2));
                    });
            };
            if (it.participant) {
                for (auto* b : {&row->input, &row->idle, &row->output}) row->addAndMakeVisible (b);
                const bool sending = (it.grants & 16) != 0, playing = (it.grants & 8) != 0;
                const bool start = (it.grants & 4) != 0 && !(it.grants & 32);
                row->input.setEnabled (it.canSend && start && !sending && (it.grants & 1) && (!playing || (it.grants & 2)));
                row->output.setEnabled (start && !playing && (it.grants & 2) && (!sending || (it.grants & 1)));
                row->idle.setEnabled ((sending && (it.grants & 1)) || (playing && (it.grants & 2)));
                row->input.onClick = [safe, ip] { if (safe) safe->processor.control (ip, ControlAction::input); };
                row->idle.onClick = [safe, ip] { if (safe) safe->processor.control (ip, ControlAction::idle); };
                row->output.onClick = [safe, ip] { if (safe) safe->processor.control (ip, ControlAction::output); };
            }
            const int i = it.peerIndex;
            if (it.mix) {
                row->mute.setEnabled (!(it.grants & 32));
                row->volume.setEnabled (!(it.grants & 32));
                styleSlider (row->volume);
                row->volume.setTooltip (TRANS ("Remote playback volume"));
                auto send = [safe, ip, row] {
                    if (safe) safe->processor.control (ip, ControlAction::volume, juce::roundToInt (100 * row->volume.getValue()));
                };
                row->volume.onDragEnd = send;
                row->volume.onValueChange = [row, send] { if (!row->volume.isMouseButtonDown()) send(); };
                row->mute.onClick = [safe, ip, row] {
                    if (safe) safe->processor.control (ip, ControlAction::mute, !row->mute.getToggleState());
                };
                row->mute.setColour (juce::TextButton::buttonOnColourId, pal().danger);
                row->addAndMakeVisible (row->volume);
                row->addAndMakeVisible (row->mute);
            }
            else if (row->hasControls)
            {
                styleSlider (row->volume);
                row->volume.setTooltip (TRANS ("Volume of this device"));
                const auto address = it.address;
                auto saveMix = [safe, address, row] {
                    if (safe) safe->processor.saveDeviceMix (address, (float) row->volume.getValue(), row->mute.getToggleState());
                };
                row->volume.onValueChange = [safe, i, address, row, saveMix] {
                    if (!safe || safe->peerAddress (i) != address) return;
                    safe->processor.setRemotePeerLevelGain (i, (float) row->volume.getValue());
                    if (! row->volume.isMouseButtonDown()) saveMix();
                };
                row->volume.onDragEnd = saveMix;
                row->mute.setClickingTogglesState (true);
                row->mute.setColour (juce::TextButton::buttonOnColourId, pal().danger);
                row->mute.setColour (juce::TextButton::textColourOnId, juce::Colours::white);
                row->mute.setTooltip (TRANS ("Stop receiving audio from this device"));
                row->mute.onClick = [safe, i, address, row, saveMix] {
                    if (!safe || safe->peerAddress (i) != address) return;
                    const bool allow = !row->mute.getToggleState();
                    safe->processor.setRemotePeerRecvAllow (i, allow, true);
                    if (! safe->masterMute.getToggleState()) {
                        if (allow) safe->processor.setRemotePeerRecvActive (i, true);
                        else safe->processor.setRemotePeerRecvAllow (i, false);
                    }
                    saveMix();
                };
                row->addAndMakeVisible (row->volume);
                row->addAndMakeVisible (row->mute);
            }
            row->addAndMakeVisible (row->name);
            row->addAndMakeVisible (row->detail);
            deviceContainer.addAndMakeVisible (row);
        }
        resized();
    }

    bool relayout = false;
    for (int k = 0; k < items.size() && k < deviceRows.size(); ++k)
    {
        auto& it = items.getReference (k);
        auto* row = deviceRows[k];
        row->name.setText (it.name, juce::dontSendNotification);
        if (row->detail.getText() != it.status) {
            row->detail.setText (it.status, juce::dontSendNotification);
            relayout = true;
        }
        if (row->dot != it.dot || row->getName() != it.name) { row->dot = it.dot; row->setName (it.name); row->repaint(); }
        if (it.mix) {
            if (!row->volume.isMouseButtonDown()) row->volume.setValue (it.volume / 100.0, juce::dontSendNotification);
            row->mute.setToggleState (it.muted, juce::dontSendNotification);
        }
        else if (row->hasControls)
        {
            if (! row->volume.isMouseButtonDown())
                row->volume.setValue (processor.getRemotePeerLevelGain (it.peerIndex), juce::dontSendNotification);
            row->mute.setToggleState (! processor.getRemotePeerRecvAllow (it.peerIndex, masterMute.getToggleState()), juce::dontSendNotification);
        }
    }

    if (relayout) resized();
    if (items.isEmpty())
        emptyLabel.setText (hasTailscaleCli ? TRANS ("No other devices found on your tailnet.")
                                            : TRANS ("Devices appear here once they are found.\nAdd one by Tailscale IP or MagicDNS name in Settings."),
                            juce::dontSendNotification);
    emptyLabel.setVisible (page == Page::Home && items.isEmpty());
}

void SimpleMainView::updateApproval()
{
    const auto request = processor.captureRequest();
    if (request.isNotEmpty()) {
        approvingCapture = true;
        approvalAddress = request;
        captureToken = processor.captureRequestId();
        approval.text.setText (TRANS ("Share system audio?"), juce::dontSendNotification);
        approval.hint.setText (TRANS ("Requested by ") + nameForAddress (request) + " (" + request + ")", juce::dontSendNotification);
        approval.setVisible (true);
        approval.toFront (false);
        return;
    }
    if (approvingCapture) approvalAddress.clear();
    approvingCapture = false;
    const auto candidate = processor.outputAwaitingConsent();
    const auto pending = processor.getPendingApprovalAddresses();
    if (approvingOutput ? candidate != approvalAddress : !pending.contains (approvalAddress))
        approvalAddress.clear();
    if (approvalAddress.isEmpty())
    {
        approvingOutput = candidate.isNotEmpty() && !declinedOutputs.count (candidate);
        if (approvingOutput) approvalAddress = candidate;
        else for (auto& ip : pending)
            if (!deniedThisSession.count (ip)) { approvalAddress = ip; break; }
        if (approvalAddress.isNotEmpty())
        {
            const auto name = nameForAddress (approvalAddress);
            const auto prompt = approvingOutput ? TRANS ("Trust {name} as an output?") : TRANS ("{name} wants to join");
            approval.text.setText (prompt.replace ("{name}", name != approvalAddress ? name + " (" + approvalAddress + ")" : approvalAddress),
                                   juce::dontSendNotification);
            approval.hint.setText (approvingOutput ? TRANS ("When joined, this device can send audio to that output automatically.")
                : TRANS ("Its audio will play on this device. You will only be asked once."), juce::dontSendNotification);
        }
    }

    const bool show = approvalAddress.isNotEmpty();
    if (approval.isVisible() != show)
    {
        approval.setVisible (show);
        if (show) approval.toFront (false);
    }
}

//==============================================================================
void SimpleMainView::DeviceRow::paint (juce::Graphics& g)
{
    if (palette == nullptr) return;
    const auto& p = *palette;
    drawCard (g, getLocalBounds(), p);
    const juce::Rectangle<int> av (12, (64 - 38) / 2, 38, 38);
    drawAvatar (g, av, getName(), p.raised, p.text, dot, p.card);
}

void SimpleMainView::DeviceRow::resized()
{
    auto r = getLocalBounds().reduced (12, 0);
    auto top = r.removeFromTop (64 + detailHeight).reduced (0, 12);
    top.removeFromLeft (38 + 12);
    auto description = top.removeFromBottom (18 + detailHeight);
    access.setBounds (top.removeFromRight (40).withSizeKeepingCentre (36, 30));
    if (hasControls) mute.setBounds (top.removeFromRight (80).withSizeKeepingCentre (80, 30));
    name.setBounds (top.removeFromTop (22));
    detail.setBounds (description);
    headphones.setBounds (r.removeFromTop (extraHeight));
    if (participant) {
        auto roles = r.removeFromTop (44).reduced (0, 5);
        const int width = roles.getWidth() / 3;
        input.setBounds (roles.removeFromLeft (width).reduced (2, 0));
        idle.setBounds (roles.removeFromLeft (width).reduced (2, 0));
        output.setBounds (roles.reduced (2, 0));
    }
    if (hasControls)
        volume.setBounds (r.removeFromTop (28).withTrimmedLeft (38 + 4));
}

void SimpleMainView::ApprovalPopup::paint (juce::Graphics& g)
{
    if (palette == nullptr) return;
    auto b = getLocalBounds().toFloat().reduced (4.0f);
    juce::DropShadow (juce::Colours::black.withAlpha (0.35f), 12, { 0, 3 }).drawForRectangle (g, b.toNearestInt());
    g.setColour (palette->card);
    g.fillRoundedRectangle (b, 14.0f);
    g.setColour (palette->accent.withAlpha (0.7f));
    g.drawRoundedRectangle (b.reduced (0.5f), 14.0f, 1.2f);
}

void SimpleMainView::ApprovalPopup::resized()
{
    auto r = getLocalBounds().reduced (20, 16);
    text.setBounds (r.removeFromTop (32));
    hint.setBounds (r.removeFromTop (44));
    auto buttons = r.removeFromBottom (40).withSizeKeepingCentre (juce::jmin (r.getWidth(), 280), 40);
    deny.setBounds (buttons.removeFromLeft (130));
    allow.setBounds (buttons.removeFromRight (130));
}

} // namespace tailsoncale
