// SPDX-License-Identifier: GPLv3-or-later
#include "TailnetView.h"
#include "../SonobusPluginProcessor.h"
#include "DesktopIntegration.h"
#include "Theme.h"

namespace tailsoncale {

static constexpr int tailsoncalePort = 11000;

TailnetView::TailnetView (SonobusAudioProcessor& p, bool embedded_) : processor (p), embedded (embedded_)
{
    titleLabel.setText ("TailSON", juce::dontSendNotification);
    titleLabel.setFont (juce::Font (18.0f, juce::Font::bold));
    addAndMakeVisible (titleLabel);

    tsStateLabel.setText (TRANS ("Tailscale: checking..."), juce::dontSendNotification);
    addAndMakeVisible (tsStateLabel);

    addAndMakeVisible (refreshButton);
    refreshButton.onClick = [this] { startStatusQuery(); };

   #if JUCE_ANDROID
    captureToggle.setButtonText (TRANS ("Share this phone's audio"));
   #endif
    captureToggle.setEnabled (SystemAudioCapture::isSupported());
    captureToggle.setToggleState (processor.isSystemAudioCaptureEnabled(), juce::dontSendNotification);
    captureToggle.onClick = [this] {
        processor.setSystemAudioCaptureEnabled (captureToggle.getToggleState());
        updateCaptureLabel();
    };
    addAndMakeVisible (captureToggle);
    captureStatusLabel.setFont (juce::Font (13.0f));
    addAndMakeVisible (captureStatusLabel);

    approvalToggle.setToggleState (processor.getRequireDeviceApproval(), juce::dontSendNotification);
    approvalToggle.setEnabled (! processor.tailnetOnly());
    approvalToggle.onClick = [this] { processor.setRequireDeviceApproval (approvalToggle.getToggleState()); };
    addAndMakeVisible (approvalToggle);

    autoReconnectToggle.setToggleState (processor.getAutoReconnectEnabled(), juce::dontSendNotification);
    autoReconnectToggle.setTooltip (TRANS ("Devices you connected keep being reconnected until you disconnect them"));
    autoReconnectToggle.onClick = [this] { processor.setAutoReconnectEnabled (autoReconnectToggle.getToggleState()); };
    addAndMakeVisible (autoReconnectToggle);

   #if JUCE_WINDOWS || JUCE_ANDROID
    autoOutputToggle.setToggleState (processor.getAutoOutputEnabled(), juce::dontSendNotification);
    autoOutputToggle.setTooltip (TRANS ("When Bluetooth earbuds or headphones are connected to this device, audio from your other devices "
                                        "moves here. When they are disconnected again, this device stops being the output."));
    autoOutputToggle.onClick = [this] { processor.setAutoOutputEnabled (autoOutputToggle.getToggleState()); };
    addAndMakeVisible (autoOutputToggle);
   #endif

    if (LanDiscovery::isSupported())
    {
        lanDiscoveryToggle.setToggleState (processor.getLanDiscoveryEnabled(), juce::dontSendNotification);
        lanDiscoveryToggle.setTooltip (TRANS ("Devices on the same Wi-Fi tell each other their Tailscale address, so phones that never met "
                                              "find each other. Once connected they are remembered and found anywhere on your tailnet."));
        lanDiscoveryToggle.onClick = [this] { processor.setLanDiscoveryEnabled (lanDiscoveryToggle.getToggleState()); };
        addAndMakeVisible (lanDiscoveryToggle);
    }

    if (LaunchAtLogin::isSupported() && ::juce::JUCEApplicationBase::isStandaloneApp())
    {
        closeToTrayToggle.setToggleState (processor.getCloseToTray(), juce::dontSendNotification);
        closeToTrayToggle.setTooltip (TRANS ("Audio keeps flowing while the window is closed. Quit from the tray icon menu."));
        closeToTrayToggle.onClick = [this] { processor.setCloseToTray (closeToTrayToggle.getToggleState()); };
        addAndMakeVisible (closeToTrayToggle);

        launchAtLoginToggle.setToggleState (LaunchAtLogin::isEnabled(), juce::dontSendNotification);
        launchAtLoginToggle.onClick = [this] {
            LaunchAtLogin::setEnabled (launchAtLoginToggle.getToggleState());
            launchAtLoginToggle.setToggleState (LaunchAtLogin::isEnabled(), juce::dontSendNotification);
        };
        addAndMakeVisible (launchAtLoginToggle);

        trayHintLabel.setText (TRANS ("Tray icon not visible? On Windows 11 it starts in the hidden icons (^) next to the clock - drag it onto the taskbar to keep it visible."), juce::dontSendNotification);
        trayHintLabel.setFont (juce::Font (12.0f));
        trayHintLabel.setJustificationType (juce::Justification::topLeft);
        addAndMakeVisible (trayHintLabel);
    }

    addLabel.setText (TRANS ("Add device (Tailscale IP or MagicDNS name):"), juce::dontSendNotification);
    addAndMakeVisible (addLabel);
    addressEditor.setTextToShowWhenEmpty ("100.x.y.z or my-phone", juce::Colours::grey);
    addressEditor.onReturnKey = [this] { addButton.triggerClick(); };
    addAndMakeVisible (addressEditor);
    addButton.onClick = [this] {
        auto t = addressEditor.getText().trim();
        if (t.isNotEmpty()) connectTo (t, t);
    };
    addAndMakeVisible (addButton);

    devicesLabel.setText (TRANS ("Devices"), juce::dontSendNotification);
    devicesLabel.setFont (juce::Font (15.0f, juce::Font::bold));
    addAndMakeVisible (devicesLabel);

    viewport.setViewedComponent (&rowContainer, false);
    viewport.setScrollBarsShown (true, false);
    addAndMakeVisible (viewport);

    updateCaptureLabel();
    startStatusQuery();
    startTimer (1000);

    if (embedded)
    {
        titleLabel.setVisible (false);
        captureToggle.setVisible (false);
        captureStatusLabel.setVisible (false);
    }
}

void TailnetView::visibilityChanged()
{
    if (isVisible())
    {
        rebuildRows();
        startStatusQuery();
        startTimer (1000);
    }
    else
        stopTimer();
}

TailnetView::~TailnetView()
{
    alive->store (false);
    stopTimer();
}

void TailnetView::lookAndFeelChanged()
{
    trayHintLabel.setColour (juce::Label::textColourId, getLookAndFeel().findColour (juce::Label::textColourId).withAlpha (0.6f));
    rebuildRows();
}

void TailnetView::paint (juce::Graphics& g)
{
    if (! embedded)
        g.fillAll (findColour (juce::ResizableWindow::backgroundColourId));
}

void TailnetView::resized()
{
    auto r = getLocalBounds().reduced (embedded ? 0 : 10);
    auto top = r.removeFromTop (28);
    refreshButton.setBounds (top.removeFromRight (80));
    if (embedded)
        tsStateLabel.setBounds (top);
    else
    {
        titleLabel.setBounds (top);
        tsStateLabel.setBounds (r.removeFromTop (22));
        r.removeFromTop (6);
        captureToggle.setBounds (r.removeFromTop (26));
        captureStatusLabel.setBounds (r.removeFromTop (36));
    }
    const int toggleH = embedded ? 34 : 26;
    r.removeFromTop (embedded ? 4 : 0);
    approvalToggle.setBounds (r.removeFromTop (toggleH));
    autoReconnectToggle.setBounds (r.removeFromTop (toggleH));
    if (autoOutputToggle.isVisible())
        autoOutputToggle.setBounds (r.removeFromTop (toggleH));
    if (lanDiscoveryToggle.isVisible())
        lanDiscoveryToggle.setBounds (r.removeFromTop (toggleH));
    if (closeToTrayToggle.isVisible())
    {
        closeToTrayToggle.setBounds (r.removeFromTop (toggleH));
        launchAtLoginToggle.setBounds (r.removeFromTop (toggleH));
        trayHintLabel.setBounds (r.removeFromTop (32).withTrimmedLeft (4));
    }
    r.removeFromTop (embedded ? 12 : 6);
    addLabel.setBounds (r.removeFromTop (22));
    auto addRow = r.removeFromTop (embedded ? 34 : 28);
    addButton.setBounds (addRow.removeFromRight (100));
    addRow.removeFromRight (8);
    addressEditor.setBounds (addRow);
    r.removeFromTop (embedded ? 14 : 8);
    devicesLabel.setBounds (r.removeFromTop (22));
    r.removeFromTop (embedded ? 4 : 0);
    viewport.setBounds (r);

    const int rowH = embedded ? 62 : 46;
    const int gap = embedded ? 8 : 2;
    rowContainer.setSize (viewport.getMaximumVisibleWidth(), juce::jmax (1, rows.size() * (rowH + gap)));
    for (int i = 0; i < rows.size(); ++i)
        rows[i]->setBounds (0, i * (rowH + gap), rowContainer.getWidth(), rowH);
}

void TailnetView::Row::paint (juce::Graphics& g)
{
    if (auto* laf = dynamic_cast<TsLookAndFeel*> (&getLookAndFeel()))
        drawCard (g, getLocalBounds(), laf->palette());
}

void TailnetView::Row::resized()
{
    const bool themed = dynamic_cast<TsLookAndFeel*> (&getLookAndFeel()) != nullptr;
    auto r = getLocalBounds().reduced (themed ? 12 : 2, themed ? 8 : 2);
    const int bw = themed ? 92 : 80;
    connect.setBounds (r.removeFromRight (bw).withSizeKeepingCentre (bw - 4, juce::jmin (32, r.getHeight())));
    r.removeFromRight (themed ? 4 : 0);
    approve.setBounds (r.removeFromRight (bw).withSizeKeepingCentre (bw - 4, juce::jmin (32, r.getHeight())));
    name.setBounds (r.removeFromTop (r.getHeight() / 2));
    detail.setBounds (r);
}

void TailnetView::connectTo (const juce::String& hostOrIp, const juce::String& label)
{
    juce::Component::SafePointer<TailnetView> safe (this);
    auto host = hostOrIp;
    // name resolution can block - do it off the message thread
    juce::Thread::launch ([safe, host, label, alive = alive] {
        const auto resolved = TailscaleStatus::resolveHost (host);
        const auto ip = TailscaleStatus::transportAddress (resolved);
        juce::MessageManager::callAsync ([safe, ip, host, label, alive] {
            if (! alive->load() || safe == nullptr) return;
            if (ip.isEmpty() || safe->processor.isAddressBlocked (ip) || ! safe->processor.tunnelReady()) {
               #if JUCE_ANDROID
                safe->addressErrorUntil = juce::Time::getMillisecondCounterHiRes() + 4500;
               #endif
                safe->tsStateLabel.setText (! safe->processor.tunnelReady() ? TRANS ("Waiting for Tailscale")
                    : TRANS ("Use an unblocked Tailscale IPv4 address or MagicDNS name"), juce::dontSendNotification);
                return;
            }
            // connecting to a device is an explicit approval of that device, and it is remembered
            // for auto-reconnect until the user disconnects it
            safe->processor.addApprovedAddress (ip, label);
            safe->processor.setAddressAutoReconnect (ip, true);
            safe->processor.connectRemotePeer (ip, tailsoncalePort);
            safe->rebuildRows();
        });
    });
}

#if JUCE_ANDROID
void TailnetView::updateTunnelLabel()
{
    if (juce::Time::getMillisecondCounterHiRes() < addressErrorUntil) return;
    using State = LanDiscovery::TunnelState;
    juce::String label;
    switch (LanDiscovery::tunnelState (processor.networkType(), processor.dataPaused(), processor.tunnelReady()))
    {
        case State::offline:   label = TRANS ("Offline"); break;
        case State::paused:    label = TRANS ("Data paused"); break;
        case State::waiting:   label = TRANS ("Waiting for Tailscale"); break;
        case State::connected:
            label = TRANS ("Tailscale connected");
            if (auto ip = processor.localTunnelIP(); ip.isNotEmpty()) label << "  " << ip;
            break;
    }
    tsStateLabel.setText (label, juce::dontSendNotification);
}
#endif

void TailnetView::startStatusQuery()
{
   #if JUCE_ANDROID
    addressErrorUntil = 0;
    updateTunnelLabel();
    rebuildRows();
   #else
    if (queryRunning.exchange (true)) return;
    juce::Component::SafePointer<TailnetView> safe (this);
    juce::Thread::launch ([safe, alive = alive] {
        auto st = TailscaleStatus::query();
        juce::MessageManager::callAsync ([safe, st, alive] {
            if (! alive->load() || safe == nullptr) return;
            safe->queryRunning = false;
            safe->status = st;
            juce::String s;
            if (! st.available)
                s = "Tailscale: " + st.error;
            else
                s = "Tailscale: " + st.backendState
                    + (st.self.hostName.isNotEmpty() ? "  |  " + TRANS ("this device:") + " " + st.self.hostName + " " + st.self.primaryIp() : juce::String());
            safe->tsStateLabel.setText (s, juce::dontSendNotification);
            safe->rebuildRows();
        });
    });
   #endif
}

void TailnetView::updateCaptureLabel()
{
    if (! SystemAudioCapture::isSupported()) {
        captureStatusLabel.setText (TRANS ("System audio capture is not available on this platform yet (receive only)."), juce::dontSendNotification);
        return;
    }
    const auto& cap = processor.getSystemAudioCapture();
    juce::String s;
    if (! processor.isSystemAudioCaptureEnabled())
        s = TRANS ("Off - the selected audio input is sent instead.");
    else {
        s = cap.getModeDescription();
        if (cap.isRunning())
            s << "  |  " << (cap.hasRecentSignal() ? TRANS ("audio playing") : TRANS ("silent"))
              << "  |  " << TRANS ("underruns") << " " << cap.getUnderrunCount();
        auto err = cap.getLastError();
        if (err.isNotEmpty()) s << "\n" << err;
    }
    captureStatusLabel.setText (s, juce::dontSendNotification);
}

void TailnetView::timerCallback()
{
    if (processor.appBackground() || !isShowing()) return;
    updateCaptureLabel();
    auto pending = processor.getPendingApprovalAddresses();
    if (pending != lastPending) rebuildRows();
   #if JUCE_ANDROID
    updateTunnelLabel();
   #else
    if (++tick % 10 == 0) startStatusQuery(); // tailscale state every 10 s
   #endif
}

void TailnetView::rebuildRows()
{
    rows.clear();
    lastPending = processor.getPendingApprovalAddresses();
    auto approved = processor.getAllApprovedAddresses();

    auto addRow = [this] (const juce::String& title, const juce::String& detail, const juce::String& ip, bool isApproved, bool canConnect) {
        auto* row = rows.add (new Row());
        row->name.setText (title, juce::dontSendNotification);
        row->name.setFont (juce::Font (14.0f, juce::Font::bold));
        row->detail.setText (detail, juce::dontSendNotification);
        row->detail.setFont (juce::Font (12.0f));
        if (auto* laf = dynamic_cast<TsLookAndFeel*> (&getLookAndFeel()))
            row->detail.setColour (juce::Label::textColourId, laf->palette().dim);
        row->approve.setButtonText (isApproved ? TRANS ("Revoke") : TRANS ("Approve"));
        row->connect.setButtonText (TRANS ("Connect"));
        row->connect.setEnabled (canConnect && ip.isNotEmpty());
        row->approve.setEnabled (ip.isNotEmpty());
        juce::Component::SafePointer<TailnetView> safe (this);
        row->approve.onClick = [safe, ip, isApproved, title] {
            if (safe == nullptr) return;
            if (isApproved) safe->processor.removeApprovedAddress (ip);
            else safe->processor.addApprovedAddress (ip, title);
            juce::MessageManager::callAsync ([safe] { if (safe) safe->rebuildRows(); });
        };
        row->connect.onClick = [safe, ip, title] { if (safe) safe->connectTo (ip, title); };
        for (auto* c : { (juce::Component*) &row->name, (juce::Component*) &row->detail, (juce::Component*) &row->approve, (juce::Component*) &row->connect })
            row->addAndMakeVisible (c);
        rowContainer.addAndMakeVisible (row);
    };

    // devices waiting for approval first
    for (auto& ip : lastPending) {
        juce::String name = ip;
        for (auto& peer : status.peers) if (peer.ips.contains (ip)) name = peer.hostName;
        addRow (TRANS ("Wants to connect:") + " " + name, ip + "  -  " + TRANS ("approve, then it can reconnect"), ip, false, false);
    }

    juce::StringArray shown;
    for (auto& peer : status.peers) {
        auto ip = peer.primaryIp();
        shown.add (ip);
        juce::String d = ip + "  |  " + (peer.online ? TRANS ("online") : TRANS ("offline"));
        if (peer.online) d << "  |  " << peer.connectionType();
        if (peer.os.isNotEmpty()) d << "  |  " << peer.os;
        addRow (peer.hostName, d, ip, approved.contains (ip), peer.online);
    }
    // approved devices that are not in the tailscale list (no CLI on this platform, or manual entry)
    for (auto& ip : approved)
        if (! shown.contains (ip))
            addRow (ip, TRANS ("approved (added manually)"), ip, true, true);

    resized();
}

} // namespace tailsoncale
