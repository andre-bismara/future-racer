package com.andrebismara.futureracer;

import android.app.Activity;
import android.os.Bundle;
import android.view.KeyEvent;
import android.view.View;
import android.view.WindowManager;

// MainActivity: the app screen that hosts the game
public class MainActivity extends Activity {
    private GameView view;
    private static boolean started;

    // onCreate: initialises the game once and creates the view
    @Override protected void onCreate(Bundle state) {
        super.onCreate(state);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        if (!started) { Native.init(); started = true; }
        view = new GameView(this);
        setContentView(view);
    }

    // Resume and pause start and stop the game threads
    @Override protected void onResume() { super.onResume(); hideBars(); view.start(); }
    @Override protected void onPause() { view.stop(); super.onPause(); }

    // onWindowFocusChanged: hides the system bars again
    @Override public void onWindowFocusChanged(boolean focus) {
        super.onWindowFocusChanged(focus);
        if (focus) hideBars();
    }

    // hideBars: enables immersive full screen
    private void hideBars() {
        getWindow().getDecorView().setSystemUiVisibility(
            View.SYSTEM_UI_FLAG_FULLSCREEN | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
            | View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY | View.SYSTEM_UI_FLAG_LAYOUT_STABLE
            | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION);
    }

    /* keyboards, gamepads and the Back button */
    // dispatchKeyEvent: forwards game keys to the view
    @Override public boolean dispatchKeyEvent(KeyEvent e) {
        int bit = GameView.keyBit(e.getKeyCode());
        if (bit == 0) return super.dispatchKeyEvent(e);
        view.key(bit, e.getAction() == KeyEvent.ACTION_DOWN);
        return true;
    }
}
