package com.dimobox.hrrecomp;

import android.content.SharedPreferences;
import android.view.InputDevice;

/** A single physical slot. Negative style means keep the slot neutral for touch. */
final class ControllerHints {
    private final String preference;
    private final float sensitivity;
    private int current=-1, family;

    ControllerHints(SharedPreferences prefs) {
        preference=prefs.getString("controllerStyle","auto");
        sensitivity=Integer.parseInt(prefs.getString("padSens","100"))/100f;
    }

    private static native boolean nativeState(int family,int buttons,int lt,int rt,
                                               int lx,int ly,int rx,int ry);
    private void select(int device) {
        if (current==device) return;
        current=device;
        InputDevice source=InputDevice.getDevice(device);
        family=Gamepad.family(preference,source==null?0:source.getVendorId(),
                              source==null?"":source.getName());
    }
    void active(int device) {
        if (current==device) return;
        if (device<0) { destroy(); return; }
        select(device);
        nativeState(family,0,0,0,0,0,0,0);
    }
    int family() { return family; }
    void idle() {
        if(current>=0) nativeState(-family,0,0,0,0,0,0,0);
    }
    void destroy() {
        if(current>=0) nativeState(0,0,0,0,0,0,0,0);
        current=-1;
    }
    boolean report(int device,int buttons,float lx,float ly,float rx,float ry,float lt,float rt) {
        if (device<0) return false;
        select(device);
        return nativeState(family,buttons,Math.round(lt*255),Math.round(rt*255),
                Gamepad.axis(lx),Gamepad.axis(-ly),Gamepad.axis(rx*sensitivity),Gamepad.axis(-ry*sensitivity));
    }
}
