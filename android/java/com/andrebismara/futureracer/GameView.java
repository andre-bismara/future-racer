package com.andrebismara.futureracer;

import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Rect;
import android.graphics.RectF;
import android.media.AudioFormat;
import android.media.AudioManager;
import android.media.AudioTrack;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.SurfaceHolder;
import android.view.SurfaceView;

/** Draws the 320x240 frame with sharp pixels and provides the touch controls. */
final class GameView extends SurfaceView {
    /* must match platform.h */
    static final int LEFT = 1, RIGHT = 2, ACCEL = 16, BRAKE = 32, BOOST = 64, START = 128, BACK = 256;

    private static final int[] BITS = {LEFT, RIGHT, ACCEL, BRAKE, BOOST, START, BACK};
    private static final String[] LABELS = {"<", ">", "GAS", "BRAKE", "BOOST", "START", "MENU"};
    private final RectF[] buttons = new RectF[BITS.length];
    private final int[] pixels = new int[320 * 240];
    private final Bitmap frame = Bitmap.createBitmap(320, 240, Bitmap.Config.ARGB_8888);
    private final Paint sharp = new Paint();
    private final Paint ui = new Paint(Paint.ANTI_ALIAS_FLAG);
    private volatile int touch, keys, tapped;
    private volatile boolean running;
    private Thread video, sound;

    GameView(Context c) {
        super(c);
        sharp.setFilterBitmap(false);
        for (int i = 0; i < buttons.length; i++) buttons[i] = new RectF();
        setFocusable(true);
    }

    // keyBit: maps a key or gamepad code to a game button
    static int keyBit(int code) {
        switch (code) {
            case KeyEvent.KEYCODE_DPAD_LEFT: case KeyEvent.KEYCODE_A: return LEFT;
            case KeyEvent.KEYCODE_DPAD_RIGHT: case KeyEvent.KEYCODE_D: return RIGHT;
            case KeyEvent.KEYCODE_BUTTON_A: case KeyEvent.KEYCODE_BUTTON_R2:
            case KeyEvent.KEYCODE_DPAD_UP: case KeyEvent.KEYCODE_W: return ACCEL;
            case KeyEvent.KEYCODE_BUTTON_X: case KeyEvent.KEYCODE_BUTTON_L2:
            case KeyEvent.KEYCODE_DPAD_DOWN: case KeyEvent.KEYCODE_S: return BRAKE;
            case KeyEvent.KEYCODE_BUTTON_B: case KeyEvent.KEYCODE_BUTTON_R1:
            case KeyEvent.KEYCODE_SPACE: return BOOST;
            case KeyEvent.KEYCODE_BUTTON_START: case KeyEvent.KEYCODE_ENTER:
            case KeyEvent.KEYCODE_BACK: return START;
            case KeyEvent.KEYCODE_BUTTON_SELECT: case KeyEvent.KEYCODE_DEL: return BACK;
            default: return 0;
        }
    }

    // key: records a key press or release
    synchronized void key(int bit, boolean down) {
        if (down) { keys |= bit; tapped |= bit; } else keys &= ~bit;
    }

    // layout: positions the touch buttons for the screen size
    private void layout(int w, int h) {
        float u = h / 10f;
        buttons[0].set(0.3f * u, h - 2.8f * u, 2.5f * u, h - 0.4f * u);
        buttons[1].set(2.8f * u, h - 2.8f * u, 5.0f * u, h - 0.4f * u);
        buttons[2].set(w - 2.5f * u, h - 3.2f * u, w - 0.3f * u, h - 0.4f * u);
        buttons[3].set(w - 4.9f * u, h - 2.4f * u, w - 2.8f * u, h - 0.4f * u);
        buttons[4].set(w - 2.5f * u, h - 5.8f * u, w - 0.3f * u, h - 3.5f * u);
        buttons[5].set(w - 2.5f * u, 1.5f * u, w - 0.3f * u, 2.9f * u);
        buttons[6].set(0.3f * u, 1.5f * u, 2.5f * u, 2.9f * u);
    }

