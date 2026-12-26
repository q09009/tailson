// SPDX-License-Identifier: GPLv3-or-later
// TailSON unit tests + optional hardware smoke test.
//   TailSONTests                 -> unit tests (no audio hardware, no network)
//   TailSONTests --capture-smoke -> starts real system audio capture for 3 s and reports
//                                       (add --expect-signal to fail when only silence was captured)

#include <JuceHeader.h>
#include "../Source/tailsoncale/CaptureFifo.h"
#include "../Source/tailsoncale/StreamPolicy.h"
#include "../Source/tailsoncale/LatencyDiagnostics.h"
#include "../Source/tailsoncale/TailscaleStatus.h"
#include "../Source/tailsoncale/SystemAudioCapture.h"
#include "../Source/tailsoncale/AutoReconnect.h"
#include "../Source/tailsoncale/Presence.h"
#include "../Source/tailsoncale/DesktopIntegration.h"
#include "../Source/tailsoncale/AutoOutput.h"
#include "../Source/tailsoncale/OutputDeviceMonitor.h"
#include "../Source/tailsoncale/AudioInputPolicy.h"
#include "../Source/tailsoncale/LanDiscovery.h"
#include "../Source/tailsoncale/DevicePolicy.h"

using namespace tailsoncale;

class CaptureFifoTests : public juce::UnitTest
{
public:
    CaptureFifoTests() : juce::UnitTest ("CaptureFifo", "TailSON") {}

    void runTest() override
    {
        beginTest ("silence until primed, then passes audio through at ratio ~1");
        {
            CaptureFifo f;
            f.prepare (48000, 2400, 512);
            std::vector<float> L (512), R (512);
            expect (! f.read (L.data(), R.data(), 512));
            expectEquals (L[0], 0.0f);

            std::vector<float> in (4800 * 2);
            for (int i = 0; i < 4800; ++i) { in[(size_t) i * 2] = (float) i; in[(size_t) i * 2 + 1] = (float) -i; }
            f.write (in.data(), 4800);
            expect (f.read (L.data(), R.data(), 512));
            expectWithinAbsoluteError (L[1] - L[0], 1.0f, 0.01f);
            expectWithinAbsoluteError (R[0], -L[0], 1.0e-4f);
        }

        beginTest ("long run with drifting producer keeps fill bounded and never underruns");
        {
            // producer runs 0.1 % fast (1000 ppm, far worse than real crystals ~50 ppm)
            CaptureFifo f;
            const int block = 480, target = 2400;
            f.prepare (48000, target, block);
            std::vector<float> in (block * 2 * 2, 0.25f), L (block), R (block);
            double owed = 0.0;
            int minFill = 1 << 30, maxFill = 0;
            for (int i = 0; i < 20000; ++i) { // 200 s of audio at 48 kHz
                owed += block * 1.001;
                const int n = (int) owed; owed -= n;
                f.write (in.data(), n);
                f.read (L.data(), R.data(), block);
                if (i > 2000) { minFill = juce::jmin (minFill, f.getNumReady()); maxFill = juce::jmax (maxFill, f.getNumReady()); }
            }
            expectEquals (f.getUnderrunCount(), 0);
            expectEquals (f.getOverrunCount(), 0);
            expect (maxFill < target * 3, "fill grew unbounded: " + juce::String (maxFill));
            expect (minFill > 0, "fill hit zero");
            expect (f.getCurrentRatio() > 1.0 && f.getCurrentRatio() <= 1.0 + CaptureFifo::maxRatioDev + 1e-9);
        }

        beginTest ("slow producer is tracked too");
        {
            CaptureFifo f;
            const int block = 480, target = 2400;
            f.prepare (48000, target, block);
            std::vector<float> in (block * 2 * 2, 0.25f), L (block), R (block);
            double owed = 0.0;
            for (int i = 0; i < 20000; ++i) {
                owed += block * 0.9995;
                const int n = (int) owed; owed -= n;
                f.write (in.data(), n);
                f.read (L.data(), R.data(), block);
            }
            expectEquals (f.getUnderrunCount(), 0);
            expect (f.getCurrentRatio() < 1.0);
        }

        beginTest ("underrun yields silence and re-primes");
        {
            CaptureFifo f;
            f.prepare (4800, 960, 480);
            std::vector<float> in (960 * 2, 0.5f), L (480), R (480);
            f.write (in.data(), 960);
            expect (f.read (L.data(), R.data(), 480));
            expect (! f.read (L.data(), R.data(), 480)); // not enough left (needs lookahead)
            expectEquals (L[10], 0.0f);
            expectEquals (f.getUnderrunCount(), 1);
        }

        beginTest ("Android capture starts with two chunks of headroom and backs off on starvation");
        {
            CaptureFifo f;
            constexpr int chunk = 480;
            std::vector<float> in (chunk * 2, 0.3f), left (chunk), right (chunk);
            f.prepare (48000, 3 * chunk, chunk, 5 * chunk);
            auto read = [&] { return f.read (left.data(), right.data(), chunk); };
            for (int i = 0; i < 100; ++i)
            {
                f.write (in.data(), chunk);
                expect (read() == (i >= 2));
            }
            expectEquals (f.getUnderrunCount(), 0);
            expect (read());
            expect (! read());
            expectEquals (f.getTarget(), 5 * chunk);
            for (int i = 0; i < 4; ++i)
            {
                f.write (in.data(), chunk);
                expect (read() == (i == 3));
            }
            expectEquals (f.getUnderrunCount(), 1);
        }

        beginTest ("writer drops excess instead of corrupting when full");
        {
            CaptureFifo f;
            f.prepare (1000, 100, 64);
            std::vector<float> in (5000 * 2, 0.1f);
            f.write (in.data(), 5000);
            expect (f.getNumReady() <= 999);
            expectEquals (f.getOverrunCount(), 1);
        }
    }
};

class TailscaleStatusTests : public juce::UnitTest
{
public:
    TailscaleStatusTests() : juce::UnitTest ("TailscaleStatus", "TailSON") {}

