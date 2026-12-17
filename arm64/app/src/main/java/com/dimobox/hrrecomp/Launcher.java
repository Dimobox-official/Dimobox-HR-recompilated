package com.dimobox.hrrecomp;

import android.app.*;
import android.content.*;
import android.content.res.ColorStateList;
import android.graphics.*;
import android.graphics.drawable.GradientDrawable;
import android.view.*;
import android.widget.*;
import android.text.*;
import java.util.*;
import java.io.File;

/** Standalone game launcher. Settings are persisted before the graphics process is started. */
final class Launcher {
    static final int BG=0xff0a1018, PANEL=0xff111e2a, CYAN=0xff61e7fc, ORANGE=0xffff9a43,
            INK=0xffedf6ff, MUTED=0xff9db6c7, LINE=0xff294255;
    final Activity a;
    final SharedPreferences p;
    final int gap;
    final LinearLayout[] pages=new LinearLayout[5];
    final ScrollView scroll;
    final Runnable credits;
    TextView selected;
    Launcher(Activity activity,Runnable author) {
        a=activity;
        credits=author;
        p=a.getSharedPreferences("renderer",0);
        gap=dp(12);
        scroll=new ScrollView(a);
    }
    int dp(float v) { return Math.round(v*a.getResources().getDisplayMetrics().density); }
    LinearLayout box(boolean row) {
        LinearLayout l=new LinearLayout(a);
        l.setOrientation(row?LinearLayout.HORIZONTAL:LinearLayout.VERTICAL);
        return l;
    }
    GradientDrawable panel(int color,int stroke) {
        GradientDrawable g=new GradientDrawable();
        g.setColor(color); g.setStroke(dp(1),stroke); g.setCornerRadius(dp(2));
        return g;
    }
    TextView label(String name, int size,int color) {
        TextView t=new TextView(a);
        t.setText(name); t.setTextColor(color); t.setTextSize(size);
        t.setTypeface(Typeface.create("sans-serif-medium",Typeface.NORMAL));
        t.setPadding(0,dp(6),0,dp(6));
        return t;
    }
    void style(Button b,boolean active) {
        b.setStateListAnimator(null);
        b.setBackground(new android.graphics.drawable.RippleDrawable(ColorStateList.valueOf(0x4461e7fc),
            panel(active ? CYAN : 0xe111202e,active ? CYAN : LINE),null));
        b.setTextColor(new ColorStateList(new int[][]{{-android.R.attr.state_enabled},{}},new int[]{0xff688091,active ? BG : INK}));
        b.setAllCaps(false); b.setTextSize(14); b.setMinWidth(0); b.setMinimumWidth(0);
        b.setPadding(dp(9),dp(7),dp(9),dp(7));
        b.setMinHeight(dp(48)); b.setMinimumHeight(dp(48));
    }
    Button action(String name,Runnable call) {
        Button b=new Button(a); b.setText(name);
        b.setOnClickListener(v->call.run()); style(b,false);
        return b;
    }
    void add(LinearLayout parent,View child) {
        LinearLayout.LayoutParams lp=new LinearLayout.LayoutParams(-1,-2); lp.bottomMargin=dp(7);
        parent.addView(child,lp);
    }
    LinearLayout card(LinearLayout page,String title) {
        LinearLayout c=box(false);
        c.setBackground(panel(0xe5101b26,LINE));
        c.setPadding(gap,gap/2,gap,gap/2);
        add(c,label(title,15,CYAN)); add(page,c); return c;
    }
    static final String[] LIGHT_OPTIONS={"Исходный","Стабильный","Мягкий"};
    void chips(LinearLayout parent,String name,String key,String[] labels,String[] values,String def) {
        parent.addView(label(name,13,MUTED));
        HorizontalScrollView h=new HorizontalScrollView(a); h.setHorizontalScrollBarEnabled(false);
        LinearLayout row=box(true);
        for (int i=0;i<values.length;i++) {
            final int index=i;
            Button b=action(labels[i],()->{
                p.edit().putString(key,values[index]).apply();
                for(int j=0;j<row.getChildCount();j++) style((Button)row.getChildAt(j),index==j);
            });
            style(b,values[i].equals(p.getString(key,def)));
            LinearLayout.LayoutParams lp=new LinearLayout.LayoutParams(-2,-2); lp.rightMargin=dp(6);
            row.addView(b,lp);
        }
        h.addView(row); add(parent,h);
    }
    void toggle(LinearLayout parent,String name,String key,boolean def) {
        Switch sw=new Switch(a);
        sw.setText(name); sw.setTextColor(INK); sw.setTextSize(15); sw.setMinHeight(dp(44));
        sw.setChecked(p.getBoolean(key,def));
        sw.setOnCheckedChangeListener((v,on)->p.edit().putBoolean(key,on).apply());
        add(parent,sw);
    }
    final String[] sections={"Главное меню","Файлы","Графика","Управление","Диагностика"};
    final String[] images={"city_02_0","city_03_1","city_11_7","city_04_6"};
    int current;
    FrameLayout home;
    LinearLayout settings;
    ImageView art;
    Button scene,launch,locate;
    TextView heading,summary;
    ModMenu mods;

