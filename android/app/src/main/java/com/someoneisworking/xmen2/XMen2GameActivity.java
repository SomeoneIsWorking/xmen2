package com.someoneisworking.xmen2;

import android.content.Intent;
import android.os.Bundle;
import android.util.Log;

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

    private XMen2InstallSetup setup;

    private static native boolean nativeConfigure(String dataDirectory, boolean traceFiles,
                                                  boolean tracePerformance,
                                                  boolean traceDrawDump, String bootMap);

    @Override
    protected void onCreate(Bundle state) {
        super.onCreate(state);
        setup = new XMen2InstallSetup(this, state);
        /* The native program starts only once this activity has its surface. */
        if (!nativeConfigure(getFilesDir().getAbsolutePath(), debugFlag(TRACE_FILES),
                debugFlag(TRACE_PERFORMANCE), debugFlag(TRACE_DRAW_DUMP),
                BuildConfig.DEBUG ? getIntent().getStringExtra(BOOT_MAP) : null)) {
            Log.e(TAG, "the start's settings were refused");
            finish();
        }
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