    void runTest() override
    {
        beginTest ("parse tailscale status --json");
        {
            // shape taken from `tailscale status --json` (trimmed)
            const char* json = R"({
              "Version": "1.76.1", "BackendState": "Running", "MagicDNSSuffix": "tail1234.ts.net",
              "Self": { "HostName": "desktop", "DNSName": "desktop.tail1234.ts.net.", "OS": "windows",
                        "TailscaleIPs": ["fd7a:115c:a1e0::1", "100.101.102.103"], "Online": true },
              "Peer": {
                "nodekey:aaa": { "HostName": "galaxy-s24", "DNSName": "galaxy-s24.tail1234.ts.net.", "OS": "android",
                                 "TailscaleIPs": ["100.64.0.5", "fd7a:115c:a1e0::5"], "Online": true, "Active": true,
                                 "CurAddr": "192.168.0.23:41641", "Relay": "tok" },
                "nodekey:bbb": { "HostName": "laptop", "DNSName": "laptop.tail1234.ts.net.", "OS": "windows",
                                 "TailscaleIPs": ["100.64.0.9"], "Online": true, "Active": true, "CurAddr": "", "Relay": "fra" },
                "nodekey:ccc": { "HostName": "old-tablet", "TailscaleIPs": ["100.64.0.7"], "Online": false }
              }
            })";
            auto st = TailscaleStatus::parseStatusJson (json);
            expect (st.available);
            expect (st.isRunning());
            expectEquals (st.magicDnsSuffix, juce::String ("tail1234.ts.net"));
            expectEquals (st.self.primaryIp(), juce::String ("100.101.102.103")); // IPv4 preferred
            expectEquals (st.self.dnsName, juce::String ("desktop.tail1234.ts.net"));
            expectEquals (st.peers.size(), 3);
            expectEquals (st.peers[0].hostName, juce::String ("galaxy-s24")); // online first, then by name
            expectEquals (st.peers[0].connectionType(), juce::String ("direct"));
            expectEquals (st.peers[1].hostName, juce::String ("laptop"));
            expectEquals (st.peers[1].connectionType(), juce::String ("relay (DERP fra)"));
            expectEquals (st.peers[2].hostName, juce::String ("old-tablet"));
            expect (! st.peers[2].online);
            expectEquals (st.peers[2].connectionType(), juce::String ("idle"));
        }

        beginTest ("garbage input is reported, not crashed on");
        {
            auto st = TailscaleStatus::parseStatusJson ("tailscale: not running");
            expect (! st.available);
            expect (st.error.isNotEmpty());
            expect (! st.isRunning());
        }

        beginTest ("tailscale address ranges");
        {
            expect (TailscaleStatus::isTailscaleAddress ("100.64.0.1"));
            expect (TailscaleStatus::isTailscaleAddress ("100.127.255.254"));
            expect (! TailscaleStatus::isTailscaleAddress ("100.128.0.1"));
            expect (! TailscaleStatus::isTailscaleAddress ("192.168.0.1"));
            expect (TailscaleStatus::isTailscaleAddress ("fd7a:115c:a1e0::abcd"));
            expect (! TailscaleStatus::isTailscaleAddress ("100.64.x.1"));
        }

        beginTest ("resolveHost passes numeric addresses through");
        {
            expectEquals (TailscaleStatus::resolveHost ("100.64.0.5"), juce::String ("100.64.0.5"));
            expect (TailscaleStatus::resolveHost ("localhost").isNotEmpty());
        }
    }
};

class ReconnectPolicyTests : public juce::UnitTest
{
public:
    ReconnectPolicyTests() : juce::UnitTest ("ReconnectPolicy", "TailSON") {}

    using P = tailsoncale::ReconnectPolicy;
    using A = P::Action;

    static P::Observation up (double sinceMs, uint32_t resume = 0)
    {
        P::Observation o; o.exists = true; o.sessionUp = true; o.sessionUpMs = sinceMs; o.reachable = true; o.resumeCount = resume;
        return o;
    }

