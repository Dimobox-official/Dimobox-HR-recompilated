package com.dimobox.hrrecomp;

/** Gamepad state, shared by USB and Bluetooth controllers. All calls run on the UI thread. */
final class Gamepad {
    static int family(String preference,int vendor,String name) {
        if ("ps4".equals(preference)) return 2;
        if ("xbox".equals(preference)) return 1;
        String s=name.toLowerCase(java.util.Locale.ROOT);
        if (vendor==0x054c) return 2;
        if (vendor==0x045e || s.contains("xbox")) return 1;
        return s.contains("dualshock") || s.contains("dualsense") || s.contains("ps4")
            || s.contains("playstation") || s.equals("wireless controller") ? 2 : 1;
    }

    static int axis(float value) {return Math.round(32767*Math.max(-1f,Math.min(1f,value)));}

    static final int OFF=0, VIDEO=1, MENU=2, GAME=3;
    // Each button has its XInput bit and optional keyboard/mouse fallback.
    // Triggers use analog channels. Start and wheel steps are pulses.
    enum Button {
        A(0x1000,32), B(0x2000,17), X(0x4000,'E'), Y(0x8000,'Q'),
        LB(0x0100,0), RB(0x0200,0), LT(0,258), RT(0,257),
        L3(0x0040,16), R3(0x0080,'V'),
        UP(1,0), DOWN(2,'R'), LEFT(4,'G'), RIGHT(8,9), START(16,0), SELECT(32,9);

        final int nativeBit, fallback;
        Button(int nativeBit,int fallback) {this.nativeBit=nativeBit; this.fallback=fallback;}
    }
    interface Sink {
        void input(int code, int x, int y);
        void navigate(int key);
        void skip();
        void pause();
        default boolean report(int mask,float lx,float ly,float rx,float ry,float lt,float rt){return false;}
    }

    private static final Button[] BUTTONS=Button.values();
    private float lx, ly, rx, ry, lt, rt;
    private float padX,padY,padRX,padRY;
    private boolean nativePad;
    private static int bit(Button b) { return 1 << b.ordinal(); }
    private final Sink sink;
    private final float speed;
    private final boolean directLamp;
    private int mode, keys, axes, direction;
    private long nextRepeat, last;
    private float vx, vy, carryX, carryY;
    private boolean w, a, s, d;

    Gamepad(Sink sink, float sensitivity, boolean directLamp) {
        this.sink=sink;
        this.speed=1.15f*sensitivity; // mouse units per millisecond at full deflection
        this.directLamp=directLamp;
    }

    void mode(int next) {
        if (mode!=next) { reset(); mode=next; }
    }

    void reset() {
        int held=keys|axes;
        keys=axes=direction=0;
        lx=ly=rx=ry=lt=rt=padX=padY=padRX=padRY=0;
        if (nativePad) {
            sink.report(0,0,0,0,0,0,0);
            nativePad=false;
        } else if (mode==GAME) {
            changes(held,0);
            move(0,0);
        }
        vx=vy=carryX=carryY=0;
        last=nextRepeat=0;
    }

    boolean key(Button button, boolean down, long now) {
        if (mode==OFF) return false;
        int old=keys|axes;
        if (down) keys|=bit(button); else keys&=~bit(button);
        apply(old,now);
        return down;
    }

    // Undo the radial dead zone and clamp diagonal magnitude to the unit circle.
    private static float scale(float x,float y,float dead) {
        float magnitude=(float)Math.hypot(x,y);
        if (!(magnitude>dead)) return 0;
        return (Math.min(1,magnitude)-dead)/((1-dead)*magnitude);
    }

    boolean axes(float x,float y,float rx,float ry,float hatX,float hatY,float lt,float rt,long now) {
        if (mode!=GAME && mode!=MENU) return false;
        int old=keys|axes;
        axes=0;
        if (mode==MENU) {
            if (Math.max(Math.abs(x),Math.abs(y))>.55f) {
                if (Math.abs(x)>Math.abs(y)) hatX=x; else hatY=y;
            }
        } else {
            float left=scale(x,y,.20f), right=scale(rx,ry,.18f);
            // The engine applies its own radial response. Only suppress drift here.
            padX=left>0?x:0; padY=left>0?y:0;
            padRX=right>0?rx:0; padRY=right>0?ry:0;
            lx=left*x; ly=left*y;
            this.rx=right*rx; this.ry=right*ry;
            this.lt=lt; this.rt=rt;
            if (lt>.40f) axes|=bit(Button.LT);
            if (rt>.40f) axes|=bit(Button.RT);
        }
        if (hatX<-.5f) axes|=bit(Button.LEFT);
        if (hatX>.5f) axes|=bit(Button.RIGHT);
        if (hatY<-.5f) axes|=bit(Button.UP);
        if (hatY>.5f) axes|=bit(Button.DOWN);
        apply(old,now);
        return axes!=0 || lx!=0 || ly!=0 || this.rx!=0 || this.ry!=0 || this.lt>.20f || this.rt>.20f;
    }

