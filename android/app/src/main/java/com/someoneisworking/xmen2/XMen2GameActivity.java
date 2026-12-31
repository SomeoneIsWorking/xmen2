package com.someoneisworking.xmen2;

import android.content.Intent;
import android.content.res.ColorStateList;
import android.graphics.Color;
import android.graphics.Typeface;
import android.os.Bundle;
import android.util.Log;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.ProgressBar;
import android.widget.TextView;

import io.github.someoneisworking.android.AndroidActivity;

/**
 * The app's one activity. The native program finds the game or asks for it on its own setup
 * screen, with {@link XMen2InstallSetup} for the system's pickers, and then plays it.
 */
public final class XMen2GameActivity extends AndroidActivity {
    private static final String TAG = "XMen2";
    private static final String GPU_SELFTEST = "com.someoneisworking.xmen2.debug.gpu_selftest";
    /** Debug-only map request consumed before the native runner starts. */
    private static final String BOOT_MAP = "com.someoneisworking.xmen2.debug.boot_map";
    private static final String TRACE_FILES = "com.someoneisworking.xmen2.trace.files";
    private static final String TRACE_PERFORMANCE =
            "com.someoneisworking.xmen2.trace.performance";
    private static final String TRACE_DRAW_DUMP = "com.someoneisworking.xmen2.trace.draw_dump";

    private static final int COVER_TEXT = 0xf5f4f9ff;

    private XMen2InstallSetup setup;
    /** What stands over the empty window until the program has a picture; the screen's thread. */
    private View cover;

    private static native boolean nativeConfigure(String dataDirectory, boolean traceFiles,
                                                  boolean tracePerformance,
                                                  boolean traceDrawDump, String bootMap);

    @Override
    protected void onCreate(Bundle state) {
        super.onCreate(state);
        setup = new XMen2InstallSetup(this, state);
        putCover();
        /* The native program starts only once this activity has its surface. */
        if (!nativeConfigure(getFilesDir().getAbsolutePath(), debugFlag(TRACE_FILES),
                debugFlag(TRACE_PERFORMANCE), debugFlag(TRACE_DRAW_DUMP),
                BuildConfig.DEBUG ? getIntent().getStringExtra(BOOT_MAP) : null)) {
            Log.e(TAG, "the start's settings were refused");
            finish();
        }
    }

    /** For the native program (src/native/start_cover_android.cpp). */
    public void showCover() {
        runOnUiThread(this::putCover);
    }

    /** The program's first picture is there. */
    public void liftCover() {
        runOnUiThread(() -> {
            if (cover != null) {
                ((ViewGroup) cover.getParent()).removeView(cover);
                cover = null;
            }
        });
    }

    /** The game's own "Loading" bar (src/ui/loading_document.cpp), at the same place. */
    private void putCover() {
        if (cover != null) return;
        TextView word = new TextView(this);
        word.setText("Loading");
        word.setTextColor(COVER_TEXT);
        word.setTextSize(18);
        word.setTypeface(Typeface.DEFAULT_BOLD);
        word.setGravity(Gravity.CENTER);
        ProgressBar bar = new ProgressBar(this, null, android.R.attr.progressBarStyleHorizontal);
        bar.setIndeterminate(true);
        bar.setIndeterminateTintList(ColorStateList.valueOf(COVER_TEXT));
        LinearLayout plate = new LinearLayout(this);
        plate.setOrientation(LinearLayout.VERTICAL);
        plate.addView(word);
        plate.addView(bar);
        FrameLayout screen = new FrameLayout(this);
        screen.setBackgroundColor(Color.BLACK);
        int wide = getResources().getDisplayMetrics().widthPixels;
        int high = getResources().getDisplayMetrics().heightPixels;
        FrameLayout.LayoutParams place = new FrameLayout.LayoutParams(
                Math.max(wide, high) * 3 / 10, ViewGroup.LayoutParams.WRAP_CONTENT,
                Gravity.BOTTOM | Gravity.CENTER_HORIZONTAL);
        place.bottomMargin = Math.min(wide, high) * 7 / 100;
        screen.addView(plate, place);
        addContentView(screen, new ViewGroup.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
        cover = screen;
    }

    /** For the native setup (src/native/install_device_android.cpp). */
    public XMen2InstallSetup installSetup() {
        return setup;
    }

    @Override
    protected void onSaveInstanceState(Bundle state) {
        super.onSaveInstanceState(state);
        setup.saveState(state);
    }

    @Override
    protected void onActivityResult(int request, int result, Intent data) {
        if (!setup.handleActivityResult(request, result, data)) {
            super.onActivityResult(request, result, data);
        }
    }

    @Override
    protected void onDestroy() {
        if (isFinishing()) setup.close();
        super.onDestroy();
    }

    @Override
    protected String[] getLibraries() {
        return new String[]{"SDL3", "main"};
    }

    @Override
    protected String getMainFunction() {
        return "main";
    }

    @Override
    protected String[] getArguments() {
        if (debugFlag(GPU_SELFTEST)) {
            return new String[]{"--appimage", "--vk-selftest"};
        }
        return new String[]{"--appimage"};
    }

    private boolean debugFlag(String extra) {
        return BuildConfig.DEBUG && getIntent().getBooleanExtra(extra, false);
    }
}
