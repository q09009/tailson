// SPDX-License-Identifier: GPLv3-or-later
#include "TailscaleStatus.h"

#if JUCE_WINDOWS
 #include <winsock2.h>
 #include <ws2tcpip.h>
 #include <iphlpapi.h>
 #pragma comment (lib, "iphlpapi.lib")
#else
 #include <sys/types.h>
 #include <sys/socket.h>
 #include <netdb.h>
 #include <arpa/inet.h>
 #include <ifaddrs.h>
 #include <net/if.h>
#endif

namespace tailsoncale {

static TailnetPeer parsePeer (const juce::var& v)
{
    TailnetPeer p;
    p.hostName = v.getProperty ("HostName", {}).toString();
    p.dnsName  = v.getProperty ("DNSName", {}).toString().trimCharactersAtEnd (".");
    p.os       = v.getProperty ("OS", {}).toString();
    p.online   = (bool) v.getProperty ("Online", false);
    p.active   = (bool) v.getProperty ("Active", false);
    p.curAddr  = v.getProperty ("CurAddr", {}).toString();
    p.relay    = v.getProperty ("Relay", {}).toString();

    juce::StringArray v4, v6;
    if (auto* arr = v.getProperty ("TailscaleIPs", {}).getArray())
        for (auto& ip : *arr) {
            auto s = ip.toString();
            (s.containsChar (':') ? v6 : v4).add (s);
        }
    p.ips.addArray (v4);
    p.ips.addArray (v6);
    return p;
}

TailnetStatus TailscaleStatus::parseStatusJson (const juce::String& json)
{
    TailnetStatus st;
    juce::var root;
    auto res = juce::JSON::parse (json, root);
    if (res.failed() || ! root.isObject()) {
        st.error = "could not parse tailscale status output";
        return st;
    }

    st.available = true;
    st.backendState = root.getProperty ("BackendState", {}).toString();
    st.magicDnsSuffix = root.getProperty ("MagicDNSSuffix", {}).toString();

    auto self = root.getProperty ("Self", {});
    if (self.isObject()) st.self = parsePeer (self);

    if (auto* obj = root.getProperty ("Peer", {}).getDynamicObject()) {
        for (auto& prop : obj->getProperties())
            st.peers.add (parsePeer (prop.value));
    }

    std::sort (st.peers.begin(), st.peers.end(), [] (const TailnetPeer& a, const TailnetPeer& b) {
        if (a.online != b.online) return a.online;
        return a.hostName.compareIgnoreCase (b.hostName) < 0;
    });
    return st;
}

juce::String TailscaleStatus::findCli()
{
   #if JUCE_WINDOWS
    for (auto& base : { juce::File::getSpecialLocation (juce::File::globalApplicationsDirectory),
                        juce::File ("C:\\Program Files") })
    {
        auto f = base.getChildFile ("Tailscale").getChildFile ("tailscale.exe");
        if (f.existsAsFile()) return f.getFullPathName();
    }
    return {};
   #elif JUCE_MAC
    for (auto path : { "/Applications/Tailscale.app/Contents/MacOS/Tailscale", "/usr/local/bin/tailscale", "/opt/homebrew/bin/tailscale" })
        if (juce::File (path).existsAsFile()) return path;
    return {};
   #elif JUCE_LINUX
    for (auto path : { "/usr/bin/tailscale", "/usr/local/bin/tailscale", "/snap/bin/tailscale" })
        if (juce::File (path).existsAsFile()) return path;
    return {};
   #else
    return {}; // Android / iOS: no CLI available to apps
   #endif
}

TailnetStatus TailscaleStatus::query (int timeoutMs)
{
    TailnetStatus st;
    auto cli = findCli();
    if (cli.isEmpty()) {
        st.error = "Tailscale CLI not found - add devices by Tailscale IP or MagicDNS name";
        return st;
    }

    juce::ChildProcess proc;
    if (! proc.start (juce::StringArray { cli, "status", "--json" }, juce::ChildProcess::wantStdOut)) {
        st.error = "could not run tailscale CLI";
        return st;
    }
    auto out = proc.readAllProcessOutput();
    if (! proc.waitForProcessToFinish (timeoutMs)) {
        proc.kill();
        st.error = "tailscale CLI timed out";
        return st;
    }
    return parseStatusJson (out);
}

bool TailscaleStatus::isTailscaleAddress (const juce::String& ip)
{
    if (transportAddress (ip).isNotEmpty()) return true;
    in6_addr addr {};
    const unsigned char prefix[] { 0xfd, 0x7a, 0x11, 0x5c, 0xa1, 0xe0 };
    return inet_pton (AF_INET6, ip.toRawUTF8(), &addr) == 1
        && std::memcmp (&addr, prefix, sizeof prefix) == 0;
}

juce::String TailscaleStatus::transportAddress (const juce::String& ip)
{
    auto v4 = ip.startsWithIgnoreCase ("::ffff:") ? ip.substring (7) : ip;
    in_addr addr {};
    if (inet_pton (AF_INET, v4.toRawUTF8(), &addr) != 1
        || (ntohl (addr.s_addr) & 0xffc00000u) != 0x64400000u) return {};
    char text[INET_ADDRSTRLEN] {};
    return inet_ntop (AF_INET, &addr, text, sizeof text) && v4 == text ? v4 : juce::String();
}

juce::String TailscaleStatus::localTunnelAddress()
{
    juce::String ip;
    auto consider = [&ip] (const sockaddr* sa) {
        if (ip.isNotEmpty() || ! sa || sa->sa_family != AF_INET) return;
        char text[INET_ADDRSTRLEN] {};
        if (inet_ntop (AF_INET, &reinterpret_cast<const sockaddr_in*> (sa)->sin_addr, text, sizeof text))
            ip = transportAddress (text);
    };
   #if JUCE_WINDOWS
    ULONG size = 0;
    if (GetAdaptersAddresses (AF_INET, 0, nullptr, nullptr, &size) != ERROR_BUFFER_OVERFLOW) return {};
    juce::HeapBlock<IP_ADAPTER_ADDRESSES> adapters;
    adapters.malloc (size, 1);
    if (GetAdaptersAddresses (AF_INET, 0, nullptr, adapters.get(), &size) != NO_ERROR) return {};
    for (auto* a = adapters.get(); a; a = a->Next)
        if (a->OperStatus == IfOperStatusUp && a->Description && juce::String (a->Description).startsWithIgnoreCase ("Tailscale"))
            for (auto* u = a->FirstUnicastAddress; u; u = u->Next) consider (u->Address.lpSockaddr);
   #else
    ifaddrs* list = nullptr;
    if (getifaddrs (&list) != 0) return {};
    for (auto* a = list; a; a = a->ifa_next)
    {
        const juce::String name (a->ifa_name);
        if ((a->ifa_flags & IFF_UP) && (name.startsWith ("tailscale")
           #if JUCE_ANDROID
            || name.startsWith ("tun")
           #elif JUCE_MAC || JUCE_IOS
            || name.startsWith ("utun")
           #endif
            )) consider (a->ifa_addr);
    }
    freeifaddrs (list);
   #endif
    return ip;
}

juce::String TailscaleStatus::resolveHost (const juce::String& hostIn)
{
    auto host = hostIn.trim().trimCharactersAtEnd (".");
    if (host.isEmpty()) return {};
    if (host.containsOnly ("0123456789.") || host.containsChar (':')) return host;

   #if JUCE_WINDOWS
    WSADATA wsa; WSAStartup (MAKEWORD (2, 2), &wsa);
   #endif
    addrinfo hints {};
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_DGRAM;
    addrinfo* res = nullptr;
    juce::String v4, v6;
    if (getaddrinfo (host.toRawUTF8(), nullptr, &hints, &res) == 0) {
        for (auto* p = res; p != nullptr; p = p->ai_next) {
            char buf[INET6_ADDRSTRLEN] = {};
            if (p->ai_family == AF_INET && v4.isEmpty()) {
                inet_ntop (AF_INET, &((sockaddr_in*) p->ai_addr)->sin_addr, buf, sizeof (buf));
                v4 = buf;
            } else if (p->ai_family == AF_INET6 && v6.isEmpty()) {
                inet_ntop (AF_INET6, &((sockaddr_in6*) p->ai_addr)->sin6_addr, buf, sizeof (buf));
                v6 = buf;
            }
        }
        freeaddrinfo (res);
    }
   #if JUCE_WINDOWS
    WSACleanup();
   #endif
    return v4.isNotEmpty() ? v4 : v6;
}

} // namespace tailsoncale
