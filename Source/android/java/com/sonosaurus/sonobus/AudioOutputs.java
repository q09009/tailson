// SPDX-License-Identifier: GPLv3-or-later
// TailSONcale - tells the native code whether headphones / earbuds are connected (polled every ~2 s).
// Uses AudioManager.getDevices(), which needs no permission.

package com.sonosaurus.sonobus;

import android.content.Context;
import android.media.AudioDeviceInfo;
import android.media.AudioManager;

public class AudioOutputs
{
    // AudioDeviceInfo.TYPE_BLE_HEADSET / TYPE_BLE_SPEAKER (API 31) - numeric so older SDKs compile
    private static final int TYPE_BLE_HEADSET = 26;
    private static final int TYPE_BLE_SPEAKER = 27;

    /** "" if no headphones, otherwise "b\t<name>" for Bluetooth or "w\t<name>" for wired / USB */
    public static String describeHeadphones (Context context)
    {
        try {
            AudioManager am = (AudioManager) context.getSystemService (Context.AUDIO_SERVICE);
            if (am == null) return "";

            String wired = null;
            for (AudioDeviceInfo d : am.getDevices (AudioManager.GET_DEVICES_OUTPUTS)) {
                final int t = d.getType();
                final CharSequence product = d.getProductName();
                final String name = product != null ? product.toString() : "";

                if (t == AudioDeviceInfo.TYPE_BLUETOOTH_A2DP || t == TYPE_BLE_HEADSET || t == TYPE_BLE_SPEAKER)
                    return "b\t" + name;   // media goes to Bluetooth when it is connected

                if (wired == null && (t == AudioDeviceInfo.TYPE_WIRED_HEADPHONES
                                      || t == AudioDeviceInfo.TYPE_WIRED_HEADSET
                                      || t == AudioDeviceInfo.TYPE_USB_HEADSET))
                    wired = "w\t" + name;
            }
            return wired != null ? wired : "";
        }
        catch (Throwable e) {
            return "";
        }
    }
}