    void show(int i) {
        current=i;
        home.setVisibility(i==0?View.VISIBLE:View.GONE);
        settings.setVisibility(i==0?View.GONE:View.VISIBLE);
        if(i==0) {
            String height=GameRefresh.height(p), fps=Integer.toString(GameRefresh.limit(a,p));
            summary.setText("Vulkan   /   DXVK    /    "+("0".equals(height)?"Нативное":height+"p")+"    /    "+
                ("0".equals(fps)?"Без лимита":fps+" FPS"));
            ((android.view.inputmethod.InputMethodManager)a.getSystemService(Context.INPUT_METHOD_SERVICE))
                .hideSoftInputFromWindow(home.getWindowToken(),0);
        } else {
            heading.setText("0"+i+"    /    "+sections[i].toUpperCase(Locale.ROOT));
            scroll.removeAllViews(); scroll.addView(pages[i]); scroll.scrollTo(0,0);
            if(i==2) refreshDriver();
            if(i==4) refreshStatus();
        }
        View target=i==0?home:settings;
        target.setAlpha(.45f); target.animate().alpha(1).setDuration(160).start();
    }
    void ready(boolean found) {
        launch.setVisibility(found?View.VISIBLE:View.GONE);
        locate.setVisibility(found?View.GONE:View.VISIBLE);
    }
    void setArt(int n) {
        int id=a.getResources().getIdentifier(images[n],"drawable",a.getPackageName());
        art.setImageResource(id);
        scene.setText("Фон   0"+(n+1)+"  /  04    ›");
        scene.setContentDescription("Сменить фон. Иллюстрация "+(n+1)+" из 4");
        p.edit().putInt("art",n).apply();
    }
    void primary(Button b) {
        style(b,false);
        b.setBackground(new android.graphics.drawable.RippleDrawable(ColorStateList.valueOf(0x55ffffff),
            new CutPanel(true),null));
        b.setTextColor(BG); b.setTextSize(17); b.setTypeface(Typeface.DEFAULT_BOLD);
        b.setLetterSpacing(.055f); b.setAllCaps(true);
    }
    final class CutPanel extends android.graphics.drawable.Drawable {
        final boolean hot;
        final Paint paint=new Paint(Paint.ANTI_ALIAS_FLAG);
        final Path path=new Path();
        CutPanel(boolean primary){hot=primary;}
        @Override public void draw(Canvas canvas) {
            Rect r=getBounds(); float w=r.width(),h=r.height(),cut=dp(10);
            canvas.save();canvas.translate(r.left,r.top);
            path.reset();path.moveTo(0,0);path.lineTo(w,0);path.lineTo(w,h-cut);
            path.lineTo(w-cut,h);path.lineTo(0,h);path.close();
            paint.setStyle(Paint.Style.FILL);paint.setColor(hot?ORANGE:0xe60b202c);
            canvas.drawPath(path,paint);
            paint.setColor(hot?0xff542e17:CYAN);
            canvas.drawRect(0,0,dp(3),h,paint);
            if(hot) {
                for(int i=0;i<3;i++) {
                    paint.setStrokeWidth(dp(3));
                    float x=w-dp(21+i*6);
                    canvas.drawLine(x,h*.34f,x-dp(6),h*.66f,paint);
                }
            } else {
                paint.setStyle(Paint.Style.STROKE);paint.setStrokeWidth(dp(1));paint.setColor(0x88457488);
                canvas.drawPath(path,paint);
            }
            canvas.restore();
        }
        @Override public void setAlpha(int alpha){paint.setAlpha(alpha);}
        @Override public void setColorFilter(ColorFilter filter){paint.setColorFilter(filter);}
        @Override public int getOpacity(){return PixelFormat.TRANSLUCENT;}
    }
    FrameLayout.LayoutParams anchor(int w,int h,int where,int x,int y) {
        FrameLayout.LayoutParams lp=new FrameLayout.LayoutParams(w,h,where);
        lp.setMargins(x,y,x,y);return lp;
    }
    void front(FrameLayout root,Button play,View browse) {
        art=new ImageView(a); art.setScaleType(ImageView.ScaleType.CENTER_CROP);
        root.addView(art,-1,-1);
        View shade=new View(a);
        shade.setBackground(new GradientDrawable(GradientDrawable.Orientation.LEFT_RIGHT,
            new int[]{0xfa030910,0xd809121b,0x4804111a,0x0804131b}));
        root.addView(shade,-1,-1);
        home=new FrameLayout(a);
        root.addView(home,-1,-1);
        int width=a.getResources().getDisplayMetrics().widthPixels;
        int gutter=Math.max(dp(14),width/22);
        boolean narrow=width<dp(570);
        int menuWidth=narrow?-1:Math.min(dp(404),Math.max(dp(292),Math.round(width*.425f)));
        LinearLayout menu=box(false);
        ScrollView viewport=new ScrollView(a); viewport.setVerticalScrollBarEnabled(false);
        viewport.setFillViewport(true);viewport.addView(menu);
        home.addView(viewport,anchor(menuWidth,-1,Gravity.START,gutter,0));
        menu.setGravity(Gravity.CENTER_VERTICAL);
        menu.setPadding(0,dp(6),0,narrow?dp(55):dp(6));
        TextView tag=label("ANDROID    /    1.3.11 ARM64    /    ТЕСТ",11,CYAN);
        tag.setLetterSpacing(.14f);menu.addView(tag);
        LinearLayout brand=box(true);brand.setGravity(Gravity.CENTER_VERTICAL);
        ImageView mark=new ImageView(a);
        mark.setImageResource(a.getResources().getIdentifier("hr_icon","drawable",a.getPackageName()));
        brand.addView(mark,dp(56),dp(56));
        LinearLayout wordmark=box(false);
        wordmark.setPadding(dp(8),0,0,0);
        TextView title=label("HARD RESET",44,INK);
        title.setTypeface(Typeface.create("sans-serif-black",Typeface.ITALIC));
        title.setSingleLine();title.setIncludeFontPadding(false);title.setPadding(0,0,dp(4),0);
        title.setAutoSizeTextTypeUniformWithConfiguration(20,50,1,android.util.TypedValue.COMPLEX_UNIT_DIP);
        wordmark.addView(title,-1,dp(53));
        TextView redux=label("R E D U X",14,CYAN);
        redux.setLetterSpacing(.45f); redux.setPadding(dp(3),0,0,dp(3));
        wordmark.addView(redux);
        brand.addView(wordmark,new LinearLayout.LayoutParams(0,-2,1));
        add(menu,brand);
        launch=play;primary(play);add(menu,play);
        locate=action("Выбрать папку",()->browse.performClick());primary(locate);add(menu,locate);
        ready(false);
        for(int i=1;i<=3;i+=2) {
            LinearLayout row=box(true);
            for(int j=i;j<=i+1;j++) {
                final int index=j;
                Button b=action(sections[j],()->show(index));
                b.setBackground(new android.graphics.drawable.RippleDrawable(ColorStateList.valueOf(0x665ae5fa),new CutPanel(false),null));
                b.setTextSize(14);b.setLetterSpacing(.025f);
                LinearLayout.LayoutParams lp=new LinearLayout.LayoutParams(0,-2,1);
                if(j==i) lp.rightMargin=dp(7);
                row.addView(b,lp);
            }
            add(menu,row);
        }
        mods = new ModMenu(this, menu);
        summary=label("",12,MUTED);summary.setLetterSpacing(.08f); menu.addView(summary);
        Button by=action("DIMOBOX   ↗",credits);
        by.setLetterSpacing(.12f);by.setTextSize(12);by.setTextColor(CYAN);
        by.setContentDescription("Dimobox · Об авторе и проекте");
        home.addView(by,anchor(-2,-2,(narrow?Gravity.BOTTOM|Gravity.START:Gravity.TOP|Gravity.END),gutter,dp(7)));
        scene=action("",()->setArt((p.getInt("art",0)+1)%images.length));
        scene.setTextSize(13);scene.setTypeface(Typeface.MONOSPACE);
        home.addView(scene,anchor(-2,-2,Gravity.BOTTOM|Gravity.END,gutter,dp(7)));
        setArt(Math.max(0,p.getInt("art",0)%images.length));
        settings=box(false);
        settings.setBackgroundColor(0xb3040d16);
        settings.setPadding(gutter,dp(6),gutter,0);
        LinearLayout top=box(true);top.setGravity(Gravity.CENTER_VERTICAL);
        Button back=action("‹   Меню",()->show(0));
        top.addView(back,dp(100),-2);
        heading=label("",16,CYAN);heading.setLetterSpacing(.08f);heading.setPadding(gap,0,0,0);
        top.addView(heading); add(settings,top);
        settings.addView(scroll,new LinearLayout.LayoutParams(-1,0,1));
        root.addView(settings,-1,-1);
    }
    TextView report;
    void refreshStatus() {
        String active="Без модов";
        try {
            ModStore store=new ModStore(a.getFilesDir());
            String id=store.active();
            if (!id.isEmpty()) active="Мод · "+id;
            active+="   /   установлено "+store.installed().size();
        } catch(Exception e) { active="Проверьте папку модов"; }
        String info="Нет сведений о библиотеках";
        try (java.io.BufferedReader in=new java.io.BufferedReader(new java.io.InputStreamReader(
                 a.getAssets().open("arm64-build.txt"),java.nio.charset.StandardCharsets.UTF_8))) {
            StringBuilder details=new StringBuilder();String line;
            while((line=in.readLine())!=null) details.append(line).append('\n');
            info=details.toString().trim();
        } catch (java.io.IOException ignored) {}
        report.setText(info+"\n"+active+"\nЖурналы доступны после запуска.");
    }
    void refreshDriver() {
        String label = "Используется системный Vulkan.";
        try {
            File last = new File(a.getFilesDir(),"last-driver.txt");
            if (last.isFile()) label += "\nПоследний запуск · " + new String(java.nio.file.Files.readAllBytes(last.toPath()),"UTF-8");
        } catch(java.io.IOException ignored) {}
        selected.setText(label);
    }
    void graphics() {
        LinearLayout driver=card(pages[2],"01    /    ГРАФИКА");
        selected=label("",15,INK); add(driver,selected); refreshDriver();
        Switch smooth=new Switch(a);
        smooth.setText("Плавность 60 FPS"); smooth.setTextSize(16); smooth.setTextColor(INK);
        smooth.setMinHeight(dp(48)); smooth.setChecked(GameRefresh.smooth(p));
        add(driver,smooth);
        add(driver,label("Цель 60 FPS. Сцена до 540p, мягкий свет и фильтрация 2×. В автономном режиме снижается детализация текстур и дальних объектов. Выключи, чтобы вернуть свои параметры.",13,MUTED));
        toggle(driver,"Пропорции экрана устройства","fillDisplay",true);
        add(driver,label("Ширина сцены подбирается под дисплей при запуске. Выключи для режима 16∶9 с полями. Ролики сохраняют исходные пропорции.",13,MUTED));
        LinearLayout d=card(pages[2],"02    /    РУЧНЫЕ НАСТРОЙКИ");
        d.setVisibility(smooth.isChecked()?View.GONE:View.VISIBLE);
        smooth.setOnCheckedChangeListener((v,on)->{
            p.edit().putBoolean("smooth60",on).apply();
            d.setVisibility(on?View.GONE:View.VISIBLE);
        });
        chips(d,"Высота игровой сцены","height",new String[]{"Исходное","480p","540p","720p","900p","1080p"},
            new String[]{"0","480","540","720","900","1080"},"720");
        chips(d,"Профиль отрисовки","videoProfile",new String[]{"Игра","Стабильный свет","Скорость"},
            new String[]{"stock","stable","fast"},"fast");
        add(d,label("Стабильный свет отключает временное затенение, зерно и цветокоррекцию. Скорость дополнительно упрощает тени и постобработку, раньше скрывает мелкие детали вдали. Профили действуют в автономном режиме.",13,MUTED));
        chips(d,"Динамический свет","lighting",LIGHT_OPTIONS,new String[]{"0","1","2"},"2");
        add(d,label("Стабильный режим фиксирует обработку локального света при поворотах. Мягкий отключает точечные источники, прожекторы и динамические тени, добавляет рассеянный свет. На паузе можно сменить режим до выхода из игры.",13,MUTED));
        LinearLayout common=card(pages[2],"03    /    ИЗОБРАЖЕНИЕ");
        toggle(common,"Мобильные шейдеры преломления","mobileFx",true);
        chips(common,"Яркость  /  гамма","gamma",new String[]{"1.0","1.2","1.4","1.6","1.8"},
            new String[]{"100","120","140","160","180"},"160");
        chips(d,"Ограничение FPS","fps",new String[]{"Нет","30","45","60","90","120"},new String[]{"0","30","45","60","90","120"},GameRefresh.defaultLimit(a));
        add(d,label("Для 90 или 120 FPS игра запрашивает повышенную частоту экрана. Итоговый FPS зависит от сцены, нагрузки и режима дисплея.",13,MUTED));
        chips(d,"Вертикальная синхронизация","sync",new String[]{"Игра","Выкл","Вкл"},new String[]{"-1","0","1"},"-1");
        chips(common,"Счётчики DXVK","hud",new String[]{"Нет","FPS","GPU + FPS","Подробно"},
                new String[]{"","fps","devinfo,fps","devinfo,fps,frametimes,memory,drawcalls,compiler"},"fps");
        chips(d,"Анизотропная фильтрация","af",new String[]{"Игра","2×","4×","8×","16×"},new String[]{"-1","2","4","8","16"},"-1");
        chips(d,"Кадры в очереди","latency",new String[]{"Авто","1","2","3"},new String[]{"0","1","2","3"},"0");
        toggle(d,"Отключить MSAA","noaa",true);
        toggle(common,"Убрать тёмные прямоугольники в меню","menuGlassFix",true);
        add(common,label("Отключает три эффекта преломления в главном меню. Для копии скриптов нужно 29 МБ.",13,MUTED));
        add(common,action("Проверить DXVK",()->a.startActivity(new Intent(a,DxvkCheckActivity.class))));
        add(common,label("Изменения применятся при следующем запуске.",13,MUTED));
    }