    // onTouchEvent: converts touches into pressed buttons
    @Override public boolean onTouchEvent(MotionEvent e) {
        int mask = 0, action = e.getActionMasked();
        if (action != MotionEvent.ACTION_UP && action != MotionEvent.ACTION_CANCEL) {
            for (int p = 0; p < e.getPointerCount(); p++) {
                if (action == MotionEvent.ACTION_POINTER_UP && p == e.getActionIndex()) continue;
                for (int i = 0; i < buttons.length; i++)
                    if (buttons[i].contains(e.getX(p), e.getY(p))) mask |= BITS[i];
            }
        }
        synchronized (this) { tapped |= mask & ~touch; touch = mask; }
        return true;
    }

    // start: starts the video and sound threads
    void start() {
        running = true;
        touch = keys = tapped = 0;
        video = new Thread() { @Override public void run() { videoLoop(); } };
        sound = new Thread() { @Override public void run() { soundLoop(); } };
        video.start();
        sound.start();
    }

    // stop: stops both threads and waits for them
    void stop() {
        running = false;
        try { video.join(); sound.join(); } catch (InterruptedException e) { Thread.currentThread().interrupt(); }
    }

    // videoLoop: updates and draws the game 30 times per second
    private void videoLoop() {
        final long step = 1000000000L / 30;
        long next = System.nanoTime();
        while (running) {
            int input;
            synchronized (this) { input = touch | keys | tapped; tapped = 0; }
            Native.update(input);
            Native.render(pixels);
            draw();
            next += step;
            long wait = next - System.nanoTime();
            if (wait > 0) {
                try { Thread.sleep(wait / 1000000, (int) (wait % 1000000)); } catch (InterruptedException e) { return; }
            } else if (wait < -5 * step) next = System.nanoTime();
        }
    }

    // draw: shows the scaled frame and touch buttons
    private void draw() {
        SurfaceHolder holder = getHolder();
        if (!holder.getSurface().isValid()) return;
        Canvas c = holder.lockCanvas();
        if (c == null) return;
        int w = c.getWidth(), h = c.getHeight();
        layout(w, h);
        frame.setPixels(pixels, 0, 320, 0, 0, 320, 240);
        int dh = Math.min(h, w * 3 / 4), dw = dh * 4 / 3;
        c.drawColor(0xFF000000);
        c.drawBitmap(frame, null, new Rect((w - dw) / 2, (h - dh) / 2, (w + dw) / 2, (h + dh) / 2), sharp);
        for (int i = 0; i < buttons.length; i++) {
            RectF b = buttons[i];
            ui.setColor((touch & BITS[i]) != 0 ? 0x8800F0FF : 0x33FFFFFF);
            c.drawRoundRect(b, h / 40f, h / 40f, ui);
            ui.setColor(0xCCFFFFFF);
            ui.setTextAlign(Paint.Align.CENTER);
            ui.setTextSize(h / (LABELS[i].length() > 1 ? 22f : 12f));
            c.drawText(LABELS[i], b.centerX(), b.centerY() + ui.getTextSize() / 3, ui);
        }
        holder.unlockCanvasAndPost(c);
    }

    @SuppressWarnings("deprecation")
    // soundLoop: streams generated audio to the device
    private void soundLoop() {
        int min = AudioTrack.getMinBufferSize(44100, AudioFormat.CHANNEL_OUT_MONO, AudioFormat.ENCODING_PCM_16BIT);
        AudioTrack track = new AudioTrack(AudioManager.STREAM_MUSIC, 44100, AudioFormat.CHANNEL_OUT_MONO,
                AudioFormat.ENCODING_PCM_16BIT, Math.max(min, 4096), AudioTrack.MODE_STREAM);
        if (track.getState() != AudioTrack.STATE_INITIALIZED) return;
        short[] chunk = new short[512];
        track.play();
        while (running) {
            Native.audio(chunk);
            track.write(chunk, 0, chunk.length);
        }
        track.release();
    }
}
