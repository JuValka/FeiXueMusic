package com.lkii.solara;

import android.graphics.drawable.GradientDrawable;
import android.os.Bundle;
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

    private int dp(float v) {
        return (int) (TypedValue.applyDimension(TypedValue.COMPLEX_UNIT_DIP, v, getResources().getDisplayMetrics()) + 0.5f);
    }

    @Override
    public void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        sInstance = this;

        ViewGroup root = findViewById(android.R.id.content);
        if (root == null) {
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