    void build(TextView status,Button play,Button checkGraphics,Button checkRuntime,Button checkInput,
               Button frameReport,Button gameLog,Button probeLog,Button runtimeLog,View[] fileViews) {
        a.getWindow().setStatusBarColor(BG); a.getWindow().setNavigationBarColor(BG);
        a.getWindow().addFlags(WindowManager.LayoutParams.FLAG_FULLSCREEN);
        FrameLayout root=new FrameLayout(a);
        root.setBackgroundColor(BG);
        for(int i=1;i<pages.length;i++) pages[i]=box(false);
        front(root,play,fileViews[1]);
        LinearLayout build=card(pages[4],"01    /    HARD RESET ARM64");
        report=label("",14,INK); report.setTextIsSelectable(true); add(build,report);
        add(build,label("Экспериментальная сборка. Проверка загрузчика не подтверждает запуск уровня или стабильность.",13,ORANGE));
        LinearLayout test=card(pages[4],"02    /    ПРОВЕРКИ И ЖУРНАЛЫ");
        for (Button b:new Button[]{frameReport,checkRuntime,checkGraphics,gameLog,probeLog,runtimeLog}) {style(b,false);add(test,b);}
        add(test,label("Тест DXVK выполняется без HUD и лимита FPS. Для выхода коснись экрана.",13,MUTED));
        add(test,label("Журналы появятся после первой проверки или попытки запуска.",13,MUTED));
        add(pages[4],action("Об авторе и проекте",credits));
        LinearLayout files=card(pages[1],"01    /    ПАПКА ИГРЫ");
        status.setTextColor(MUTED); status.setTextSize(14);
        status.setMaxLines(4);
        status.setOnClickListener(v->status.setMaxLines(status.getMaxLines()==4?Integer.MAX_VALUE:4));
        status.setEllipsize(TextUtils.TruncateAt.END);
        add(files,status);
        for (View v:fileViews) {
            if (v instanceof Button) style((Button)v,false);
            else if (v instanceof TextView) ((TextView)v).setTextColor(INK);
            add(files,v);
        }
        add(files,action("К запуску",()->show(0)));
        LinearLayout args=card(pages[1],"02    /    ПАРАМЕТРЫ ЗАПУСКА");
        toggle(args,"Вступительные ролики · коснись для пропуска","intro",true);
        toggle(args,"Автономный режим · без сервисов Steam","offline",true);
        add(args,label("Параметры записываются только в папку приложения. Вступительные ролики можно пропустить касанием.",13,MUTED));
        EditText input=new EditText(a);
        input.setSingleLine(true);input.setTextColor(INK);input.setHint("Например, -nostartupmovies");
        input.setFilters(new InputFilter[]{new InputFilter.LengthFilter(256)});
        input.setText(p.getString("args",""));
        input.addTextChangedListener(new TextWatcher(){
            public void beforeTextChanged(CharSequence s,int x,int y,int z){}
            public void onTextChanged(CharSequence s,int x,int y,int z){}
            public void afterTextChanged(Editable s){ p.edit().putString("args",s.toString()).apply(); }
        });
        add(args,input);
        graphics();
        LinearLayout controls=card(pages[3],"01    /    УПРАВЛЕНИЕ");
        toggle(controls,"Сенсорные кнопки на уровне","touch",true);
        toggle(controls,"Геймпад DualShock 4 или Xbox · USB и Bluetooth","controller",true);
        toggle(controls,"Скрывать сенсорные кнопки при игре с геймпадом","hideTouchForPad",true);
        chips(controls,"Значки геймпада","controllerStyle",new String[]{"Авто","Xbox","DualShock 4"},
            new String[]{"auto","xbox","ps4"},"auto");
        chips(controls,"Чувствительность правого стика","padSens",
            new String[]{"0.5×","1×","1.5×","2×"},new String[]{"50","100","150","200"},"100");
        add(controls,label("В меню используй крестовину или левый стик. A / × выбирает, B / ○ возвращает назад. Start / Options открывает паузу. Коснись экрана, чтобы вернуть сенсорные кнопки.",14,MUTED));
        toggle(controls,"Фонарь через команду игры","padLamp",true);
        toggle(controls,"Назначать фонарь на F при запуске","lampBind",true);
        toggle(controls,"Захват физической мыши в игре","captureMouse",true);
        toggle(controls,"Тачпад в меню","menuTouchpad",false);
        add(controls,label("Коснись заставки для входа в меню. По умолчанию нажимай прямо на пункты. "
            + "Если включён тачпад, веди пальцем для перемещения курсора и коснись экрана для выбора.",14,MUTED));
        add(controls,label("Кнопка ≡ справа открывает стрелки, Enter и Esc. Нажми ×, чтобы свернуть панель.",14,MUTED));
        chips(controls,"Размер кнопок","size",new String[]{"80%","100%","120%"},new String[]{"80","100","120"},"100");
        chips(controls,"Прозрачность панели","alpha",new String[]{"20%","40%","60%"},new String[]{"80","60","40"},"80");
        chips(controls,"Чувствительность обзора","sens",new String[]{"0.5×","1×","1.5×","2×"},new String[]{"50","100","150","200"},"100");
        add(controls,label("Слева движение, справа обзор. Верхняя панель открывает консоль и выбор оружия. Назначения зависят от настроек игры.",14,MUTED));
        style(checkInput,false);add(controls,checkInput);
        add(controls,action("Настроить раскладку и кнопки",()->a.startActivity(new Intent(a,TouchPreview.class))));
        show(0); a.setContentView(root);
    }
}
