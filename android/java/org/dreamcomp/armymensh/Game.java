package org.dreamcomp.armymensh;

import android.content.Context;
import android.hardware.input.InputManager;
import android.os.Bundle;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.View;
import android.view.ViewGroup;
import android.util.SparseBooleanArray;
import android.view.MotionEvent;
import org.libsdl.app.SDLActivity;

public class Game extends SDLActivity implements InputManager.InputDeviceListener {
    static native boolean nativeReady();
    static native void nativeTouch(int buttons, float x, float y, float rx, float ry);
    static native void nativePauseGame(boolean paused);
    static native String nativeGet(String key, String fallback);
    static native void nativeSave(String[] pairs);
    static native int nativeStatus();
    static native void nativeExit();

    final boolean handheld = "RG DS".equals(android.os.Build.MODEL);
    String layout;
    private TouchPad pad;
    private GameSettings settings;
    private InputManager devices;
    private boolean started;
    private final SparseBooleanArray menuKeys = new SparseBooleanArray();
    private int direction;

    @Override protected String[] getArguments() {
        String files = getFilesDir().getAbsolutePath();
        if (handheld) return new String[] { files, getIntent().getStringExtra("controls") == null
            ? "classic" : getIntent().getStringExtra("controls") };
        return new String[] { files };
    }

    @Override protected void onCreate(Bundle state) {
        super.onCreate(state);
        if (mBrokenLibraries || mLayout == null) return;
        layout = getIntent().getStringExtra("controls");
        if (layout == null) layout = "classic";
        pad = new TouchPad(this);
        devices = (InputManager)getSystemService(Context.INPUT_SERVICE);
        devices.registerInputDeviceListener(this, null);
        mSurface.post(new Runnable() {
            @Override public void run() {
                if (isFinishing() || isDestroyed()) return;
                if (!nativeReady()) { mSurface.postDelayed(this, 100); return; }
                started = true;
                // Attach after SDL has created its SurfaceView. An initially
                // invisible sibling can leave its bounds in the transparent
                // region until the first settings layout pass.
                mLayout.addView(pad, -1, -1);
                refreshPad();
            }
        });
    }
    private boolean hasController() {
        for (int id : devices.getInputDeviceIds()) {
            InputDevice d = devices.getInputDevice(id);
            if (d != null && !d.isVirtual() && (d.supportsSource(InputDevice.SOURCE_GAMEPAD)
                    || d.supportsSource(InputDevice.SOURCE_JOYSTICK))) return true;
        }
        return false;
    }
    private void refreshPad() {
        if (!started || settings != null) return;
        String show = nativeGet("touch_controls", "auto");
        boolean enabled = "on".equals(show) || ("auto".equals(show) && !handheld && !hasController());
        String mode = nativeGet("touch_mode", "classic");
        pad.configure(enabled, "modern".equals(mode), number("touch_opacity", 65), number("touch_size", 100));
    }
    static int number(String key, int fallback) {
        try { return Integer.parseInt(nativeGet(key, Integer.toString(fallback))); }
        catch (NumberFormatException e) { return fallback; }
    }
    @Override public void onInputDeviceAdded(int id) { refreshPad(); }
    @Override public void onInputDeviceRemoved(int id) { refreshPad(); }
    @Override public void onInputDeviceChanged(int id) { refreshPad(); }
    @Override protected void onPause() {
        if (pad != null) pad.clear();
        super.onPause();
    }
    @Override public void onWindowFocusChanged(boolean focus) {
        super.onWindowFocusChanged(focus);
        if (!focus && pad != null) pad.clear();
    }
    @Override protected void onDestroy() {
        if (devices != null) devices.unregisterInputDeviceListener(this);
        if (started) {
            pad.clear();
            nativePauseGame(false);
            started = false;
        }
        super.onDestroy();
    }
    void openSettings() {
        if (!started || settings != null || !nativeReady()) return;
        pad.clear();
        nativePauseGame(true);
        pad.setVisibility(View.INVISIBLE);
        settings = new GameSettings(this);
        mLayout.addView(settings, ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT);
        direction = 0;
        settings.requestFocus();
    }
    void resumeGame() {
        mLayout.removeView(settings);
        settings = null;
        refreshPad();
        pad.setVisibility(View.VISIBLE);
        mSurface.requestFocus();
        nativePauseGame(false);
    }
    @Override public void onBackPressed() {
        if (!started) { super.onBackPressed(); return; }
        if (settings == null) openSettings(); else settings.back();
    }
    @Override public boolean dispatchKeyEvent(KeyEvent event) {
        int k = event.getKeyCode();
        if (event.getAction() == KeyEvent.ACTION_UP) {
            if (menuKeys.get(k)) {
                menuKeys.delete(k);
                return true;
            }
            // A button held when Settings opened must still release in SDL.
            if (settings != null && mSurface.dispatchKeyEvent(event)) return true;
            return super.dispatchKeyEvent(event);
        }
        if (event.getAction() == KeyEvent.ACTION_DOWN) {
            if (event.getRepeatCount() > 0 && settings == null && menuKeys.get(k)) return true;
            if (started && (k == KeyEvent.KEYCODE_BUTTON_SELECT || k == KeyEvent.KEYCODE_ESCAPE ||
                    k == KeyEvent.KEYCODE_BACK || k == KeyEvent.KEYCODE_F1)) {
                if (event.getRepeatCount() == 0) {
                    menuKeys.put(k, true);
                    onBackPressed();
                }
                return true;
            }
            if (settings != null && settings.handle(event)) {
                if (event.getRepeatCount() == 0) menuKeys.put(k, true);
                return true;
            }
        }
        return super.dispatchKeyEvent(event);
    }
    @Override public boolean dispatchGenericMotionEvent(MotionEvent event) {
        if (settings == null || !event.isFromSource(InputDevice.SOURCE_CLASS_JOYSTICK))
            return super.dispatchGenericMotionEvent(event);
        // Some Android gamepads report their D-pad as a hat instead of four keys.
        // Keep SDL up to date while paused so stick and trigger releases reach it.
        mSurface.dispatchGenericMotionEvent(event);
        float x = event.getAxisValue(MotionEvent.AXIS_HAT_X);
        float y = event.getAxisValue(MotionEvent.AXIS_HAT_Y);
        if (x == 0 && y == 0) {
            x = event.getAxisValue(MotionEvent.AXIS_X);
            y = event.getAxisValue(MotionEvent.AXIS_Y);
        }
        int key = 0;
        if (Math.max(Math.abs(x), Math.abs(y)) > (direction == 0 ? .65f : .4f)) {
            if (Math.abs(y) >= Math.abs(x)) key = y < 0 ? KeyEvent.KEYCODE_DPAD_UP : KeyEvent.KEYCODE_DPAD_DOWN;
            else key = x < 0 ? KeyEvent.KEYCODE_DPAD_LEFT : KeyEvent.KEYCODE_DPAD_RIGHT;
        }
        if (key != 0 && key != direction) settings.handle(new KeyEvent(KeyEvent.ACTION_DOWN, key));
        direction = key;
        return true;
    }
}
