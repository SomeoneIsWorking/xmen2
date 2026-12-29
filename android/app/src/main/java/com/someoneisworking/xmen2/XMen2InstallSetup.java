package com.someoneisworking.xmen2;

import android.app.Activity;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.os.Build;
import android.os.Bundle;
import android.os.SystemClock;
import android.util.Log;

import io.github.someoneisworking.android.AndroidDocumentImport;
import io.github.someoneisworking.android.AndroidDocumentTree;
import io.github.someoneisworking.android.AndroidImportProgress;

import java.io.File;
import java.io.IOException;
import java.util.concurrent.ConcurrentLinkedQueue;

/**
 * Android's part of the setup screen: the system's pickers, the folder the player keeps the game
 * and its saves in, and the copies between them. What the screen says and does next is native
 * (src/native/install_steps.hpp), which calls the public methods from its own threads.
 */
public final class XMen2InstallSetup {
    private static final String TAG = "XMen2";
    private static final int ZIP_REQUEST = 0x5847;
    private static final int NOTIFICATION_REQUEST = 0x5848;
    private static final int NOTIFICATION_ID = 0x5849;
    private static final int FOLDER_REQUEST = 0x584A;
    private static final long NOTIFICATION_INTERVAL_MILLIS = 500;
    private static final String PICKER_STATE = "xmen2-picker";
    private static final String FOLDER_KEY = "install-folder";
    private static final String SUGGESTED_FOLDER = "Documents";
    private static final String GAME_LEAF = "game";
    /* The package-storage install every release before the shared folder used. */
    private static final String RETIRED_INSTALL = "game";
    private static final String UNPACKED_LEAF = ".x2-prepared";
    private static final int MAXIMUM_ENTRIES = 100_000;
    private static final long MAXIMUM_IMPORT_BYTES = 4L * 1024L * 1024L * 1024L;

    /** What a picker or a copy came to, in the names install_device_android.cpp reads. */
    private static final String FOLDER_PICKED = "folder";
    private static final String NOTHING_PICKED = "nothing";
    private static final String ARCHIVE_COPIED = "archive";
    private static final String GAME_PLACED = "placed";
    private static final String FAILED = "failed";

    private final Activity activity;
    private final AndroidDocumentImport importer;
    private final AndroidImportProgress notification;
    private final ConcurrentLinkedQueue<String[]> events = new ConcurrentLinkedQueue<>();
    private volatile AndroidDocumentTree folder;
    private volatile AndroidDocumentImport.Result imported;
    private volatile long copiedBytes;
    private volatile long totalBytes;
    private boolean askedForNotifications;
    private boolean notified;
    private long notifiedAt;

    XMen2InstallSetup(Activity activity, Bundle state) {
        this.activity = activity;
        notification = new AndroidImportProgress(activity, NOTIFICATION_ID, "xmen2_game_import",
                "Game File Installation", "Installing X-Men Legends II", activity.getClass());
        importer = new AndroidDocumentImport(activity, storageRoot(),
                new AndroidDocumentImport.Limits(MAXIMUM_ENTRIES, MAXIMUM_IMPORT_BYTES,
                        256 * 1024));
        importer.setProgressListener((entries, bytes, total, name) -> noteCopy(bytes, total));
        importer.restorePickerState(state == null ? null : state.getBundle(PICKER_STATE),
                importCallback());
        importer.cleanStaleImports();
        folder = AndroidDocumentTree.remembered(activity, FOLDER_KEY);
    }

    // --- The activity's own calls ---

    void saveState(Bundle state) {
        state.putBundle(PICKER_STATE, importer.savePickerState());
    }

    boolean handleActivityResult(int request, int result, Intent data) {
        if (request != FOLDER_REQUEST) {
            return importer.handleActivityResult(request, result, data);
        }
        try {
            AndroidDocumentTree picked =
                    AndroidDocumentTree.accept(activity, result, data, FOLDER_KEY);
            if (picked == null) {
                report(NOTHING_PICKED);
            } else {
                folder = picked;
                report(FOLDER_PICKED);
            }
        } catch (IOException error) {
            report(FAILED, "Could not keep access to that folder: " + error.getMessage());
        }
        return true;
    }

    void close() {
        importer.cancel();
        AndroidDocumentTree current = folder;
        if (current != null) current.cancelPublication();
        notification.stop();
    }

    // --- Native's calls, from any thread ---

    /** The folder the player picked, or null. */
    public AndroidDocumentTree folder() {
        return folder;
    }

    /** The app's own folder on shared storage, where a computer may leave a game; or null. */
    public String externalFiles() {
        File external = activity.getExternalFilesDir(null);
        return external == null ? null : external.getAbsolutePath();
    }

    /** A game a debug build was told to use, or null. */
    public String debugInstall() {
        File source = XMen2DebugInstall.requestedSource(activity);
        return source == null ? null : source.getAbsolutePath();
    }

