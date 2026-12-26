// SPDX-License-Identifier: GPLv3-or-later
package com.sonosaurus.sonobus;

import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.content.Context;
import android.content.Intent;
import android.os.Build;
import android.widget.Toast;

final class DataAlert {
    private static final String CHANNEL = "tailson_data_handoff";
    private static final int ID = 8468344;

    static void show(Context context, DataHandoff.Action action, boolean cellular, int warningMB) {
        boolean korean = "ko".equals(context.getResources().getConfiguration().getLocales().get(0).getLanguage());
        String title = cellular
                ? (korean ? "모바일 데이터로 전환됨" : "Switched to mobile data")
                : (korean ? "모바일 데이터 사용 가능성" : "Mobile data may be in use");
        if (warningMB > 0)
            title = korean ? "이번 연결 데이터 약 " + warningMB + " MB 사용"
                           : "Session data reached about " + warningMB + " MB";
        String body = korean ? "TailSON 연결이 유지됩니다. 데이터 사용을 멈추려면 나가기를 누르세요."
                             : "TailSON is still active. Leave to stop data use.";
        boolean capture = warningMB < 0;
        String channel = capture ? "tailson_capture_request" : CHANNEL;
        String label = korean ? "모바일 데이터 전환" : "Mobile data switching";
        if (capture) {
            title = korean ? "TailSON 입력 요청" : "TailSON input requested";
            body = korean ? "탭하여 요청 기기를 확인하고 시스템 오디오 공유를 승인하세요."
                          : "Tap to review the device requesting system audio.";
            label = korean ? "입력 요청" : "Input requests";
        }
        try {
            NotificationManager manager = context.getSystemService(NotificationManager.class);
            if (action == DataHandoff.Action.CLEAR) {
                manager.cancel(capture ? ID + 2 : ID);
                return;
            }
            if (!manager.areNotificationsEnabled()) {
                Toast.makeText(context, "TailSON · " + title, Toast.LENGTH_LONG).show();
                return;
            }
            Notification.Builder builder;
            if (Build.VERSION.SDK_INT >= 26) {
                manager.createNotificationChannel(new NotificationChannel(channel, label, NotificationManager.IMPORTANCE_HIGH));
                builder = new Notification.Builder(context, channel);
            } else {
                builder = new Notification.Builder(context).setPriority(Notification.PRIORITY_HIGH);
            }
            Intent open = new Intent(context, SonoBusActivity.class).setAction(Intent.ACTION_MAIN)
                    .addCategory(Intent.CATEGORY_LAUNCHER).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
            PendingIntent tap = PendingIntent.getActivity(context, ID, open, PendingIntent.FLAG_IMMUTABLE);
            if (capture && Build.VERSION.SDK_INT >= 26) builder.setTimeoutAfter(45000);
            manager.notify(capture ? ID + 2 : warningMB > 0 ? ID + 1 : ID, builder.setSmallIcon(R.drawable.ic_notify).setContentTitle(title)
                    .setContentText(body).setStyle(new Notification.BigTextStyle().bigText(body))
                    .setContentIntent(tap).setAutoCancel(true).build());
        } catch (RuntimeException unavailable) {
            android.util.Log.w("TailSON", "Data alert unavailable", unavailable);
        }
    }
}
