package com.pangames.kord;

import android.util.Log;

public final class KordBridge {
    private static final String TAG = "KordFlat";
    private static volatile boolean sLoaded = false;

    public static final int BTN_JUMP    = 1 << 0;
    public static final int BTN_SPRINT  = 1 << 1;
    public static final int BTN_LHAND   = 1 << 2;
    public static final int BTN_RHAND   = 1 << 3;
    public static final int BTN_MENU    = 1 << 4;
    public static final int BTN_TRIGGER = 1 << 5;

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

    public static void resetCamera() {
        if (sLoaded) nativeResetCamera();
    }

    public static String getDebugStatus() {
        return sLoaded ? nativeGetDebugStatus() : "unloaded";
    }

    private static native void nativeInit();
    private static native void nativeSetMove(float x, float y);
    private static native void nativeAddLook(float dYaw, float dPitch);
    private static native void nativeSetButtons(int mask);
    private static native void nativeResetCamera();
    private static native String nativeGetDebugStatus();
}
