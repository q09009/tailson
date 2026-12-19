// SPDX-License-Identifier: GPLv3-or-later
package com.sonosaurus.sonobus;

// Called on the message thread. Keep the last known route across a gap
// with no connectivity and give VPN transport updates time to settle.
final class DataHandoff {
    enum Route { LOCAL, CELLULAR, UNKNOWN, OFFLINE }
    enum Action { NONE, WARN, CLEAR }

    private boolean armed, warned;
    private long unknownSince = -1;

    Action update(boolean manual, Route route, long now) {
        if (!manual || route == Route.LOCAL) {
            armed = manual;
            unknownSince = -1;
            boolean clear = warned;
            warned = false;
            return clear ? Action.CLEAR : Action.NONE;
        }
        if (route != Route.UNKNOWN) unknownSince = -1;
        // Some VPNs hide the transport from the very first observation.
        // A known cellular start is deliberate, but an unknown route merits notice.
        if (warned || route == Route.OFFLINE || (!armed && route == Route.CELLULAR))
            return Action.NONE;
        if (route == Route.UNKNOWN) {
            if (unknownSince < 0) unknownSince = now;
            if (now - unknownSince < 3000) return Action.NONE;
        }
        armed = false;
        warned = true;
        return Action.WARN;
    }
}