    private boolean hold(int key,boolean before,boolean after) {
        if (before!=after) sink.input(key,after?1:0,0);
        return after;
    }

    private void move(float x,float y) {
        w=hold('W',w,y<-.22f);
        a=hold('A',a,x<-.22f);
        s=hold('S',s,y>.22f);
        d=hold('D',d,x>.22f);
    }

    private void apply(int old,long now) {
        int held=keys|axes;
        if (mode==GAME || mode==MENU) {
            int mask=0;
            for (Button b:BUTTONS) if ((held&bit(b))!=0) mask|=b.nativeBit;
            boolean handled=sink.report(mask,padX,padY,padRX,padRY,
                    (keys&bit(Button.LT))!=0?1:lt,(keys&bit(Button.RT))!=0?1:rt);
            if (handled) {
                if (!nativePad) { changes(old,0); move(0,0); vx=vy=carryX=carryY=0; }
                nativePad=true;
                return;
            }
            if (nativePad) { nativePad=false; old=0; }
        }
        if(mode==GAME) {
            move(lx,ly);
            if (rx==0 && ry==0) carryX=carryY=0;
            if (vx==0 && vy==0) last=now;
            vx=rx*speed;
            vy=ry*speed;
        }
        if (old==held) return; // hats and triggers often generate both events
        int pressed=held&~old;
        boolean confirm=(pressed&bit(Button.A))!=0;
        boolean cancel=(pressed&(bit(Button.B)|bit(Button.START)))!=0;
        if (mode==VIDEO) {
            if (confirm || cancel) sink.skip();
        } else if (mode==MENU) {
            int dir=(held&bit(Button.UP))!=0 ? 38 : (held&bit(Button.DOWN))!=0 ? 40 :
                    (held&bit(Button.LEFT))!=0 ? 37 : (held&bit(Button.RIGHT))!=0 ? 39 : 0;
            if (confirm || cancel) {
                sink.navigate(confirm?MenuInput.ENTER:MenuInput.ESCAPE);
                nextRepeat=now+400;
            } else if (dir!=0 && dir!=direction) {
                sink.navigate(dir);
                nextRepeat=now+400;
            }
            direction=dir;
        } else if (mode==GAME) {
            changes(old,held);
            if ((pressed&bit(Button.START))!=0) sink.pause();
            if ((pressed&bit(Button.LB))!=0) sink.input(259,120,0);
            if ((pressed&bit(Button.RB))!=0) sink.input(259,-120,0);
            if (directLamp && (pressed&bit(Button.UP))!=0) sink.input(265,1,0);
        }
    }

    private void changes(int old,int held) {
        int tab=bit(Button.RIGHT)|bit(Button.SELECT);
        for (Button b:BUTTONS) {
            if (b==Button.SELECT) continue;
            int mask=b==Button.RIGHT?tab:bit(b);
            int k=b==Button.UP && !directLamp?'F':b.fallback;
            if (k!=0) hold(k,(old&mask)!=0,(held&mask)!=0);
        }
    }

    boolean ticking() { return direction!=0 || vx!=0 || vy!=0; }

    void tick(long now) {
        if (mode==MENU && direction!=0 && now>=nextRepeat) {
            sink.navigate(direction);
            nextRepeat=now+180;
        }
        if (mode!=GAME || !ticking()) return;
        long ms=Math.min(50,Math.max(0,now-last)); // avoid jumps after a long frame
        last=now;
        carryX+=vx*ms;
        carryY+=vy*ms;
        int dx=(int)carryX, dy=(int)carryY;
        if (dx!=0 || dy!=0) sink.input(256,dx,dy);
        carryX-=dx;
        carryY-=dy;
    }
}