    void runTest() override
    {
        const juce::String addr ("100.64.0.5");

        beginTest ("missing peer is invited with exponential backoff capped at 60 s");
        {
            P p (1);
            P::Observation none;
            juce::Array<double> inviteTimes;
            for (double t = 0; t <= 300000; t += 1000)
                if (p.update (addr, none, t) == A::Invite) inviteTimes.add (t);
            expect (inviteTimes.size() >= 6);
            expectEquals (inviteTimes[0], 0.0);
            expectEquals (inviteTimes[1], 2000.0);
            expectEquals (inviteTimes[2], 6000.0);   // +4 s
            expectEquals (inviteTimes[3], 14000.0);  // +8 s
            for (int i = 1; i < inviteTimes.size(); ++i)
                expect (inviteTimes[i] - inviteTimes[i - 1] <= P::maxBackoffMs);
            expectEquals (inviteTimes.getLast() - inviteTimes[inviteTimes.size() - 2], P::maxBackoffMs);
        }

        beginTest ("established session needs nothing; unreachable peer is left to the pings");
        {
            P p (2);
            for (double t = 0; t < 60000; t += 1000)
                expect (p.update (addr, up (0), t) == A::None);
            P::Observation gone = up (0); gone.reachable = false;
            for (double t = 60000; t < 200000; t += 1000)
                expect (p.update (addr, gone, t) == A::None);
        }

        beginTest ("reachable but not accepted (e.g. waiting for approval) is re-invited with backoff");
        {
            P p (3);
            P::Observation o; o.exists = true; o.reachable = true;
            int invites = 0;
            for (double t = 0; t < 30000; t += 1000)
                if (p.update (addr, o, t) == A::Invite) ++invites;
            expect (invites >= 3 && invites <= 5, juce::String (invites));
            // accepted -> stops, and backoff restarts from the minimum next time
            for (double t = 30000; t < 40000; t += 1000)
                expect (p.update (addr, up (30000), t) == A::None);
            expect (p.update (addr, o, 40000) == A::Invite);
            expect (p.update (addr, o, 41000) == A::None);
            expect (p.update (addr, o, 42000) == A::Invite);
        }

        beginTest ("resume after a silent gap: jittered drop, pause, then a fresh invite");
        {
            P p (4);
            expect (p.update (addr, up (0, 0), 0) == A::None);
            double disconnectAt = -1, inviteAt = -1;
            for (double t = 100000; t < 120000; t += 100)
            {
                auto obs = up (0, 1); // stale session from before the gap
                if (disconnectAt >= 0) { obs.sessionUp = false; }
                auto a = p.update (addr, obs, t);
                if (a == A::Disconnect) { expect (disconnectAt < 0); disconnectAt = t; }
                if (a == A::Invite) { inviteAt = t; break; }
            }
            expect (disconnectAt >= 100000 + 500 && disconnectAt <= 100000 + P::maxJitterMs + 100, juce::String (disconnectAt));
            expect (inviteAt - disconnectAt >= P::reinviteDelayMs, juce::String (inviteAt - disconnectAt));
        }

        beginTest ("resume but the other side already re-established the session: no drop");
        {
            P p (5);
            expect (p.update (addr, up (0, 0), 0) == A::None);
            for (double t = 100000; t < 110000; t += 100)
                expect (p.update (addr, up (100000 + 200, 1), t) == A::None); // came up after the resume
            P q (6);
            expect (q.update (addr, up (0, 0), 0) == A::None);
            for (double t = 100000; t < 110000; t += 100)
                expect (q.update (addr, up (100000 - 1000, 1), t) == A::None); // came up just before we noticed
        }

        beginTest ("a resumed audio stream is not disconnected after a network change");
        {
            P p (8);
            p.update (addr, up (0), 0);
            auto stream = up (0, 1);
            expect (p.update (addr, stream, 10000) == A::None);
            stream.streamResponded = true;
            for (double t = 11000; t <= 17000; t += 1000)
                expect (p.update (addr, stream, t) == A::None);
            // A subsequent restart has only generic pings, so it still needs repair.
            expect (p.update (addr, up (0, 2), 30000) == A::None);
            expect (p.update (addr, up (0, 2), 33000) == A::Disconnect);
            expect (p.update (addr, up (33500, 2), 34000) == A::None);
            expect (p.update (addr, up (33500, 2), 35000) == A::None);
        }

        beginTest ("jitter differs between devices");
        {
            juce::Array<double> drops;
            for (int seed = 10; seed < 20; ++seed)
            {
                P p (seed);
                p.update (addr, up (0, 0), 0);
                for (double t = 100000; t < 110000; t += 100)
                    if (p.update (addr, up (0, 1), t) == A::Disconnect) { drops.addIfNotAlreadyThere (t); break; }
            }
            expect (drops.size() > 1);
        }

        beginTest ("forget and resetBackoff");
        {
            P p (7);
            P::Observation none;
            expect (p.update (addr, none, 0) == A::Invite);
            expect (p.update (addr, none, 1000) == A::None);
            p.resetBackoff();
            expect (p.update (addr, none, 1000) == A::Invite);
            p.forget (addr);
            expect (p.update (addr, none, 1500) == A::Invite);
        }
    }
};

class PresenceTests : public juce::UnitTest
{
public:
    PresenceTests() : juce::UnitTest ("Presence", "TailSON") {}

    static PresenceInfo output (const char* name, juce::int64 dev, juce::int64 t)
    {
        PresenceInfo p;
        p.name = name; p.deviceId = dev; p.isOutput = true;
        p.claim = { t, dev };
        p.newestClaim = p.claim;
        return p;
    }

