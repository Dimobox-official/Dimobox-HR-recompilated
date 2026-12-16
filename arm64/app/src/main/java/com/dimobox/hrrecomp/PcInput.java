package com.dimobox.hrrecomp;

import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.MotionEvent;

import java.util.BitSet;

/** Win32 virtual-key state and relative mouse input for the Android host. */
final class PcInput {
    private final BitSet held = new BitSet(256);
    private int mouseButtons;
    private float deltaX;
    private float deltaY;

    boolean onKey(KeyEvent event) {
        int code = virtualKey(event.getKeyCode());
        if (code == 0 || event.getAction() == KeyEvent.ACTION_MULTIPLE) {
            return false;
        }
        held.set(code, event.getAction() == KeyEvent.ACTION_DOWN);
        return true;
    }

    boolean onCapturedPointer(MotionEvent event) {
        if (!event.isFromSource(InputDevice.SOURCE_MOUSE_RELATIVE)
                && !event.isFromSource(InputDevice.SOURCE_MOUSE)) {
            return false;
        }
        if (event.getActionMasked() == MotionEvent.ACTION_CANCEL) {
            mouseButtons = 0;
            return true;
        }
        if (event.isFromSource(InputDevice.SOURCE_MOUSE_RELATIVE)) {
            deltaX += event.getX();
            deltaY += event.getY();
        } else {
            deltaX += event.getAxisValue(MotionEvent.AXIS_RELATIVE_X);
            deltaY += event.getAxisValue(MotionEvent.AXIS_RELATIVE_Y);
        }
        mouseButtons = event.getButtonState();
        return true;
    }

    boolean isDown(int virtualKey) {
        switch (virtualKey) {
            case 0x01: return (mouseButtons & MotionEvent.BUTTON_PRIMARY) != 0;
            case 0x02: return (mouseButtons & MotionEvent.BUTTON_SECONDARY) != 0;
            case 0x04: return (mouseButtons & MotionEvent.BUTTON_TERTIARY) != 0;
            case 0x10: return held.get(0xA0) || held.get(0xA1);
            default: return held.get(virtualKey);
        }
    }

    float[] consumeMouseDelta() {
        float[] delta = {deltaX, deltaY};
        clearMouse();
        return delta;
    }

    void clearMouse() {
        deltaX = deltaY = 0;
    }

    void reset() {
        held.clear();
        mouseButtons = 0;
        clearMouse();
    }

    static int virtualKey(int androidKey) {
        if (androidKey >= KeyEvent.KEYCODE_A && androidKey <= KeyEvent.KEYCODE_Z) {
            return 'A' + androidKey - KeyEvent.KEYCODE_A;
        }
        if (androidKey >= KeyEvent.KEYCODE_0 && androidKey <= KeyEvent.KEYCODE_9) {
            return '0' + androidKey - KeyEvent.KEYCODE_0;
        }
        switch (androidKey) {
            case KeyEvent.KEYCODE_ENTER:
            case KeyEvent.KEYCODE_NUMPAD_ENTER: return 0x0D;
            case KeyEvent.KEYCODE_DEL: return 0x08;
            case KeyEvent.KEYCODE_FORWARD_DEL: return 0x2E;
            case KeyEvent.KEYCODE_DPAD_LEFT: return 0x25;
            case KeyEvent.KEYCODE_DPAD_UP: return 0x26;
            case KeyEvent.KEYCODE_DPAD_RIGHT: return 0x27;
            case KeyEvent.KEYCODE_DPAD_DOWN: return 0x28;
            case KeyEvent.KEYCODE_MOVE_HOME: return 0x24;
            case KeyEvent.KEYCODE_MOVE_END: return 0x23;
            case KeyEvent.KEYCODE_ESCAPE: return 0x1B;
            case KeyEvent.KEYCODE_SPACE: return 0x20;
            case KeyEvent.KEYCODE_SHIFT_LEFT: return 0xA0;
            case KeyEvent.KEYCODE_SHIFT_RIGHT: return 0xA1;
            default: return 0;
        }
    }
}
