package com.lkii.solara;

import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.app.Service;
import android.content.Context;
import android.content.Intent;
import android.content.pm.ServiceInfo;
import android.media.MediaMetadata;
import android.media.session.MediaSession;
import android.media.session.PlaybackState;
import android.os.Build;
import android.os.IBinder;
import android.os.PowerManager;

/**
 * 把播放状态注册到系统（锁屏 / 通知栏 / 蓝牙耳机按键），并用前台服务避免进程被冻结。
 *
 * 只有平台 API，不依赖 androidx.media：MediaSession + Notification.MediaStyle 从 API 21 起就有。
 * Qt 侧通过 QJniObject 调 start/updateState/stop；系统控制键回调 nativeCommand()。
 */
public class MediaSessionService extends Service
{
    public static final String ACTION_PLAY = "com.lkii.solara.action.PLAY";
    public static final String ACTION_PAUSE = "com.lkii.solara.action.PAUSE";
    public static final String ACTION_NEXT = "com.lkii.solara.action.NEXT";
    public static final String ACTION_PREV = "com.lkii.solara.action.PREV";

    private static final String CHANNEL_ID = "feixue_playback";
    private static final int NOTIF_ID = 4711;

    private static MediaSession sSession;
    private static Context sCtx;
    /** 播放期间持有，避免息屏 / Doze 把 CPU 挂起导致播放与按键回调停摆 */
    private static PowerManager.WakeLock sWakeLock;

    private static String sTitle = "";
    private static String sArtist = "";
    private static boolean sPlaying = false;
    private static long sPosition = 0;
    private static long sDuration = 0;

    /** 由 C++ 实现：把系统控制键转给 Qt 播放器 */
    private static native void nativeCommand(String cmd, long arg);

    @Override
    public void onCreate()
    {
        super.onCreate();
        sCtx = getApplicationContext();
        createChannel();
        if (sSession == null) {
            sSession = new MediaSession(this, "FeiXueMusic");
            sSession.setCallback(new MediaSession.Callback() {
                @Override public void onPlay() { nativeCommand("play", 0); }
                @Override public void onPause() { nativeCommand("pause", 0); }
                @Override public void onStop() { nativeCommand("pause", 0); }
                @Override public void onSkipToNext() { nativeCommand("next", 0); }
                @Override public void onSkipToPrevious() { nativeCommand("prev", 0); }
                @Override public void onSeekTo(long pos) { nativeCommand("seek", pos); }
            });
            sSession.setActive(true);
        }
    }

    @Override
    public int onStartCommand(Intent intent, int flags, int startId)
    {
        String action = intent == null ? null : intent.getAction();
        if (ACTION_PLAY.equals(action)) nativeCommand("play", 0);
        else if (ACTION_PAUSE.equals(action)) nativeCommand("pause", 0);
        else if (ACTION_NEXT.equals(action)) nativeCommand("next", 0);
        else if (ACTION_PREV.equals(action)) nativeCommand("prev", 0);
        goForeground();
        return START_STICKY;
    }

    /**
     * 进入前台。Android 10+ 传 type，Android 14（API 34）起只要 Manifest 里声明了
     * foregroundServiceType 就必须带 type，否则抛 MissingForegroundServiceTypeException，
     * 服务直接崩 —— 进程随即掉出前台、被系统冻结，表现就是「后台切歌不自动播、系统控制键没反应」。
     */
    private void goForeground()
    {
        Notification n = buildNotification();
        try {
            if (Build.VERSION.SDK_INT >= 29) {
                startForeground(NOTIF_ID, n, ServiceInfo.FOREGROUND_SERVICE_TYPE_MEDIA_PLAYBACK);
            } else {
                startForeground(NOTIF_ID, n);
            }
        } catch (Throwable t) {
            // 老 ROM 不认识 type 参数时会抛异常，退回两参版本
            try {
                startForeground(NOTIF_ID, n);
            } catch (Throwable ignored) {
            }
        }
    }

    private static void setWakeLock(boolean on)
    {
        Context c = sCtx;
        if (c == null) return;
        if (on) {
            if (sWakeLock == null) {
                PowerManager pm = (PowerManager) c.getSystemService(Context.POWER_SERVICE);
                if (pm == null) return;
                sWakeLock = pm.newWakeLock(PowerManager.PARTIAL_WAKE_LOCK, "FeiXueMusic:playback");
                sWakeLock.setReferenceCounted(false);
            }
            if (!sWakeLock.isHeld()) sWakeLock.acquire();
        } else if (sWakeLock != null && sWakeLock.isHeld()) {
            sWakeLock.release();
        }
    }

    @Override
    public IBinder onBind(Intent intent) { return null; }

    @Override
    public void onDestroy()
    {
        setWakeLock(false);
        if (sSession != null) {
            sSession.setActive(false);
            sSession.release();
            sSession = null;
        }
        super.onDestroy();
    }

    /* ---------------- 供 Qt 调用 ---------------- */

    public static void start(Context ctx)
    {
        Context c = (ctx == null) ? sCtx : ctx.getApplicationContext();
        if (c == null) return;
        sCtx = c;
        Intent i = new Intent(c, MediaSessionService.class);
        if (Build.VERSION.SDK_INT >= 26) c.startForegroundService(i);
        else c.startService(i);
    }