    void runTest() override
    {
        beginTest ("JSON round trip keeps every field, rejects garbage");
        {
            auto p = output ("galaxy-s24", 0x7123456789abcdefLL, 1765500000123LL);
            p.joined = false; p.canSend = true;
            PresenceInfo q;
            expect (PresenceInfo::fromJson (p.toJson(), q));
            expectEquals (q.name, p.name);
            expect (q.deviceId == p.deviceId);
            expect (q.isOutput && q.claim == p.claim && q.newestClaim == p.newestClaim && q.canSend && ! q.joined);

            expect (! q.headphones && q.headphonesName.isEmpty() && ! q.autoOutput);

            p.headphones = true; p.headphonesName = "Galaxy Buds2 Pro"; p.autoOutput = true;
            expect (PresenceInfo::fromJson (p.toJson(), q));
            expect (q.headphones && q.headphonesName == "Galaxy Buds2 Pro" && q.autoOutput);

            expect (q.peers.isEmpty());
            p.peers = { "100.101.102.103", "fd7a:115c:a1e0::1" };
            expect (PresenceInfo::fromJson (p.toJson(), q));
            expect (q.peers == p.peers);
            p.peers.clear();
            for (int i = 0; i < 40; ++i) p.peers.add ("100.64.0." + juce::String (i));
            expect (PresenceInfo::fromJson (p.toJson(), q));
            expectEquals (q.peers.size(), PresenceInfo::maxPeers);   // capped
            expect (PresenceInfo::fromJson ("{\"v\":1,\"name\":\"x\",\"peers\":[\"100.64.0.1\",7,\"\"]}", q));
            expect (q.peers == juce::StringArray { "100.64.0.1" }); // non-strings and empty entries are dropped

            expect (! PresenceInfo::fromJson ("not json", q));
            expect (! PresenceInfo::fromJson ("{\"name\":\"x\"}", q));   // no version
            PresenceInfo notOut;
            notOut.name = "pc"; notOut.claim = { 5, 1 };                  // stale claim while not output is dropped
            expect (PresenceInfo::fromJson (notOut.toJson(), q) && ! q.claim.isValid() && ! q.isOutput);
        }

        beginTest ("current output = fresh device with the newest claim");
        {
            PresenceTable t;
            expect (t.currentOutput (0).isEmpty());
            t.update ("100.1.1.1", output ("phone", 1, 1000), 0);
            t.update ("100.1.1.2", output ("laptop", 2, 2000), 0);
            PresenceInfo pc; pc.name = "pc";
            t.update ("100.1.1.3", pc, 0);
            expectEquals (t.currentOutput (5000), juce::String ("100.1.1.2"));
            t.update ("100.1.1.1", output ("phone", 1, 1000), 9000);
            expectEquals (t.currentOutput (12000), juce::String ("100.1.1.1"));   // laptop went stale
            expect (t.currentOutput (25000).isEmpty());
            expect (t.isRunning ("100.1.1.1", 12000) && ! t.isRunning ("100.1.1.2", 12000));
        }

        beginTest ("claims: newer claim wins, own claim never makes us step down, clock skew handled");
        {
            OutputClaim mine { 1000, 1 };
            expect (! shouldStepDown (mine, mine));
            expect (shouldStepDown (mine, { 1001, 2 }));
            expect (! shouldStepDown (mine, { 999, 2 }));
            expect (shouldStepDown (mine, { 1000, 2 }));      // same time: higher id wins
            expect (! shouldStepDown ({}, { 5000, 2 }));       // not output

            // our clock is behind a claim we already saw: new claim still wins
            auto c = makeOutputClaim (500, 7, { 1000, 1 });
            expect (c.newerThan ({ 1000, 1 }) && c.id == 7);
            expectEquals (makeOutputClaim (3000, 7, { 1000, 1 }).timeMs, (juce::int64) 3000);

            PresenceTable t;
            PresenceInfo gossip; gossip.name = "pc"; gossip.newestClaim = { 4000, 3 };
            t.update ("a", output ("phone", 1, 1000), 0);
            t.update ("b", gossip, 0);
            expect (t.newestClaim() == OutputClaim { 4000, 3 });
        }

        beginTest ("join decisions");
        {
            PresenceTable t;
            using K = JoinDecision::Kind;
            expect (decideJoin (true, false, {}, t, 0).kind == K::Stay);           // no output yet: wait
            expect (decideJoin (false, false, "x", t, 0).kind == K::Leave);
            expect (decideJoin (true, true, "x", t, 0).kind == K::Leave);          // became output

            t.update ("phone", output ("phone", 1, 1000), 0);
            auto d = decideJoin (true, false, {}, t, 1000);
            expect (d.kind == K::Switch && d.target == "phone");
            expect (decideJoin (true, false, "phone", t, 1000).kind == K::Stay);

            // output moves to the laptop
            t.update ("laptop", output ("laptop", 2, 2000), 2000);
            d = decideJoin (true, false, "phone", t, 2000);
            expect (d.kind == K::Switch && d.target == "laptop");

            // target offline (stale): keep it, auto-reconnect will bring it back
            PresenceTable t2;
            t2.update ("phone", output ("phone", 1, 1000), 0);
            expect (decideJoin (true, false, "phone", t2, 60000).kind == K::Stay);

            // target still running but no longer output
            PresenceInfo off; off.name = "phone";
            t2.update ("phone", off, 61000);
            expect (decideJoin (true, false, "phone", t2, 61000).kind == K::Leave);
        }
    }
};

class LaunchAtLoginTests : public juce::UnitTest
{
public:
    LaunchAtLoginTests() : juce::UnitTest ("LaunchAtLogin", "TailSON") {}

    void runTest() override
    {
        using tailsoncale::LaunchAtLogin;
        beginTest ("support matches platform");
       #if JUCE_WINDOWS
        expect (LaunchAtLogin::isSupported());

        // touches the real per-user Run key, so always restore what was there
        const juce::String key ("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Run\\TailSON");
        const bool had = juce::WindowsRegistry::valueExists (key);
        const auto previous = juce::WindowsRegistry::getValue (key);

        beginTest ("enable writes a quoted exe path with the tray argument");
        expect (LaunchAtLogin::setEnabled (true));
        expect (LaunchAtLogin::isEnabled());
        const auto cmd = juce::WindowsRegistry::getValue (key);
        expect (cmd.startsWithChar ('"'));
        expect (cmd.endsWith (juce::String ("\" ") + LaunchAtLogin::trayArgument));
        expect (cmd.contains (juce::File::getSpecialLocation (juce::File::currentExecutableFile).getFullPathName()));

        beginTest ("stale path is refreshed");
        juce::WindowsRegistry::setValue (key, juce::String ("\"C:\\old\\TailSON.exe\" --tray"));
        LaunchAtLogin::refreshPathIfEnabled();
        expectEquals (juce::WindowsRegistry::getValue (key), cmd);

        beginTest ("disable removes the entry");
        expect (LaunchAtLogin::setEnabled (false));
        expect (! LaunchAtLogin::isEnabled());

        if (had) juce::WindowsRegistry::setValue (key, previous);
       #else
        expect (! LaunchAtLogin::isSupported());
        expect (! LaunchAtLogin::isEnabled());
       #endif
    }
};

class LanDiscoveryTests : public juce::UnitTest
{
public:
    LanDiscoveryTests() : juce::UnitTest ("LanDiscovery", "TailSON") {}

    void runTest() override
    {
        using tailsoncale::LanDiscovery;
        beginTest ("mobile tunnel status prioritises connectivity and data policy over a cached binding");
        using State = LanDiscovery::TunnelState;
        expect (LanDiscovery::tunnelState (LanDiscovery::offline, true, true) == State::offline);
        expect (LanDiscovery::tunnelState (LanDiscovery::cellular, true, true) == State::paused);
        expect (LanDiscovery::tunnelState (LanDiscovery::wifi, false, false) == State::waiting);
        expect (LanDiscovery::tunnelState (LanDiscovery::wifi, false, true) == State::connected);
        expect (LanDiscovery::tunnelState (LanDiscovery::metered, false, true) == State::connected);

        beginTest ("only unique Tailscale addresses are kept");
        const auto a = LanDiscovery::parseAddresses ("100.101.102.103\n192.168.0.10\n\n  100.101.102.103 \n"
                                                    "fd7a:115c:a1e0::1\nnot an ip\n100.200.1.1\n100.64.0.1\n");
        expectEquals (a.size(), 3);
        expectEquals (a[0], juce::String ("100.101.102.103"));
        expectEquals (a[1], juce::String ("fd7a:115c:a1e0::1"));
        expectEquals (a[2], juce::String ("100.64.0.1"));

        beginTest ("empty input");
        expect (LanDiscovery::parseAddresses ({}).isEmpty());

        beginTest ("support matches platform");
       #if JUCE_ANDROID
        expect (LanDiscovery::isSupported());
       #else
        expect (! LanDiscovery::isSupported());
        expect (LanDiscovery::poll (11000).isEmpty());
       #endif
    }
};

