package com.dimobox.hrrecomp;

import android.app.*;
import android.content.*;
import android.graphics.*;
import android.util.SparseArray;
import android.view.*;
import android.widget.*;
import java.util.*;

final class TouchPad extends View {
    interface Sink { void send(int code, int x, int y); }
    private final Sink sink;
    private final Activity a;
    private final SharedPreferences layout;
    private final Paint paint=new Paint(Paint.ANTI_ALIAS_FLAG);
    private final ArrayList<Key> keys=new ArrayList<>();
    private final SparseArray<Key> pressed=new SparseArray<>();
    private final float scale,alpha,sensitivity;
    private final boolean[] held=new boolean[260];
    private final boolean padLamp;
    private float unit,dx,dy,mx,my,startX,startY,grabX,grabY;
    private int moveId=-1,lookId=-1,dragId=-1;
    private float lookRemainderX, lookRemainderY;
    private Key dragging;
    private boolean moved;
    boolean editing;
    static final String[] OPTIONS;
    static final int[] CODES;
    static {
        ArrayList<String> o=new ArrayList<>(); ArrayList<Integer> c=new ArrayList<>();
        String[] sp={"Огонь","Альт.","След.","Пред.","Консоль","Пауза","Прыжок","Бег","Присесть","Ввод","Tab","Пробел"};
        int[] sc={257,258,260,261,192,27,32,16,17,13,9,32};
        for(int i=0;i<sp.length;i++){o.add(sp[i]);c.add(sc[i]);}
        for(char ch='A';ch<='Z';ch++){o.add(""+ch);c.add((int)ch);}
        for(char ch='0';ch<='9';ch++){o.add(""+ch);c.add((int)ch);}
        for(int i=1;i<=12;i++){o.add("F"+i);c.add(111+i);}
        String[] nav={"↑","↓","←","→","Insert","Delete","Home","End","PgUp","PgDn"};
        int[] navc={38,40,37,39,45,46,36,35,33,34};
        for(int i=0;i<nav.length;i++){o.add(nav[i]);c.add(navc[i]);}
        String[] mod={"Shift","Ctrl","Alt","Win","Caps","NumLk","ScrLk","Pause","PrtSc"};
        int[] modc={16,17,18,91,20,144,145,19,44};
        for(int i=0;i<mod.length;i++){o.add(mod[i]);c.add(modc[i]);}
        for(int i=0;i<=9;i++){o.add("Num"+i);c.add(96+i);}
        String[] np={"Num*","Num+","Num-","Num.","Num/"};
        int[] npc={106,107,109,110,111};
        for(int i=0;i<np.length;i++){o.add(np[i]);c.add(npc[i]);}
        String[] pu={";","=",",","-",".","/","`","[","\\","]","'"};
        int[] puc={186,187,188,189,190,191,192,219,220,221,222};
        for(int i=0;i<pu.length;i++){o.add(pu[i]);c.add(puc[i]);}
        o.add("Backspace");c.add(8);
        o.add("ABC");c.add(262);
        OPTIONS=o.toArray(new String[0]);
        CODES=new int[c.size()]; for(int i=0;i<c.size();i++) CODES[i]=c.get(i);
    }

    final class Key {
        final String id;
        final String title;
        final float homeX,homeY,base;
        final int original;
        float x,y,size,opacity;
        int code;
        boolean visible;
        Key(String id,String name,int code,float x,float y,float base) {
            this.id=id; title=name;original=code;homeX=x;homeY=y;this.base=base;reload();
        }
        void reload() {
            x=layout.getFloat(id+"x",homeX);y=layout.getFloat(id+"y",homeY);
            size=layout.getFloat(id+"s",1f);opacity=layout.getFloat(id+"a",1f);
            code=layout.getInt(id+"k",original);visible=layout.getBoolean(id+"v",true);
        }
        void save() {
            layout.edit().putFloat(id+"x",x).putFloat(id+"y",y).putFloat(id+"s",size)
                .putFloat(id+"a",opacity).putInt(id+"k",code).putBoolean(id+"v",visible).apply();
        }
        float r() { return Math.min(unit * base * scale * size,getHeight()*.235f); }
        float cx() {return clamp(x*getWidth(),r()+3,getWidth()-r()-3);}
        float cy() {return clamp(y*getHeight(),r()+3,getHeight()-r()-3);}
        String name() {
            if(code==original) return title;
            for(int i=0;i<CODES.length;i++) if(code==CODES[i]) return OPTIONS[i];
            return title;
        }
    }