    public static void updateState(Context ctx, String title, String artist,
                                   boolean playing, long positionMs, long durationMs)
    {
        if (ctx != null) sCtx = ctx.getApplicationContext();
        sTitle = title == null ? "" : title;
        sArtist = artist == null ? "" : artist;
        sPlaying = playing;
        sPosition = Math.max(0, positionMs);
        sDuration = Math.max(0, durationMs);

        if (sSession == null) return;
        MediaMetadata.Builder meta = new MediaMetadata.Builder()
            .putString(MediaMetadata.METADATA_KEY_TITLE, sTitle)
            .putString(MediaMetadata.METADATA_KEY_ARTIST, sArtist)
            .putLong(MediaMetadata.METADATA_KEY_DURATION, sDuration);
        sSession.setMetadata(meta.build());

        int state = sPlaying ? PlaybackState.STATE_PLAYING : PlaybackState.STATE_PAUSED;
        sSession.setPlaybackState(new PlaybackState.Builder()
            .setActions(PlaybackState.ACTION_PLAY | PlaybackState.ACTION_PAUSE
                        | PlaybackState.ACTION_PLAY_PAUSE | PlaybackState.ACTION_SKIP_TO_NEXT
                        | PlaybackState.ACTION_SKIP_TO_PREVIOUS | PlaybackState.ACTION_SEEK_TO
                        | PlaybackState.ACTION_STOP)
            .setState(state, sPosition, sPlaying ? 1.0f : 0.0f)
            .build());
        sSession.setActive(true);
        setWakeLock(sPlaying);

        // 前台通知同步刷新
        if (sCtx != null) {
            NotificationManager nm = (NotificationManager) sCtx.getSystemService(Context.NOTIFICATION_SERVICE);
            if (nm != null) nm.notify(NOTIF_ID, buildNotification());
        }
    }

    public static void stop(Context ctx)
    {
        Context c = (ctx == null) ? sCtx : ctx.getApplicationContext();
        if (c != null) c.stopService(new Intent(c, MediaSessionService.class));
    }

    /* ---------------- 通知 ---------------- */

    private static void createChannel()
    {
        if (sCtx == null || Build.VERSION.SDK_INT < 26) return;
        NotificationManager nm = (NotificationManager) sCtx.getSystemService(Context.NOTIFICATION_SERVICE);
        if (nm == null) return;
        NotificationChannel ch = new NotificationChannel(CHANNEL_ID, "播放控制",
                                                         NotificationManager.IMPORTANCE_LOW);
        ch.setShowBadge(false);
        nm.createNotificationChannel(ch);
    }

    private static PendingIntent actionIntent(Context c, String action)
    {
        Intent i = new Intent(c, MediaSessionService.class).setAction(action);
        int flags = PendingIntent.FLAG_UPDATE_CURRENT;
        if (Build.VERSION.SDK_INT >= 23) flags |= PendingIntent.FLAG_IMMUTABLE;
        return PendingIntent.getService(c, action.hashCode(), i, flags);
    }

    private static Notification buildNotification()
    {
        Context c = sCtx;
        Intent launch = c.getPackageManager().getLaunchIntentForPackage(c.getPackageName());
        int piFlags = PendingIntent.FLAG_UPDATE_CURRENT;
        if (Build.VERSION.SDK_INT >= 23) piFlags |= PendingIntent.FLAG_IMMUTABLE;
        PendingIntent content = PendingIntent.getActivity(c, 0, launch, piFlags);

        Notification.Builder b;
        if (Build.VERSION.SDK_INT >= 26) b = new Notification.Builder(c, CHANNEL_ID);
        else b = new Notification.Builder(c);

        b.setContentTitle(sTitle.isEmpty() ? "飞雪音乐" : sTitle)
            .setContentText(sArtist.isEmpty() ? "飞雪音乐" : sArtist)
            .setSmallIcon(R.mipmap.ic_launcher)
            .setContentIntent(content)
            .setOngoing(sPlaying)
            .setOnlyAlertOnce(true)
            .setVisibility(Notification.VISIBILITY_PUBLIC);

        Notification.MediaStyle style = new Notification.MediaStyle();
        if (sSession != null) style.setMediaSession(sSession.getSessionToken());
        style.setShowActionsInCompactView(0, 1, 2);
        b.setStyle(style);

        b.addAction(new Notification.Action.Builder(
                        android.R.drawable.ic_media_previous, "上一首", actionIntent(c, ACTION_PREV)).build())
         .addAction(new Notification.Action.Builder(
                        sPlaying ? android.R.drawable.ic_media_pause : android.R.drawable.ic_media_play,
                        sPlaying ? "暂停" : "播放",
                        actionIntent(c, sPlaying ? ACTION_PAUSE : ACTION_PLAY)).build())
         .addAction(new Notification.Action.Builder(
                        android.R.drawable.ic_media_next, "下一首", actionIntent(c, ACTION_NEXT)).build());

        return b.build();
    }
}