class AutoOutputTests : public juce::UnitTest
{
public:
    AutoOutputTests() : juce::UnitTest ("AutoOutput", "TailSON") {}

    void runTest() override
    {
        using namespace tailsoncale;
        using E = HeadphoneTransitions::Event;
        using A = AutoOutputAction;

        beginTest ("headphones already connected at start never fire; changes need two equal readings");
        {
            HeadphoneTransitions t;
            expect (t.update (true) == E::None);   // first reading only sets the state
            expect (t.update (true) == E::None);
            expect (t.update (false) == E::None);  // one reading is not enough (Bluetooth blips)
            expect (t.update (true) == E::None);   // ...and a blip resets the count
            expect (t.update (false) == E::None);
            expect (t.update (false) == E::Disconnected);
            expect (! t.connected());
            expect (t.update (false) == E::None);
            expect (t.update (true) == E::None);
            expect (t.update (true) == E::Connected);
        }

        beginTest ("connect claims output, disconnect gives back only what auto switching took");
        {
            AutoOutputState s;
            expect (decideAutoOutput (E::Connected, false, false, false, true, s) == A::None);   // turned off
            expect (decideAutoOutput (E::Connected, true, true, false, true, s) == A::None);     // already output
            expect (! s.autoClaimed);
            expect (decideAutoOutput (E::Disconnected, true, true, false, true, s) == A::None);  // user made it output

            expect (decideAutoOutput (E::Connected, true, false, false, true, s) == A::ClaimOutput);
            expect (s.autoClaimed && ! s.rejoinAfter);
            expect (decideAutoOutput (E::Disconnected, true, true, false, true, s) == A::ReleaseOutput);
            expect (! s.autoClaimed);
        }

        beginTest ("a device that was sharing goes back to sharing - unless the platform has to ask first");
        {
            AutoOutputState s;
            expect (decideAutoOutput (E::Connected, true, false, true, true, s) == A::ClaimOutput);
            expect (decideAutoOutput (E::Disconnected, true, true, false, true, s) == A::ReleaseOutputAndRejoin);

            AutoOutputState android;
            expect (decideAutoOutput (E::Connected, true, false, true, false, android) == A::ClaimOutput);
            expect (! android.rejoinAfter);
            expect (decideAutoOutput (E::Disconnected, true, true, false, false, android) == A::ReleaseOutput);
        }

        beginTest ("stepping down because headphones moved elsewhere");
        {
            AutoOutputState s;
            decideAutoOutput (E::Connected, true, false, true, true, s);
            expect (autoOutputSteppedDown (s));
            expect (! s.autoClaimed);
            expect (! autoOutputSteppedDown (s));   // a user-chosen output never rejoins by itself
        }
    }
};

class SoundServerBufferTests : public juce::UnitTest
{
public:
    SoundServerBufferTests() : juce::UnitTest ("SoundServerBuffer", "TailSON") {}

    void runTest() override
    {
        beginTest ("ALSA outputs through PipeWire/Pulse get a block size floor");
        expectEquals (soundServerMinimumBlockSize ("ALSA", "Default ALSA Output (PipeWire)"), 1024);
        expectEquals (soundServerMinimumBlockSize ("ALSA", "PipeWire Sound Server"), 1024);
        expectEquals (soundServerMinimumBlockSize ("ALSA", "Pulseaudio output"), 1024);

        beginTest ("direct hardware and other device types are left alone");
        expectEquals (soundServerMinimumBlockSize ("ALSA", "HDA Intel PCH, ALC257 Analog"), 0);
        expectEquals (soundServerMinimumBlockSize ("JACK", "PipeWire"), 0);
        expectEquals (soundServerMinimumBlockSize ("Windows Audio", "Speakers"), 0);
    }
};

class DevicePolicyTests : public juce::UnitTest
{
public:
    DevicePolicyTests() : juce::UnitTest ("DevicePolicy", "TailSON") {}

