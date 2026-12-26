package com.yuanbao.imguitpl.noroot;

public final class NativeBridge {
    static {
        System.loadLibrary("akun_imgui");
    }

    public static native void nativeInit(int width, int height);
    public static native void nativeResize(int width, int height);
    public static native void nativeTouch(int action, float x, float y);
    public static native void nativeUpdateBgFrame(byte[] rgba, int width, int height);
    public static native void nativeToggleMenu();
    public static native void nativeSetMenuVisible(boolean visible);
    public static native void nativeSetRecState(boolean active, float elapsedSec);
    public static native void nativePushNotice(String msg);
    public static native void nativeSetGyro(float yaw, float pitch);
    public static native boolean nativeRenderFrame();
    public static native void nativeGetState(float[] out9);
    public static native void nativeDestroyGL();
}
