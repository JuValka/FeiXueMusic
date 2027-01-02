package com.lkii.solara;

import android.Manifest;
import android.content.pm.PackageManager;
import android.graphics.drawable.GradientDrawable;
import android.os.Build;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.widget.FrameLayout;
import android.widget.ImageView;
import android.widget.LinearLayout;
import android.widget.TextView;

import org.qtproject.qt.android.bindings.QtActivity;

/**
 * 启动页兜底：
 * Qt 的 SurfaceView 在画出第一帧之前是纯黑，会露出约 0.3~0.5s 黑屏。
 * 这里在 onCreate 里往 content 上盖一层与 QML 启动图同款（雾蓝渐变 + 音符 + 名称）的原生 View，
 * C++ 侧在第一帧 frameSwapped 时通过 dismissSplash() 淡出，视觉上系统启动画面 -> 启动页 无黑屏、无跳变。
 */
public class FeiXueActivity extends QtActivity {
    private static FeiXueActivity sInstance;
    private View mSplash;
    /* 已经撤过一次启动页：Activity 重建（旋转/回前台）时不要再盖回去，否则会一直卡在启动页 */
    private static boolean sSplashDone = false;

    private int dp(float v) {
        return (int) (TypedValue.applyDimension(TypedValue.COMPLEX_UNIT_DIP, v, getResources().getDisplayMetrics()) + 0.5f);
    }

    @Override
    public void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        sInstance = this;
        if (savedInstanceState == null) {
            // 全新启动：允许重新挂启动页（上一次进程里撤过不影响这次冷启动）
            sSplashDone = false;
        }

        ensureSplash();
        requestNotificationPermission();
    }

    /** Android 13+ 需要 POST_NOTIFICATIONS 才能显示媒体通知（通知栏 / 锁屏上的播放控制就靠它） */
    private void requestNotificationPermission() {
        if (Build.VERSION.SDK_INT < 33) return;
        if (checkSelfPermission(Manifest.permission.POST_NOTIFICATIONS) == PackageManager.PERMISSION_GRANTED) return;
        requestPermissions(new String[] { Manifest.permission.POST_NOTIFICATIONS }, 4701);
    }

    /** 挂启动页；root 视图还没就绪时稍后重试，避免“启动页没盖上、先露出空白帧” */
    private int mSplashRetry = 0;

    private void ensureSplash() {
        if (sSplashDone || mSplash != null) {
            return;
        }
        ViewGroup root = findViewById(android.R.id.content);
        if (root == null && mSplashRetry++ < 200) {
            new Handler(Looper.getMainLooper()).postDelayed(new Runnable() {
                @Override
                public void run() {
                    ensureSplash();
                }
            }, 16);
            return;
        }

        FrameLayout overlay = new FrameLayout(this);
        overlay.setBackground(new GradientDrawable(GradientDrawable.Orientation.TOP_BOTTOM,
                new int[]{0xFFEDF3FD, 0xFFDCE6F6, 0xFFCFDCED}));
        overlay.setClickable(true);
        overlay.setFocusable(false);

        LinearLayout col = new LinearLayout(this);
        col.setOrientation(LinearLayout.VERTICAL);
        col.setGravity(Gravity.CENTER);
        col.setLayoutParams(new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));

        int logo = dp(116);
        ImageView iv = new ImageView(this);
        iv.setImageResource(R.drawable.splash_logo);
        iv.setScaleType(ImageView.ScaleType.FIT_CENTER);
        LinearLayout.LayoutParams ivLp = new LinearLayout.LayoutParams(logo, logo);
        ivLp.gravity = Gravity.CENTER_HORIZONTAL;
        ivLp.bottomMargin = dp(16);
        col.addView(iv, ivLp);

        TextView title = new TextView(this);
        title.setText("飞雪音乐");
        title.setTextSize(TypedValue.COMPLEX_UNIT_SP, 22);
        title.setTextColor(0xFF1B2330);
        title.setLetterSpacing(0.09f);
        title.setGravity(Gravity.CENTER);
        LinearLayout.LayoutParams tLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        tLp.gravity = Gravity.CENTER_HORIZONTAL;
        tLp.bottomMargin = dp(6);
        col.addView(title, tLp);

        TextView sub = new TextView(this);
        sub.setText("极简 · 毛玻璃 · 无损");
        sub.setTextSize(TypedValue.COMPLEX_UNIT_SP, 11);
        sub.setTextColor(0xFF8A93A5);
        sub.setLetterSpacing(0.06f);
        sub.setGravity(Gravity.CENTER);
        col.addView(sub, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT));

        overlay.addView(col);
        root.addView(overlay, new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
        mSplash = overlay;
    }

    @Override
    protected void onDestroy() {
        sInstance = null;
        mSplash = null;
        super.onDestroy();
    }

    /** 由 C++ 在第一帧画出后调用，淡出并移除启动页。 */
    public static void dismissSplash() {
        final FeiXueActivity act = sInstance;
        if (act == null) {
            return;
        }
        act.runOnUiThread(new Runnable() {
            @Override
            public void run() {
                final View v = act.mSplash;
                if (v == null) {
                    return;
                }
                act.mSplash = null;
                sSplashDone = true;
                v.animate().alpha(0f).setDuration(260).withEndAction(new Runnable() {
                    @Override
                    public void run() {
                        ViewGroup parent = (ViewGroup) v.getParent();
                        if (parent != null) {
                            parent.removeView(v);
                        }
                    }
                }).start();
            }
        });
    }
}