    void runTest() override
    {
        const juce::String phone ("100.65.1.2"), tablet ("100.65.1.3");
        beginTest ("Sleep only for background standby, wake ahead of a requested output");
        expect (DevicePolicy::needsAudio (false, false, false, false));
        expect (!DevicePolicy::needsAudio (true, false, false, false));
        expect (DevicePolicy::needsAudio (true, false, true, false));
        expect (DevicePolicy::needsAudio (true, true, false, false));
        expect (DevicePolicy::needsAudio (true, false, false, true));
        beginTest ("Stop sending early without discarding the reconnect session");
        expect (!DevicePolicy::mediaReady (false, 1000, 1001));
        expect (DevicePolicy::mediaReady (true, 1000, 4100));
        expect (!DevicePolicy::mediaReady (true, 1000, 4200));
        expect (DevicePolicy::connected (true, 1000, 4200, ReconnectPolicy::silentGapMs));
        expect (DevicePolicy::mediaReady (true, 4250, 4300));
        beginTest ("Membership stays private and does not start audio");
        {
            PresenceInfo p, q;
            p.deviceId = 23456789123456789LL;
            p.session = "member";
            p.revision = 3;
            p.grants = 2;
            p.stamp = 1234;
            p.remoteAvailable = true;
            p.request = {"new", "receiver", 1245, 7, ControlAction::output, 0};
            p.ack = "last";
            p.result = ControlResult::pending;
            expect (PresenceInfo::fromJson (p.toJson(), q));
            expect (q.participating() && !q.joined && !q.isOutput && q.deviceId == p.deviceId);
            expect (q.remoteAvailable && q.revision == 3 && q.grants == 2 && q.stamp == 1234);
            expect (q.request.session == "receiver" && q.request.action == ControlAction::output);
            expect (q.ack == "last" && q.result == ControlResult::pending);
            expect (PresenceInfo::fromJson (p.discoveryJson(), q));
            expect (!q.participating() && q.request.id.isEmpty() && q.ack.isEmpty() && !q.grants);
        }
        beginTest ("Role commands require fresh consent, matching session and independent grants");
        {
            using A = ControlAction;
            using R = ControlResult;
            ControlRequest r {"id", "current", 100, 3, A::input, 0};
            auto test = [&] (int grants, bool playing = false, bool sending = false, bool wifi = true) {
                return ControlPolicy::check (r, "current", 3, 200, grants, sending, playing, wifi);
            };
            expect (test (0) == R::denied && test (2) == R::denied);
            expect (test (1) == R::applied && test (1, true) == R::denied);
            expect (test (3, true) == R::applied && test (3, false, false, false) == R::denied);
            expect (ControlPolicy::check (r, "current", 4, 200, 3, false, false, true) == R::stale);
            expect (ControlPolicy::check (r, "new", 3, 200, 3, false, false, true) == R::stale);
            expect (ControlPolicy::check (r, "current", 3, 16000, 3, false, false, true) == R::stale);
            r.action = A::output;
            expect (test (2) == R::applied && test (2, false, true) == R::denied);
            expect (test (3, false, false, false) == R::denied);
            r.action = A::idle;
            expect (test (1, false, true, false) == R::applied && test (1, true) == R::denied);
            r.action = A::volume;
            r.value = 201;
            expect (test (2, true) == R::stale);
            r.value = 90;
            expect (test (2, true) == R::applied && test (1, true) == R::denied);
            r.action = A::mute;
            expect (test (2, true) == R::stale);
            r.value = 1;
            expect (test (2, true) == R::applied);
        }
        beginTest ("Mute and output readiness survive outages independently of per-device settings");
        for (bool output : {false, true})
            for (bool master : {false, true})
                for (bool individual : {false, true})
                    for (bool noisy : {false, true}) {
                        const bool audible = output && !master && individual && !noisy;
                        expect (DevicePolicy::canReceive (output, master, individual, noisy, 100, 101) == audible);
                        expect (!DevicePolicy::canReceive (output, master, individual, noisy, 100, 1600));
                        expect (DevicePolicy::canReceive (output, master, individual, noisy, 1600, 1601) == audible);
                    }
        expect (!DevicePolicy::canReceive (true, false, true, false, 0, 500));
        expect (DevicePolicy::canReceive (true, false, true, false, 0xfffffff0u, 20));

        beginTest ("Recover a lost invite or uninvite without repeating stable controls");
        expect (DevicePolicy::retryReceive (false, 1, 0, 100, 2100));
        expect (DevicePolicy::retryReceive (true, 0, 0, 100, 2100));
        expect (!DevicePolicy::retryReceive (true, 0, 0, 100, 2099));
        expect (!DevicePolicy::retryReceive (false, 0, 0, 100, 2100));
        expect (!DevicePolicy::retryReceive (true, 1, 2050, 100, 2100));
        expect (DevicePolicy::retryReceive (false, -1, 2000, 100, 2100));
        expect (!DevicePolicy::retryReceive (false, -1, 2000, 100, 4500));

        beginTest ("Unapproved discovery only carries the active output claim");
        auto full = PresenceTests::output ("Private phone", 3, 1000);
        full.headphones = full.autoOutput = full.canSend = true;
        full.headphonesName = "Private headset";
        full.peers.add (tablet);
        full.newestClaim = { 2000, 9 };
        PresenceInfo limited;
        expect (PresenceInfo::fromJson (full.discoveryJson(), limited));
        expect (limited.isOutput && limited.claim == full.claim && limited.deviceId == full.deviceId);
        expect (limited.name != full.name && limited.peers.isEmpty() && !limited.newestClaim.isValid());
        expect (!limited.headphones && !limited.canSend && !limited.autoOutput && limited.headphonesName.isEmpty());
        full.isOutput = false;
        full.joined = true;
        expect (PresenceInfo::fromJson (full.discoveryJson(), limited));
        expect (!limited.joined && !limited.claim.isValid() && limited.deviceId == 0);
        expect (PresenceInfo::fromJson (full.toJson(), limited) && limited.headphones && limited.joined);

        beginTest ("Metered traffic accumulates across handoffs and warns once per session");
        DataUsage usage;
        usage.add (100);
        expect (usage.update (true, 10) == 0 && usage.session == 0);
        usage.count = true;
        usage.add (9999999);
        expect (usage.update (true, 10) == 0);
        usage.count = false;
        usage.add (1000);
        expect (usage.update (true, 10) == 0 && usage.session == 9999999);
        usage.count = true;
        usage.add (1);
        expect (usage.update (true, 10) == 10);
        usage.add (300);
        expect (usage.update (true, 10) == 0 && usage.total == 10000300);
        expect (usage.update (false, 10) == 0);
        expect (usage.update (true, 10) == 0 && usage.session == 0 && usage.total == 10000300);
        usage.add (10000000);
        expect (usage.update (true, 0) == 0);
        expect (usage.update (true, 10) == 10 && usage.total == 20000300);

        beginTest ("Metered and unknown networks require a current manual role");
        for (bool manual : {false, true})
            for (bool joined : {false, true})
                for (bool output : {false, true}) {
                    expect (DevicePolicy::allowTraffic (true, manual, joined, output));
                    expect (DevicePolicy::allowTraffic (false, manual, joined, output)
                            == (manual && (joined || output)));
                }
        DevicePolicy access;
        PresenceTable presence;
        using Kind = JoinDecision::Kind;
        auto decide = [&] (const juce::String& target) {
            return decideJoin (true, false, target, presence.trustedOutputs (access.outputs, 500), 500);
        };

        beginTest ("discovery and incoming approval cannot grant output consent");
        presence.update (phone, PresenceTests::output ("phone", 1, 100), 10);
        expectEquals (presence.currentOutput (500), phone);
        expect (! access.mayConnect (phone));
        expect (decide ({}).kind == Kind::Stay);
        expect (access.approve (phone, false));
        expect (access.mayConnect (phone));
        expect (! access.mayRoute (phone, true, phone));
        expect (decide ({}).kind == Kind::Stay);
        expect (access.approve (phone, true));
        expect (decide ({}).target == phone);
        expect (access.mayRoute (phone, true, phone));
        expect (! access.mayRoute (phone, false, phone));
        expect (! access.mayRoute (phone, false, {}));
        expect (! access.mayRoute (phone, true, {}));

        beginTest ("automatic handoff requires a fresh direct claim from a trusted output");
        presence.update (tablet, PresenceTests::output ("tablet", 2, 200), 100);
        expect (decide (phone).kind == Kind::Stay);
        auto news = PresenceTests::output ("phone", 1, 100);
        news.newestClaim = { 9000, 3 };
        presence.update (phone, news, 101);
        expect (presence.trustedOutputs (access.outputs, 500).newestClaim() == news.claim);
        expect (access.approve (tablet, true));
        expectEquals (decide (phone).target, tablet);
        expect (! access.mayRoute (phone, true, tablet));
        expect (access.mayRoute (tablet, true, tablet));
        expect (presence.trustedOutputs (access.outputs, 15000).currentOutput (15000).isEmpty());
        auto mismatch = PresenceTests::output ("tablet", 2, 200);
        mismatch.claim.id = 3;
        presence.update (tablet, mismatch, 102);
        expect (decide (phone).kind == Kind::Stay);

        beginTest ("revoke cancels routing and reconnect while preserving unrelated devices");
        access.revoke (phone);
        expect (! access.mayConnect (phone));
        expect (! access.mayRoute (phone, true, phone));
        expect (! access.mayRoute (phone, false, {}));
        expect (access.mayConnect (tablet));
        expect (decide ({}).kind == Kind::Stay);
        expect (access.approve (phone, false));
        expect (! access.mayRoute (phone, true, phone));

        beginTest ("a blocked address stays out of discovery and cannot reapprove itself");
        access.block (tablet);
        presence.erase (tablet);
        expect (! presence.addresses().contains (tablet));
        expect (! access.mayConnect (tablet));
        expect (! access.approve (tablet, true));
        expect (! access.outputs.contains (tablet));
        access.blocked.removeString (tablet);
        expect (! access.mayConnect (tablet));

        beginTest ("master and peer mute take precedence on every role tick");
        for (bool route : { false, true })
            for (bool muted : { false, true })
                for (bool peer : { false, true })
                    expect (DevicePolicy::canSend (route, muted, peer) == (route && !muted && peer));

        beginTest ("queued invite, confirmed session, silence timeout and resumed session");
        constexpr double gap = ReconnectPolicy::silentGapMs;
        expect (! DevicePolicy::connected (false, 1, 2, gap));
        expect (DevicePolicy::connected (true, 1, gap, gap));
        expect (! DevicePolicy::connected (true, 1, gap + 1, gap));
        expect (DevicePolicy::connected (true, gap + 2, gap + 3, gap));

        beginTest ("only canonical Tailnet IPv4 destinations reach JUCE datagrams");
        for (auto bad : { "", "127.0.0.1", "192.168.0.1", "100.63.255.255", "100.128.0.0",
                          "100.64.1.999", "100.64.1", "100.64.01.1", "100.64.0.1:11000",
                          "100.64.0.1 ", "::ffff:127.0.0.1", "fd7a:115c:a1e0::2" }) {
            expect (TailscaleStatus::transportAddress (bad).isEmpty(), bad);
            expect (! access.approve (bad, true), bad);
        }
        expect (! TailscaleStatus::isTailscaleAddress ("fd7a:115c:a1e0:garbage"));
        expectEquals (TailscaleStatus::transportAddress ("::ffff:100.64.0.1"), juce::String ("100.64.0.1"));
        expectEquals (TailscaleStatus::transportAddress ("100.127.255.255"), juce::String ("100.127.255.255"));
    }
};

