package com.dimobox.hrrecomp;

import android.app.*;
import android.os.Bundle;
import android.view.*;
import android.widget.*;

public final class TouchPreview extends Activity {
    private TouchPad pad;
    @Override protected void onCreate(Bundle bundle) {
        super.onCreate(bundle);
        getWindow().setStatusBarColor(Launcher.BG);
        getWindow().setNavigationBarColor(Launcher.BG);
        Launcher ui=new Launcher(this,()->{});
        LinearLayout root=ui.box(false);root.setBackgroundColor(Launcher.BG);
        LinearLayout top=ui.box(true);
        TextView info=ui.label("Коснись кнопки или проведи по экрану",13,Launcher.CYAN);
        info.setPadding(ui.gap,0,ui.gap,0);
        pad=new TouchPad(this,(code,x,y)->{
            if(code==256) info.setText("Обзор   "+x+" / "+y);
            else if(code==259) info.setText(x>0?"Предыдущее оружие":"Следующее оружие");
            else {
                String name="VK "+code;
                for(int i=0;i<TouchPad.CODES.length;i++) if(code==TouchPad.CODES[i]){name=TouchPad.OPTIONS[i];break;}
                info.setText(name+(x==0?"   •   отпущено":"   •   нажато"));
            }
        });
        Button toggle=ui.action("Изменить",()->{});
        toggle.setOnClickListener(v->{
            pad.reset();pad.editing=!pad.editing;pad.invalidate();
            toggle.setText(pad.editing?"Проверить":"Изменить");
            info.setText(pad.editing?"Перетащи кнопку или нажми для настройки":"Проверка управления");
        });
        top.addView(info,new LinearLayout.LayoutParams(0,-1,1));
        top.addView(toggle);
        top.addView(ui.action("Сброс",()->new AlertDialog.Builder(this).setMessage("Вернуть исходную раскладку?")
            .setPositiveButton("Сбросить",(d,w)->pad.resetLayout()).setNegativeButton("Отмена",null).show()));
        top.addView(ui.action("Готово",this::finish));
        root.addView(top);root.addView(pad,new LinearLayout.LayoutParams(-1,0,1));setContentView(root);
    }
    @Override protected void onPause() {pad.reset();super.onPause();}
}