    public void pickFolder() {
        activity.runOnUiThread(() -> {
            askForNotifications();
            if (!AndroidDocumentTree.pick(activity, FOLDER_REQUEST, SUGGESTED_FOLDER)) {
                report(FAILED, "No Android folder picker is available.");
            }
        });
    }

    public void pickArchive() {
        activity.runOnUiThread(() -> {
            noteCopy(0, 0);
            importer.pickDocument(ZIP_REQUEST, importCallback());
        });
    }

    /** Copies an unpacked game into the player's folder; the ZIP it came from goes first. */
    public void placeGame(String directory) {
        activity.runOnUiThread(() -> {
            AndroidDocumentTree target = folder;
            AndroidDocumentImport.Result source = imported;
            if (target == null || source == null) {
                report(FAILED, "Choose the folder before the ZIP.");
                return;
            }
            try {
                importer.discardValidatedDocument(source);
            } catch (IOException error) {
                report(FAILED, "Could not free the copied ZIP: " + error.getMessage());
                return;
            }
            noteCopy(0, 0);
            target.publish(new File(directory), GAME_LEAF,
                    (entries, bytes, total, name) -> noteCopy(bytes, total),
                    new AndroidDocumentTree.PublishCallback() {
                        @Override
                        public void onPublished() {
                            report(GAME_PLACED);
                        }

                        @Override
                        public void onFailed(String message) {
                            report(FAILED, "Could not copy the game into the folder: " + message);
                        }
                    });
        });
    }

    /** Removes the copied ZIP and what was unpacked of it. */
    public void discardCopies() {
        activity.runOnUiThread(() -> {
            AndroidDocumentImport.Result source = imported;
            imported = null;
            if (source == null) return;
            try {
                importer.discard(source);
            } catch (IOException error) {
                Log.w(TAG, "could not discard the copied ZIP", error);
            }
        });
    }

    /** The next thing that happened, its name first; or null. */
    public String[] takeEvent() {
        return events.poll();
    }

    /** Whether the system is copying (1 or 0), then the bytes copied and all of them. */
    public long[] copyState() {
        boolean copying = imported == null && importer.active() && totalBytes > 0
                || AndroidDocumentTree.publishing();
        return new long[] {copying ? 1 : 0, copiedBytes, totalBytes};
    }

    /** What the notification says while the copies run; empty takes it away. */
    public void notifyProgress(String text, long copied, long total) {
        activity.runOnUiThread(() -> {
            if (text.isEmpty()) {
                if (notified) notification.stop();
                notified = false;
                return;
            }
            long now = SystemClock.uptimeMillis();
            if (!notified) {
                notification.start(text, copied, total);
            } else if (now - notifiedAt >= NOTIFICATION_INTERVAL_MILLIS) {
                notification.update(text, copied, total);
            } else {
                return;
            }
            notified = true;
            notifiedAt = now;
        });
    }

    /**
     * The folder's own game is in use, so the gigabytes an old release kept in package storage go.
     */
    public void discardRetiredInstall() {
        activity.runOnUiThread(() -> {
            try {
                importer.discardPublished(RETIRED_INSTALL);
            } catch (IOException error) {
                Log.w(TAG, "could not discard the retired package-storage install", error);
            }
        });
    }

    // --- Pieces ---

    private AndroidDocumentImport.Callback importCallback() {
        return new AndroidDocumentImport.Callback() {
            @Override
            public void onImported(AndroidDocumentImport.Result result) {
                imported = result;
                report(ARCHIVE_COPIED,
                        new File(result.stagingDirectory, result.documentName).getAbsolutePath(),
                        new File(result.stagingDirectory, UNPACKED_LEAF).getAbsolutePath());
            }

            @Override
            public void onCancelled() {
                report(NOTHING_PICKED);
            }

            @Override
            public void onFailed(String message) {
                report(FAILED, message);
            }
        };
    }

    private void report(String... event) {
        events.add(event);
    }

    private void noteCopy(long bytes, long total) {
        copiedBytes = bytes;
        totalBytes = total;
    }

    /* Only an import shows a notification, so a start with a game in place asks for nothing. */
    private void askForNotifications() {
        if (askedForNotifications || Build.VERSION.SDK_INT < 33
                || activity.checkSelfPermission(android.Manifest.permission.POST_NOTIFICATIONS)
                        == PackageManager.PERMISSION_GRANTED) {
            return;
        }
        askedForNotifications = true;
        activity.requestPermissions(
                new String[] {android.Manifest.permission.POST_NOTIFICATIONS},
                NOTIFICATION_REQUEST);
    }

    private File storageRoot() {
        File obb = activity.getObbDir();
        if (obb != null && (obb.isDirectory() || obb.mkdirs())) return obb;
        return activity.getFilesDir();
    }
}