static DevicePolicyTests devicePolicyTests;
class DelayTests : public juce::UnitTest
{
public:
    DelayTests() : juce::UnitTest ("Latency diagnostics", "TailSON") {}
    void runTest() override
    {
        using namespace tailsoncale;
        beginTest ("clock skew, asymmetric delays and direction");
        for (bool tx : { false, true }) {
            DelayHistory history;
            history.outgoing = tx;
            DelaySample s;
            s.capture = 20; s.codec = 5; s.buffer = 150; s.output = 10;
            history.push (s, 5005, 4995);
            s.time = 2000;
            history.push (s, 5008, 4993);
            auto view = history.summary (2000);
            expectEquals (view.count, 2);
            expectEquals (view.latest().network, tx ? 8.0 : 7.0);
            expectEquals (view.low, 190.0);
            expectEquals (view.high, tx ? 193.0 : 192.0);
            expectEquals (view.mean, tx ? 191.5 : 191.0);
            expectEquals (view.jitter, 5.0);
            expect (!view.current (9000));
            expectEquals (history.summary (60000).count, 1);
            expectEquals (history.summary (62000).count, 0);
        }
        beginTest ("bounded time window, missing timing and loss");
        DelayHistory history;
        DelaySample s;
        for (int i = 0; i < 120; ++i) {
            s.time = i * 1000;
            if (i == 115) ++s.losses;
            history.push (s, 12, -6);
        }
        s.capture = -1;
        history.push (s, 1, -1);
        s.capture = 0;
        history.push (s, -1, 1);
        const auto view = history.summary (119000);
        expectEquals (view.count, 60);
        expectEquals (view.latest().rtt, 18.0);
        expect (view.interrupted);

        beginTest ("three audio returns, reset and bounded timeout");
        for (int rate : {44100, 48000}) {
            AudioProbe probe;
            probe.reset (rate);
            std::vector<float> samples ((size_t) rate / 10, 0.0f);
            for (int i = 0; i < 50 && !probe.done; ++i)
                probe.process (samples.data(), (int) samples.size());
            expect (probe.done && probe.count == 3);
            expectWithinAbsoluteError (probe.total / 3.0, 100.0, 0.1);
            probe.reset (rate);
            for (int i = 0; i < 50; ++i) {
                std::fill (samples.begin(), samples.end(), 0);
                probe.process (samples.data(), (int) samples.size());
            }
            expect (probe.done && probe.count == 0);
        }
    }
};
static DelayTests delayTests;

