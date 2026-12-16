package com.dimobox.hrrecomp;

import static com.dimobox.hrrecomp.Gamepad.Button.*;

public final class GamepadTest implements Gamepad.Sink {
    int keys, arrows, last, pause, skip, dx, dy, checks, mask;
    float left, right, trigger;
    boolean nativePad;
    boolean[] held=new boolean[266];
    public void input(int code,int x,int y) {
        if(code==256) { dx+=x; dy+=y; }
        else { keys++; last=code; held[code]=x!=0; }
    }
    public void navigate(int k){arrows++;last=k;}
    public void skip(){skip++;}
    public void pause(){pause++;}
    public boolean report(int m,float x,float y,float rx,float ry,float lt,float rt){
        mask=m;left=y;right=rx;trigger=rt;
        return nativePad;
    }
    void check(boolean ok){if(!ok)throw new AssertionError("gamepad "+checks);checks++;}
    void test(){
        Gamepad g=new Gamepad(this,1,true);
        check(!g.key(A,true,0));
        g.mode(Gamepad.VIDEO);
        g.key(A,true,1);g.key(A,true,2);g.key(A,false,3);
        check(skip==1&&keys==0);
        g.mode(Gamepad.MENU);
        g.key(DOWN,true,5);
        check(arrows==1&&last==40);
        g.axes(0,0,0,0,0,1,0,0,6);
        check(arrows==1);
        g.tick(405);check(arrows==2);
        g.key(DOWN,false,408);
        g.axes(0,0,0,0,0,0,0,0,410);
        check(!g.ticking());
        g.key(B,true,420);check(last==27);
        g.key(A,true,440);check(last==13);
        g.mode(Gamepad.GAME);
        check(!g.axes(.1f,.1f,.09f,-.1f,0,0,0,0,450));
        g.axes(-1,-1,1,0,0,0,0,1,500);
        check(held['W']&&held['A']&&held[257]);
        g.tick(510);g.tick(530);
        check(dx==34&&dy==0);
        int before=keys;
        g.key(RT,true,531);g.key(RT,false,532);check(keys==before);
        g.key(START,true,550);check(pause==1);
        g.reset();check(!held['W']&&!held['A']&&!held[257]&&!g.ticking());
        g.axes(0,0,0,-1,0,0,0,0,560);
        g.tick(1200);check(dy==-57);
        g.mode(Gamepad.MENU);check(!g.ticking());
        g.mode(Gamepad.GAME);nativePad=true;
        before=keys;
        g.key(A,true,1500);g.key(LB,true,1600);
        check(mask==0x1100&&keys==before);
        g.axes(0,-1,1,0,0,0,0,.75f,1700);
        check(left==-1&&right==1&&trigger==.75f&&!g.ticking());
        g.mode(Gamepad.OFF);
        check(mask==0&&left==0&&right==0&&trigger==0&&keys==before);
        g.mode(Gamepad.GAME);
        for(Gamepad.Button b:Gamepad.Button.values()) g.key(b,true,1800);
        check(mask==0xf3ff&&trigger==1&&keys==before);
        g.reset();check(mask==0&&trigger==0);
        nativePad=false;
        g.key(RIGHT,true,1900);g.key(SELECT,true,1901);g.key(RIGHT,false,1902);
        check(held[9]);
        g.key(SELECT,false,1903);check(!held[9]);
        g.key(LB,true,1904);check(last==259);
        g.key(LT,true,1905);check(held[258]);
        g.mode(Gamepad.OFF);check(!held[258]);
        g.mode(Gamepad.MENU);
        g.axes(-.75f,.6f,0,0,0,0,0,0,1910);check(last==37);
        g.reset();check(!g.ticking());
        check(Gamepad.family("auto",0x054c,"Wireless Controller")==2);
        check(Gamepad.family("auto",0x045e,"Xbox Wireless Controller")==1);
        check(Gamepad.family("auto",0,"Wireless Controller")==2);
        check(Gamepad.family("auto",0,"Xbox Wireless Controller")==1);
        check(Gamepad.family("ps4",0x045e,"Xbox")==2 && Gamepad.family("xbox",0x054c,"PS4")==1);
        check(Gamepad.axis(-2)==-32767 && Gamepad.axis(2)==32767 && Gamepad.axis(.5f)==16384);
        nativePad=true;
        g.reset(); g.axes(.75f,0,0,0,0,0,0,0,1911);check(mask==8 && !g.ticking());
        g.mode(Gamepad.GAME);g.axes(0,-.5f,.5f,0,0,0,0,0,1912);
        check(left==-.5f && right==.5f);
        System.out.println("Gamepad checks passed: "+checks);
    }
    public static void main(String[] args){new GamepadTest().test();}
}
