// SPDX-License-Identifier: GPLv3-or-later
// TailSON - finds TailSON devices on the same Wi-Fi with Android's network service discovery (NSD, mDNS)
// and learns their Tailscale address. Apps cannot list the tailnet on Android, so this lets two phones
// that never met find each other at home; once they have answered each other they are remembered and
// found again anywhere on the tailnet. Only the Tailscale address is announced (service "_tailson._udp",
// TXT "ts=100.x.y.z"); audio never goes over the local network.

package com.sonosaurus.sonobus;

import android.content.Context;
import android.net.ConnectivityManager;
import android.net.NetworkCapabilities;
import android.net.nsd.NsdManager;
import android.net.nsd.NsdServiceInfo;
import android.os.SystemClock;

import java.net.Inet4Address;
import java.net.InetAddress;
import java.net.NetworkInterface;
import java.nio.charset.StandardCharsets;
import java.util.ArrayDeque;
import java.util.Collections;
import java.util.HashMap;
import java.util.Map;

public class NearbyDevices
{
    public static boolean notificationSettings(Context context, boolean open) {
        try {
            if (open) {
                android.content.Intent intent = new android.content.Intent();
                if (android.os.Build.VERSION.SDK_INT >= 26) {
                    intent.setAction(android.provider.Settings.ACTION_APP_NOTIFICATION_SETTINGS);
                    intent.putExtra(android.provider.Settings.EXTRA_APP_PACKAGE, context.getPackageName());
                } else {
                    intent.setAction(android.provider.Settings.ACTION_APPLICATION_DETAILS_SETTINGS);
                    intent.setData(android.net.Uri.parse("package:" + context.getPackageName()));
                }
                context.startActivity(intent.addFlags(android.content.Intent.FLAG_ACTIVITY_NEW_TASK));
            }
            return context.getSystemService(android.app.NotificationManager.class).areNotificationsEnabled();
        } catch (RuntimeException unavailable) {
            return false;
        }
    }

    public static void captureNotice(android.content.Context context, boolean visible) {
        DataAlert.show(context, visible ? DataHandoff.Action.WARN : DataHandoff.Action.CLEAR, false, -1);
    }
    // A VPN can report several transports. Never infer Wi-Fi just because
    // a Wi-Fi interface exists alongside the active mobile connection.
    private static final DataHandoff handoff = new DataHandoff();

    static native void onNoisy();

    // Return values match LanDiscovery::Network.
    public static int network(Context context, android.app.Activity activity, boolean manual,
                              boolean canPrompt, int warningMB)
    {
        NetworkCapabilities caps = null;
        try {
            ConnectivityManager cm = (ConnectivityManager) context.getSystemService(Context.CONNECTIVITY_SERVICE);
            caps = cm.getNetworkCapabilities(cm.getActiveNetwork());
        } catch (RuntimeException unavailable) {
            // Treat missing capabilities as offline until the next poll.
        }
        DataHandoff.Route route = DataHandoff.Route.OFFLINE;
        if (caps != null) {
            if (caps.hasTransport(NetworkCapabilities.TRANSPORT_CELLULAR))
                route = DataHandoff.Route.CELLULAR;
            else if (caps.hasTransport(NetworkCapabilities.TRANSPORT_WIFI)
                    || caps.hasTransport(NetworkCapabilities.TRANSPORT_ETHERNET))
                route = DataHandoff.Route.LOCAL;
            else
                route = DataHandoff.Route.UNKNOWN;
        }

        DataHandoff.Action action = handoff.update(manual, route, SystemClock.elapsedRealtime());
        if (manual && canPrompt && activity instanceof SonoBusActivity)
            ((SonoBusActivity) activity).maybeRequestDataAlerts();
        if (action != DataHandoff.Action.NONE)
            DataAlert.show(context, action, route == DataHandoff.Route.CELLULAR, 0);
        if (warningMB > 0)
            DataAlert.show(context, DataHandoff.Action.WARN, false, warningMB);

        if (caps == null) return 5;
        if (route == DataHandoff.Route.CELLULAR) return 3;
        if (route == DataHandoff.Route.UNKNOWN) return 0;
        if (!caps.hasCapability(NetworkCapabilities.NET_CAPABILITY_NOT_METERED)) return 4;
        return caps.hasTransport(NetworkCapabilities.TRANSPORT_WIFI) ? 1 : 2;
    }