    TouchPad(Activity activity,Sink target) {
        super(activity);
        a=activity;sink=target;
        layout=a.getSharedPreferences("controls_v1",0);
        SharedPreferences p=a.getSharedPreferences("renderer",0);
        padLamp=p.getBoolean("padLamp",true);
        scale=Integer.parseInt(p.getString("size","100"))/100f;
        alpha=Integer.parseInt(p.getString("alpha","80"))/100f;
        sensitivity=Integer.parseInt(p.getString("sens","100"))/100f;
        add("pad","",0,.154f,.735f,70);
        add("sprint","БЕГ",16,.10f,.42f,25);
        add("ctrl","CTRL",17,.237f,.44f,23);
        add("console","~",192,.052f,.102f,24);
        add("text","ABC",262,.324f,.104f,21);
        add("esc","II",27,.944f,.102f,22);
        add("tab","TAB",9,.145f,.104f,21);
        add("enter","↵",13,.233f,.104f,21);
        for(int i=0;i<5;i++) add("slot"+i,""+(i+1),49+i,.348f+.075f*i,.895f,20);
        add("previous","‹",261,.746f,.195f,21);
        add("next","›",260,.84f,.195f,21);
        add("fire","ЛКМ",257,.886f,.595f,38);
        add("alt","ПКМ",258,.76f,.495f,29);
        add("jump","ПРЫЖОК",32,.898f,.866f,27);
        add("use","E",69,.773f,.82f,24);
        add("reload","R",82,.93f,.34f,22);
        add("switch","Q",81,.655f,.63f,22);
        add("extra","ФОНАРЬ",70,.69f,.34f,21);
        add("melee","УДАР",86,.68f,.74f,22);
        add("grenade","ГРАНАТА",71,.575f,.80f,22);

        setFocusable(false);
        setContentDescription("Сенсорное управление");
    }
    void add(String id,String title,int code,float x,float y,float r) { keys.add(new Key(id,title,code,x,y,r)); }
    static float clamp(float v,float min,float max) {return Math.max(min,Math.min(max,v));}

    @Override protected void onDraw(Canvas c) {
        unit=Math.min(getWidth()/740f,getHeight()/360f);
        paint.setTextAlign(Paint.Align.CENTER);paint.setTypeface(Typeface.DEFAULT_BOLD);
        for (Key key:keys) {
            if (!key.visible && !editing) continue;
            float x=key.cx(), y=key.cy(), r=key.r();
            boolean hot=pressed.indexOfValue(key)>=0 || dragging==key || (key.code==0 && moveId>=0);
            int color=key.id.equals("fire")||key.id.equals("alt")?Launcher.ORANGE:Launcher.CYAN;
            int opacity=(int)(255*(key.visible ? clamp(alpha*key.opacity,editing?.48f:.05f,1) : .24f));
            Path shape=new Path();
            for(int i=0;i<8;i++) {
                double theta=Math.PI*(i+.5)/4;
                float px=x+r*(float)Math.cos(theta),py=y+r*(float)Math.sin(theta);
                if(i==0) shape.moveTo(px,py);else shape.lineTo(px,py);
            }
            shape.close();
            paint.setStyle(Paint.Style.FILL);paint.setColor(hot?color:0xff08141f);paint.setAlpha((int)(opacity*.72));
            c.drawPath(shape,paint);
            paint.setStyle(Paint.Style.STROKE);paint.setStrokeWidth(Math.max(1.5f,unit*1.35f));paint.setColor(color);paint.setAlpha(opacity);
            c.drawPath(shape,paint);
            c.drawLine(x-r*.32f,y-r*.83f,x+r*.32f,y-r*.83f,paint);
            paint.setStyle(Paint.Style.FILL);
            if(key.code==0) {
                paint.setColor(Launcher.CYAN);paint.setAlpha(opacity);
                c.drawCircle(x+mx*r*.58f,y+my*r*.58f,r*.30f,paint);
            } else {
                String text=key.visible?key.name():"×";
                paint.setTextSize(Math.min(r*.75f,unit*17f));
                if(paint.measureText(text)>r*1.55f)paint.setTextSize(paint.getTextSize()*r*1.55f/paint.measureText(text));
                paint.setColor(hot?Launcher.BG:Launcher.INK);paint.setAlpha(opacity);
                c.drawText(text,x,y-(paint.ascent()+paint.descent())/2,paint);
            }
        }
    }