class StreamPolicyTests : public juce::UnitTest
{
public:
    StreamPolicyTests() : juce::UnitTest ("StreamPolicy", "TailSON") {}
    void runTest() override
    {
        beginTest ("silence waits two seconds, one quiet notification resumes immediately");
        for (const int rate : { 44100, 48000, 96000 }) {
            tailsoncale::SilenceGate gate;
            expect (!gate.pause (true, 0, rate, rate));
            expect (!gate.pause (true, 0, rate, rate));
            expect (gate.pause (true, 0, 128, rate));
            expect (!gate.pause (true, 0.000001f, 1, rate));
            expect (!gate.pause (true, 0, 2 * rate, rate));
            expect (gate.pause (true, 0, 128, rate));
            expect (!gate.pause (false, 0, 128, rate));
            expect (!gate.pause (true, 0, 128, rate));
        }
        beginTest ("eight hours of silent 48 kHz blocks remains bounded");
        tailsoncale::SilenceGate gate;
        for (int i = 0; i < 8 * 3600 * 100; ++i)
            gate.pause (true, 0, 480, 48000);
        expectEquals ((int) gate.quiet, 96000);
        expect (!gate.pause (true, 0.1f, 480, 48000));
        beginTest ("traffic rates use actual elapsed time and handle counter resets");
        expectEquals (tailsoncale::kilobitsPerSecond (0, 192000, 1000), 1536.0);
        expectEquals (tailsoncale::kilobitsPerSecond (2000, 1000, 500), 0.0);
        expectEquals (tailsoncale::kilobitsPerSecond (1000, 2000, 0), 0.0);
    }
};
static StreamPolicyTests streamPolicyTests;
static CaptureFifoTests captureFifoTests;
static SoundServerBufferTests soundServerBufferTests;
static TailscaleStatusTests tailscaleStatusTests;
static ReconnectPolicyTests reconnectPolicyTests;
static PresenceTests presenceTests;
static LaunchAtLoginTests launchAtLoginTests;
static AutoOutputTests autoOutputTests;
static LanDiscoveryTests lanDiscoveryTests;

static int captureSmoke (bool expectSignal)
{
    juce::ScopedJuceInitialiser_GUI init;
    SystemAudioCapture cap;
    if (! SystemAudioCapture::isSupported()) { std::printf ("capture not supported on this platform\n"); return 2; }
    cap.start (48000.0, 512);
    std::vector<float> L (480), R (480);
    int produced = 0; float peak = 0.0f;
    for (int i = 0; i < 300; ++i) { // ~3 s, read like an audio callback would
        juce::Thread::sleep (10);
        if (cap.read (L.data(), R.data(), 480)) {
            ++produced;
            for (int s = 0; s < 480; ++s) peak = juce::jmax (peak, std::abs (L[(size_t) s]), std::abs (R[(size_t) s]));
        }
    }
    std::printf ("mode: %s\nerror: %s\nblocks with captured audio: %d/300\npeak: %.4f\nunderruns: %d\ndrift ratio: %.6f\n",
                 cap.getModeDescription().toRawUTF8(), cap.getLastError().toRawUTF8(), produced, peak,
                 cap.getUnderrunCount(), cap.getDriftRatio());
    // with --expect-signal (something is known to be playing, e.g. in CI) silence counts as failure
    const bool ok = cap.getMode() != SystemAudioCapture::Mode::None && (! expectSignal || (produced > 0 && peak > 0.01f));
    cap.stop();
    return ok ? 0 : 1;
}

int main (int argc, char** argv)
{
    if (argc > 1 && juce::String (argv[1]) == "--tunnel-smoke")
    {
        const auto ip = TailscaleStatus::localTunnelAddress();
        juce::DatagramSocket sender, receiver;
        char payload[] = "TailSON";
        char received[32] {};
        juce::String host;
        int port = 0;
        const bool ok = ip.isNotEmpty() && sender.bindToPort (0, ip) && receiver.bindToPort (0, ip)
            && sender.write (ip, receiver.getBoundPort(), payload, sizeof payload) == sizeof payload
            && receiver.waitUntilReady (true, 2000) == 1
            && receiver.read (received, sizeof received, false, host, port) == sizeof payload
            && host == ip && port == sender.getBoundPort() && std::memcmp (payload, received, sizeof payload) == 0;
        std::printf ("Local Tailscale UDP round trip: %s\n", ok ? "PASS" : "FAIL");
        return ok ? 0 : 1;
    }
    if (argc > 1 && juce::String (argv[1]) == "--output-probe")
    {
        // what auto output switching sees right now (connect / disconnect headphones and run again)
        juce::ScopedJuceInitialiser_GUI init;
        const auto st = tailsoncale::queryLocalOutput();
        std::printf ("supported: %d\ndefault output: %s\nheadphones: %d (bluetooth: %d) %s\n", (int) st.supported,
                     st.defaultOutputName.toRawUTF8(), (int) st.headphones, (int) st.bluetooth, st.headphonesName.toRawUTF8());
        return st.supported ? 0 : 2;
    }
    if (argc > 1 && juce::String (argv[1]) == "--capture-smoke")
        return captureSmoke (argc > 2 && juce::String (argv[2]) == "--expect-signal");

    juce::ScopedJuceInitialiser_GUI init;
    struct Runner : juce::UnitTestRunner {
        void logMessage (const juce::String& m) override { std::printf ("%s\n", m.toRawUTF8()); }
    } runner;
    runner.setAssertOnFailure (false);
    runner.runTestsInCategory ("TailSON");
    int failures = 0;
    int passes = 0;
    for (int i = 0; i < runner.getNumResults(); ++i) {
        failures += runner.getResult (i)->failures;
        passes += runner.getResult (i)->passes;
    }
    std::printf ("\n%d test groups, %d checks passed\n", runner.getNumResults(), passes);
    if (runner.getNumResults() == 0) failures = 1;
    std::printf ("\n%s: %d failure(s)\n", failures == 0 ? "PASS" : "FAIL", failures);
    return failures == 0 ? 0 : 1;
}