    private static final String SERVICE_TYPE = "_tailson._udp.";
    private static final String SERVICE_NAME = "TailSON";
    private static final String KEY_ADDRESS = "ts";
    private static final long RETRY_AFTER_FAILURE_MS = 60_000;

    private static NsdManager nsd;

    private static NsdManager.RegistrationListener registration;
    private static String registeredAddress;   // our Tailscale address while announced
    private static String registeredName;      // name given by NSD (may get a " (2)" suffix)
    private static long registerFailedAt = -RETRY_AFTER_FAILURE_MS;

    private static NsdManager.DiscoveryListener discovery;
    private static long discoveryFailedAt = -RETRY_AFTER_FAILURE_MS;

    private static final Map<String, String> found = new HashMap<>();  // service name -> Tailscale address
    private static final ArrayDeque<NsdServiceInfo> toResolve = new ArrayDeque<>();
    private static boolean resolving;

    /** Polled every few seconds. Starts announcing / searching if needed and returns the Tailscale
        addresses of TailSON devices seen on the local network, one per line. */
    public static synchronized String poll (Context context, int port)
    {
        try {
            if (nsd == null)
                nsd = (NsdManager) context.getApplicationContext().getSystemService (Context.NSD_SERVICE);
            if (nsd == null) return "";

            final long now = SystemClock.elapsedRealtime();

            // announce only while Tailscale is up; follow address changes
            final String own = ownTailnetAddress();
            if (own == null ? registeredAddress != null : ! own.equals (registeredAddress))
                unregister();
            if (own != null && registration == null && now - registerFailedAt >= RETRY_AFTER_FAILURE_MS)
                register (own, port);

            if (discovery == null && now - discoveryFailedAt >= RETRY_AFTER_FAILURE_MS)
                startDiscovery();

            final StringBuilder sb = new StringBuilder();
            for (String a : found.values()) {
                if (a.equals (own)) continue;
                if (sb.length() > 0) sb.append ('\n');
                sb.append (a);
            }
            return sb.toString();
        }
        catch (Throwable e) {
            return "";
        }
    }

    public static synchronized void stop()
    {
        unregister();
        if (discovery != null && nsd != null) {
            try { nsd.stopServiceDiscovery (discovery); } catch (Throwable ignored) {}
        }
        discovery = null;
        found.clear();
        toResolve.clear();
        resolving = false;
    }

    // ---- announcing ----

    private static void register (String address, int port)
    {
        final NsdServiceInfo info = new NsdServiceInfo();
        info.setServiceName (SERVICE_NAME);
        info.setServiceType (SERVICE_TYPE);
        info.setPort (port);
        info.setAttribute (KEY_ADDRESS, address);

        final NsdManager.RegistrationListener l = new NsdManager.RegistrationListener() {
            @Override public void onServiceRegistered (NsdServiceInfo i) {
                synchronized (NearbyDevices.class) { if (registration == this) registeredName = i.getServiceName(); }
            }
            @Override public void onRegistrationFailed (NsdServiceInfo i, int errorCode) {
                synchronized (NearbyDevices.class) {
                    if (registration == this) {
                        registration = null;
                        registeredAddress = null;
                        registerFailedAt = SystemClock.elapsedRealtime();
                    }
                }
            }
            @Override public void onServiceUnregistered (NsdServiceInfo i) {}
            @Override public void onUnregistrationFailed (NsdServiceInfo i, int errorCode) {}
        };
        registration = l;
        registeredAddress = address;
        registeredName = null;
        try {
            nsd.registerService (info, NsdManager.PROTOCOL_DNS_SD, l);
        }
        catch (Throwable e) {
            registration = null;
            registeredAddress = null;
            registerFailedAt = SystemClock.elapsedRealtime();
        }
    }