    void reset() {
        for(int i=1;i<held.length;i++) if(held[i]) emit(i,false);
        pressed.clear();dragging=null;dragId=lookId=moveId=-1;mx=my=0;invalidate();
    }
    void resetLayout() {reset();layout.edit().clear().apply();for(Key k:keys) k.reload();invalidate();}
    private void emit(int code,boolean down) {
        if(code==262) { if(down) post(this::textInput); return; }
        if(code==260 || code==261) {if(down)sink.send(259,code==260?-120:120,0);return;}
        if(code<=0 || code>=held.length || held[code]==down)return;
        held[code]=down;sink.send(code,down?1:0,0);
    }
    private void update(int code) {
        boolean down=(code=='W' && my<-.32f)||(code=='S' && my>.32f)||(code=='A' && mx<-.32f)||(code=='D' && mx>.32f);
        for(int i=0;i<pressed.size();++i) if(pressed.valueAt(i).code==code)down=true;
        emit(code,down);
    }
    private void beginLook(int finger, float x, float y) {
        lookId = finger;
        dx = x;
        dy = y;
        lookRemainderX = lookRemainderY = 0;
    }

    private void moveLook(float x, float y) {
        if (getWidth() <= 0 || getHeight() <= 0) return;
        lookRemainderX += (x - dx) * sensitivity * 1280 / getWidth();
        lookRemainderY += (y - dy) * sensitivity * 720 / getHeight();
        int moveX = (int) lookRemainderX, moveY = (int) lookRemainderY;
        if (moveX != 0 || moveY != 0) sink.send(256, moveX, moveY);
        lookRemainderX -= moveX;
        lookRemainderY -= moveY;
        dx = x;
        dy = y;
    }

    private void stick(float x,float y) {
        float length=Math.max((float)Math.hypot(x,y),keys.get(0).r()*.62f);
        mx=x/length;my=y/length;
        update('W');update('S');update('A');update('D');
    }
    @Override public boolean onTouchEvent(MotionEvent event) {
        if(!event.isFromSource(InputDevice.SOURCE_TOUCHSCREEN) && !editing) return false;
        int action=event.getActionMasked(),i=event.getActionIndex(),id=event.getPointerId(i);
        float x=event.getX(i),y=event.getY(i);
        if(action==MotionEvent.ACTION_CANCEL){reset();return true;}
        if(action==MotionEvent.ACTION_DOWN || action==MotionEvent.ACTION_POINTER_DOWN) {
            Key hit=null;
            for(int j=keys.size()-1;j>=0;j--){
                Key k=keys.get(j);
                if((editing||k.visible) && Math.hypot(x-k.cx(),y-k.cy())<=k.r()){hit=k;break;}
            }
            if(editing) {
                if(hit!=null && dragId<0){dragging=hit;dragId=id;grabX=x-hit.cx();grabY=y-hit.cy();startX=x;startY=y;moved=false;}
            } else if(hit!=null && hit.code!=0) {
                if(padLamp && hit.id.equals("extra") && hit.code==70) {
                    sink.send(265,1,0);
                    android.util.Log.i("HRControls","lamp tap");
                    return true;
                }
                pressed.put(id,hit);update(hit.code);
                if (hit.code == 257 && lookId < 0) beginLook(id, x, y);
            } else if(hit!=null && moveId<0){
                moveId=id;stick(x-hit.cx(),y-hit.cy());
            } else if (lookId < 0) beginLook(id, x, y);
        } else if(action==MotionEvent.ACTION_MOVE) {
            boolean redraw=dragging!=null || moveId>=0;
            for(int j=0;j<event.getPointerCount();j++) {
                int finger=event.getPointerId(j);x=event.getX(j);y=event.getY(j);
                if(finger==dragId && dragging!=null) {
                    if(Math.hypot(x-startX,y-startY)>unit*4)moved=true;
                    if(moved){dragging.x=clamp((x-grabX)/getWidth(),0,1);dragging.y=clamp((y-grabY)/getHeight(),0,1);}
                } else if(finger==moveId) stick(x-keys.get(0).cx(),y-keys.get(0).cy());
                else if(finger==lookId) {
                    moveLook(x, y);
                }
            }
            if (!redraw) return true;
        } else if(action==MotionEvent.ACTION_UP || action==MotionEvent.ACTION_POINTER_UP) {
            if(id==dragId && dragging!=null){
                Key k=dragging;dragId=-1;dragging=null;
                if(moved)k.save();else edit(k);
            }
            if(id==moveId){moveId=-1;stick(0,0);}
            if(id==lookId) lookId=-1;
            Key k=pressed.get(id);
            if(k!=null){pressed.remove(id);if(k.code<260)update(k.code);}
        }
        postInvalidateOnAnimation();return true;
    }

