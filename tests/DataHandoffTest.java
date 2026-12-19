// SPDX-License-Identifier: GPLv3-or-later
package com.sonosaurus.sonobus;

import static com.sonosaurus.sonobus.DataHandoff.Action.*;
import static com.sonosaurus.sonobus.DataHandoff.Route.*;

public class DataHandoffTest {
    private static final DataHandoff tracker = new DataHandoff();
    private static int count;

    private static void check(boolean manual, DataHandoff.Route route, long ms, DataHandoff.Action expected) {
        DataHandoff.Action result = tracker.update(manual, route, ms);
        if (result != expected)
            throw new AssertionError("At " + ms + " expected " + expected + ", got " + result);
        count++;
    }

    public static void main(String[] args) {
        check(false, LOCAL, 0, NONE);
        check(false, CELLULAR, 1000, NONE);
        check(true, CELLULAR, 2000, NONE);
        check(true, LOCAL, 3000, NONE);
        check(true, OFFLINE, 4000, NONE);
        check(true, CELLULAR, 5000, WARN);
        check(true, CELLULAR, 6000, NONE);
        check(true, UNKNOWN, 7000, NONE);
        check(true, CELLULAR, 8000, NONE);
        check(true, LOCAL, 9000, CLEAR);
        check(true, UNKNOWN, 10000, NONE);
        check(true, LOCAL, 11000, NONE);
        check(true, UNKNOWN, 12000, NONE);
        check(true, UNKNOWN, 14999, NONE);
        check(true, UNKNOWN, 15000, WARN);
        check(true, CELLULAR, 16000, NONE);
        check(false, CELLULAR, 17000, CLEAR);
        check(true, CELLULAR, 18000, NONE);
        check(true, LOCAL, 19000, NONE);
        check(false, LOCAL, 20000, NONE);
        check(true, CELLULAR, 21000, NONE);
        check(true, LOCAL, 22000, NONE);
        check(true, CELLULAR, 23000, WARN);
        System.out.println(count + " handoff checks passed");
    }
}
