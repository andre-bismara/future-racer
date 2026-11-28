package com.andrebismara.futureracer;

/** The game core, written in C. */
final class Native {
    static { System.loadLibrary("futureracer"); }
    static native void init();
    static native void update(int buttons);
    static native void render(int[] pixels);
    static native void audio(short[] samples);
}