    private static void unregister()
    {
        if (registration != null && nsd != null) {
            try { nsd.unregisterService (registration); } catch (Throwable ignored) {}
        }
        registration = null;
        registeredAddress = null;
        registeredName = null;
    }

    // ---- searching ----

    private static void startDiscovery()
    {
        final NsdManager.DiscoveryListener l = new NsdManager.DiscoveryListener() {
            @Override public void onDiscoveryStarted (String type) {}
            @Override public void onDiscoveryStopped (String type) {}
            @Override public void onStartDiscoveryFailed (String type, int errorCode) {
                synchronized (NearbyDevices.class) {
                    if (discovery == this) {
                        discovery = null;
                        discoveryFailedAt = SystemClock.elapsedRealtime();
                    }
                }
            }
            @Override public void onStopDiscoveryFailed (String type, int errorCode) {}
            @Override public void onServiceFound (NsdServiceInfo i) {
                synchronized (NearbyDevices.class) {
                    if (discovery != this || i.getServiceName().equals (registeredName)) return;
                    toResolve.add (i);
                    resolveNext();
                }
            }
            @Override public void onServiceLost (NsdServiceInfo i) {
                synchronized (NearbyDevices.class) { found.remove (i.getServiceName()); }
            }
        };
        discovery = l;
        try {
            nsd.discoverServices (SERVICE_TYPE, NsdManager.PROTOCOL_DNS_SD, l);
        }
        catch (Throwable e) {
            discovery = null;
            discoveryFailedAt = SystemClock.elapsedRealtime();
        }
    }

    // NsdManager resolves one service at a time
    @SuppressWarnings ("deprecation")
    private static void resolveNext()
    {
        if (resolving || nsd == null) return;
        final NsdServiceInfo next = toResolve.poll();
        if (next == null) return;
        resolving = true;
        try {
            nsd.resolveService (next, new NsdManager.ResolveListener() {
                @Override public void onServiceResolved (NsdServiceInfo i) {
                    synchronized (NearbyDevices.class) {
                        resolving = false;
                        final byte[] v = i.getAttributes().get (KEY_ADDRESS);
                        final String a = v != null ? new String (v, StandardCharsets.US_ASCII).trim() : "";
                        if (isTailnetIPv4 (a) && found.size() < 32) found.put (i.getServiceName(), a);
                        resolveNext();
                    }
                }
                @Override public void onResolveFailed (NsdServiceInfo i, int errorCode) {
                    synchronized (NearbyDevices.class) {
                        resolving = false;
                        if (errorCode == NsdManager.FAILURE_ALREADY_ACTIVE && toResolve.size() < 32) toResolve.add (i);
                        resolveNext();
                    }
                }
            });
        }
        catch (Throwable e) {
            resolving = false;
        }
    }

    // ---- addresses ----

    /** IPv4 of the Tailscale VPN interface (tun*), or null when Tailscale is not up. Carrier-grade NAT on
        mobile data uses the same 100.64.0.0/10 range, so other interfaces are not considered. */
    private static String ownTailnetAddress()
    {
        try {
            for (NetworkInterface ni : Collections.list (NetworkInterface.getNetworkInterfaces())) {
                if (! ni.isUp() || ! ni.getName().startsWith ("tun")) continue;
                for (InetAddress a : Collections.list (ni.getInetAddresses())) {
                    if (a instanceof Inet4Address) {
                        final String s = a.getHostAddress();
                        if (isTailnetIPv4 (s)) return s;
                    }
                }
            }
        }
        catch (Throwable ignored) {}
        return null;
    }

    private static boolean isTailnetIPv4 (String s)
    {
        final String[] p = s.split ("\\.");
        if (p.length != 4) return false;
        try {
            final int a = Integer.parseInt (p[0]), b = Integer.parseInt (p[1]);
            final int c = Integer.parseInt (p[2]), d = Integer.parseInt (p[3]);
            return a == 100 && b >= 64 && b <= 127 && c >= 0 && c <= 255 && d >= 0 && d <= 255;
        }
        catch (NumberFormatException e) {
            return false;
        }
    }
}
