package com.pangames.kord;

import android.util.Log;

/**
 * JNI bridge between the Android flat-screen HUD and libkordflat.so.
 */
public final class KordBridge {
    private static final String TAG = "KordFlat";
    private static volatile boolean sLoaded = false;

    // Action button bitmask
    public static final int BTN_JUMP    = 1 << 0;
    public static final int BTN_SPRINT  = 1 << 1;
    public static final int BTN_LHAND   = 1 << 2;
    public static final int BTN_RHAND   = 1 << 3;
    public static final int BTN_MENU    = 1 << 4;
    public static final int BTN_TRIGGER = 1 << 5;

    // Emote & camera FX bitmask
    public static final int FX_HEAD_180     = 1 << 0;
    public static final int FX_HEAD_UPSIDE  = 1 << 1;
    public static final int FX_HEAD_SPIN    = 1 << 2;
    public static final int FX_NECK_BREAK   = 1 << 3;
    public static final int FX_BOBBLEHEAD   = 1 << 4;
    public static final int FX_TWISTED_ARMS = 1 << 5;
    public static final int FX_HELICOPTER   = 1 << 6;
    public static final int FX_TPOSE        = 1 << 7;
    public static final int FX_NARUTO_RUN   = 1 << 8;
    public static final int FX_WAVE         = 1 << 9;
    public static final int FX_CLAP         = 1 << 10;
    public static final int FX_FLAIL        = 1 << 11;
    public static final int FX_DANCE        = 1 << 12;
    public static final int FX_SPIN_BODY    = 1 << 13;
    public static final int FX_GLITCH       = 1 << 14;
    public static final int FX_SELFIE_CAM   = 1 << 15;
    public static final int FX_THIRD_PERSON = 1 << 16;
    public static final int FX_INVERT_CAM   = 1 << 17;

    static {
        try {
            System.loadLibrary("kordflat");
            sLoaded = true;
            Log.i(TAG, "Loaded libkordflat.so");
        } catch (Throwable t) {
            Log.e(TAG, "Failed to load libkordflat.so", t);
        }
    }

    public static boolean isLoaded() {
        return sLoaded;
    }

    public static void init() {
        if (sLoaded) nativeInit();
    }

    public static void setMove(float x, float y) {
        if (sLoaded) nativeSetMove(x, y);
    }

    public static void addLook(float dYaw, float dPitch) {
        if (sLoaded) nativeAddLook(dYaw, dPitch);
    }

    public static void setButtons(int mask) {
        if (sLoaded) nativeSetButtons(mask);
    }

    public static void setFxMask(int mask) {
        if (sLoaded) nativeSetFxMask(mask);
    }

    public static void setMicMuted(boolean muted) {
        if (sLoaded) nativeSetMicMuted(muted);
    }

    public static void resetCamera() {
        if (sLoaded) nativeResetCamera();
    }

    public static void reconnect() {
        if (sLoaded) nativeReconnect();
    }

    private static native void nativeInit();
    private static native void nativeSetMove(float x, float y);
    private static native void nativeAddLook(float dYaw, float dPitch);
    private static native void nativeSetButtons(int mask);
    private static native void nativeSetFxMask(int mask);
    private static native void nativeSetMicMuted(boolean muted);
    private static native void nativeResetCamera();
    private static native void nativeReconnect();
}
