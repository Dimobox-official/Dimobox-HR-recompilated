package com.dimobox.hrrecomp;

import android.hardware.input.InputManager;
import android.os.SystemClock;
import android.view.*;
import java.util.function.IntConsumer;
import static android.view.KeyEvent.*;
import static android.view.MotionEvent.*;
import static com.dimobox.hrrecomp.Gamepad.Button;

/** One active controller. Android already applies vendor key layouts for USB and Bluetooth. */
final class GamepadInput implements InputManager.InputDeviceListener, Runnable {
    private final InputManager manager;
    private final View view;
    private final IntConsumer active;
    private final Gamepad state;
    private final boolean enabled;
    private boolean queued, resting;
    private int id=-1;

    GamepadInput(View view,Gamepad state,IntConsumer active,boolean enabled) {
        this.view=view;
        this.state=state;
        this.active=active;
        this.enabled=enabled;
        manager=view.getContext().getSystemService(InputManager.class);
        if (enabled) manager.registerInputDeviceListener(this,null);
    }

    int device() { return id; }
    void mode(int mode) { state.mode(enabled?mode:Gamepad.OFF); }
    void reset() {
        state.reset();
        view.removeCallbacks(this);
        queued=false;
    }
    void idle() { reset(); resting=true; }
    void detach() {
        reset();
        id=-1;
        active.accept(-1);
    }
    void destroy() {
        if (enabled) manager.unregisterInputDeviceListener(this);
        detach();
    }
    void scan() {
        if (enabled && id<0) for(int device: InputDevice.getDeviceIds()) {
            onInputDeviceAdded(device);
            if(id>=0) break;
        }
    }
    @Override public void onInputDeviceAdded(int device) {
        if(!enabled || id>=0) return;
        InputDevice source=InputDevice.getDevice(device);
        if (source==null || source.isVirtual() || device<0 ||
                !(source.supportsSource(InputDevice.SOURCE_GAMEPAD) ||
                  source.supportsSource(InputDevice.SOURCE_JOYSTICK))) return;
        select(device);
        active.accept(device);
    }
    @Override public void onInputDeviceChanged(int device) {
        if(id==device) detach();
        onInputDeviceAdded(device);
    }
    @Override public void onInputDeviceRemoved(int device) {
        if(id==device) { detach(); scan(); }
    }

    private void schedule() {
        if (!queued && state.ticking()) {
            queued=true;
            view.postOnAnimation(this);
        }
    }
    @Override public void run() {
        queued=false;
        state.tick(SystemClock.uptimeMillis());
        schedule();
    }

    private static Button button(int code) {
        switch(code) {
            case KEYCODE_BUTTON_A: case KEYCODE_DPAD_CENTER: return Button.A;
            case KEYCODE_BUTTON_B: case KEYCODE_BACK: return Button.B;
            case KEYCODE_BUTTON_X: return Button.X;
            case KEYCODE_BUTTON_Y: return Button.Y;
            case KEYCODE_BUTTON_START: return Button.START;
            case KEYCODE_BUTTON_SELECT: return Button.SELECT;
            case KEYCODE_BUTTON_L1: return Button.LB;
            case KEYCODE_BUTTON_R1: return Button.RB;
            case KEYCODE_BUTTON_L2: return Button.LT;
            case KEYCODE_BUTTON_R2: return Button.RT;
            case KEYCODE_BUTTON_THUMBL: return Button.L3;
            case KEYCODE_BUTTON_THUMBR: return Button.R3;
            case KEYCODE_DPAD_UP: return Button.UP;
            case KEYCODE_DPAD_DOWN: return Button.DOWN;
            case KEYCODE_DPAD_LEFT: return Button.LEFT;
            case KEYCODE_DPAD_RIGHT: return Button.RIGHT;
            default: return null;
        }
    }

    private void select(int device) {
        if (id==device) return;
        reset();
        id=device;
        resting=false;
    }
    boolean key(KeyEvent event) {
        Button b=button(event.getKeyCode());
        if (b==null) return false;
        InputDevice device=event.getDevice();
        if (!event.isFromSource(InputDevice.SOURCE_GAMEPAD)
                && !event.isFromSource(InputDevice.SOURCE_JOYSTICK)
                && (device==null || !(device.supportsSource(InputDevice.SOURCE_GAMEPAD)
                    || device.supportsSource(InputDevice.SOURCE_JOYSTICK)))) return false;
        if (!enabled || event.getRepeatCount()!=0 && event.getAction()==KeyEvent.ACTION_DOWN) return true;
        int sourceId=Math.max(0,event.getDeviceId());
        if (event.getAction()!=KeyEvent.ACTION_DOWN && sourceId!=id) return true;
        if(resting && event.getAction()!=KeyEvent.ACTION_DOWN) return true;
        select(sourceId);
        resting=false;
        if (state.key(b,event.getAction()==KeyEvent.ACTION_DOWN && !event.isCanceled(),SystemClock.uptimeMillis()))
            active.accept(id);
        schedule();
        return true;
    }

    private static float trigger(MotionEvent e,int axis,int alternate) {
        return Math.max(0,Math.min(1,Math.max(e.getAxisValue(axis),e.getAxisValue(alternate))));
    }
    boolean motion(MotionEvent e) {
        if (!e.isFromSource(InputDevice.SOURCE_JOYSTICK) && !e.isFromSource(InputDevice.SOURCE_GAMEPAD))
            return false;
        if (!enabled) return true;
        if (e.getActionMasked()==MotionEvent.ACTION_CANCEL) { if (id==e.getDeviceId()) detach(); return true; }
        if (e.getActionMasked()!=MotionEvent.ACTION_MOVE) return true;
        InputDevice device=e.getDevice();
        boolean xy=device!=null && device.getMotionRange(AXIS_Z)==null
                && device.getMotionRange(AXIS_RX)!=null && device.getMotionRange(AXIS_RY)!=null;
        float x=e.getAxisValue(AXIS_X), y=e.getAxisValue(AXIS_Y);
        float rx=e.getAxisValue(xy?AXIS_RX:AXIS_Z), ry=e.getAxisValue(xy?AXIS_RY:AXIS_RZ);
        float hx=e.getAxisValue(AXIS_HAT_X), hy=e.getAxisValue(AXIS_HAT_Y);
        float lt=trigger(e,AXIS_LTRIGGER,AXIS_BRAKE), rt=trigger(e,AXIS_RTRIGGER,AXIS_GAS);
        if ((resting || id!=e.getDeviceId()) && Math.hypot(x,y)<=.20 && Math.hypot(rx,ry)<=.18 &&
                Math.abs(hx)<.5 && Math.abs(hy)<.5 && lt<.2 && rt<.2) return true;
        select(e.getDeviceId());
        resting=false;
        if (state.axes(x,y,rx,ry,hx,hy,lt,rt,SystemClock.uptimeMillis())) active.accept(id);
        schedule();
        return true;
    }
}