    private void textInput() {
        if (a.isFinishing() || a.isDestroyed()) return;
        reset();
        EditText text=new EditText(a);
        text.setSingleLine(true);text.setHint("Текст для открытой консоли");
        text.setFilters(new android.text.InputFilter[]{new android.text.InputFilter.LengthFilter(96)});
        AlertDialog prompt=new AlertDialog.Builder(a).setTitle("Клавиатура  /  EN")
            .setView(text).setMessage("Сначала открой игровую консоль кнопкой ~. Если игра поддерживает консоль, введи текст и нажми ↵ в игре.")
            .setNegativeButton("Отмена",null).setPositiveButton("Ввести",null).create();
        prompt.setOnShowListener(d->{
            prompt.getButton(AlertDialog.BUTTON_POSITIVE).setOnClickListener(v->{
                String line=text.getText().toString();
                if(!line.matches("[a-zA-Z0-9 _=+./,:?<>-]*")) {
                    text.setError("Используй латиницу, цифры и знаки клавиатуры EN");
                    return;
                }
                prompt.dismiss();type(line,0);
            });
            text.requestFocus();
        });
        prompt.getWindow().setSoftInputMode(WindowManager.LayoutParams.SOFT_INPUT_STATE_ALWAYS_VISIBLE);
        prompt.show();
    }
    private void type(String line,int i) {
        if(i>=line.length() || !isAttachedToWindow()) return;
        char c=line.charAt(i);
        int index="-=.,/;".indexOf(c);
        boolean shift=c>='A' && c<='Z';
        if(index<0) {
            index="_+><?:".indexOf(c);
            if(index>=0) shift=true;
        }
        int vk=index>=0 ? new int[]{189,187,190,188,191,186}[index] : Character.toUpperCase(c);
        if(shift) emit(16,true);
        emit(vk,true);
        postDelayed(()->{
            emit(vk,false);
            update(16);
            if(isAttachedToWindow())postDelayed(()->type(line,i+1),22);
        },38);
    }
    private SeekBar slider(LinearLayout parent,String name,int max,int value) {
        TextView t=new TextView(a);t.setText(name);parent.addView(t);
        SeekBar s=new SeekBar(a);s.setMax(max);s.setProgress(value);parent.addView(s);return s;
    }
    void edit(Key k) {
        LinearLayout l=new LinearLayout(a);l.setOrientation(LinearLayout.VERTICAL);l.setPadding(35,12,35,12);
        Spinner choices=new Spinner(a);
        if(k.code!=0){
            choices.setAdapter(new ArrayAdapter<>(a,android.R.layout.simple_spinner_dropdown_item,OPTIONS));
            for(int j=0;j<CODES.length;j++) if(k.code==CODES[j]){choices.setSelection(j);break;}
            l.addView(choices);
        }
        SeekBar size=slider(l,"Размер",150,Math.round(k.size*100)-50);
        SeekBar opacity=slider(l,"Видимость",90,Math.round(k.opacity*100)-10);
        CheckBox show=new CheckBox(a);show.setText("Показывать в игре");show.setChecked(k.visible);l.addView(show);
        ScrollView s=new ScrollView(a);s.addView(l);
        new AlertDialog.Builder(a).setTitle(k.code==0?"Джойстик":k.name()).setView(s)
            .setPositiveButton("Применить",(d,w)->{
                k.size=(size.getProgress()+50)/100f;k.opacity=(opacity.getProgress()+10)/100f;
                k.visible=show.isChecked();if(k.code!=0)k.code=CODES[choices.getSelectedItemPosition()];
                k.save();invalidate();
            }).setNegativeButton("Отмена",null).setNeutralButton("Сбросить",(d,w)->{
                k.size=1;k.opacity=1;k.visible=true;k.x=k.homeX;k.y=k.homeY;k.code=k.original;k.save();invalidate();
            }).show();
    }
    @Override protected void onDetachedFromWindow(){reset();super.onDetachedFromWindow();}
}
