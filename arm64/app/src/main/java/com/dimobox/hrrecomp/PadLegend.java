package com.dimobox.hrrecomp;

import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Typeface;
import android.view.View;
import android.widget.RelativeLayout;

/** Adds the two menu affordances missing from the PC frontend. Gameplay hints
 * are rendered separately by the original text layout and atlas. */
final class PadLegend extends View {
    private final Paint paint=new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Typeface type=Typeface.create("sans-serif-condensed",Typeface.BOLD);
    private int family;

    PadLegend(RelativeLayout parent) {
        super(parent.getContext());
        setVisibility(GONE);
        setImportantForAccessibility(IMPORTANT_FOR_ACCESSIBILITY_NO);
        RelativeLayout.LayoutParams lp=new RelativeLayout.LayoutParams(-1,-1);
        parent.addView(this,lp);
    }
    void show(int style) {
        if(family==style) return;
        family=style;
        setVisibility(style==0?GONE:VISIBLE);
        invalidate();
    }
    @Override protected void onDraw(Canvas c) {
        if(family==0) return;
        float unit=Math.min(getWidth()/960f,getHeight()/600f);
        c.save();
        c.translate(getWidth()-unit*245,getHeight()-unit*58);
        c.scale(unit,unit);
        paint.setStyle(Paint.Style.FILL);
        paint.setColor(0xDB0A1B21);
        c.drawRoundRect(0,0,222,38,3,3,paint);
        paint.setColor(0xB360D4DC);
        c.drawRect(0,0,222,1,paint);
        paint.setTypeface(type);
        prompt(c,20,false);
        prompt(c,137,true);
        c.restore();
    }
    private void prompt(Canvas c,int center,boolean back) {
        paint.setColor(0xFF020A10);
        c.drawCircle(center,19,12,paint);
        paint.setStrokeWidth(2);
        paint.setStyle(Paint.Style.STROKE);
        if(family==2) {
            paint.setColor(back?0xFFFF686B:0xFF81B1FF);
            if(back) c.drawCircle(center,19,6.8f,paint);
            else {
                c.drawLine(center-5.5f,13.5f,center+5.5f,24.5f,paint);
                c.drawLine(center+5.5f,13.5f,center-5.5f,24.5f,paint);
            }
        } else {
            paint.setColor(back?0xFFFF5750:0xFF74E55C);
            paint.setStrokeWidth(1.3f);
            c.drawCircle(center,19,10.7f,paint);
            paint.setStyle(Paint.Style.FILL);
            paint.setTextSize(17);
            paint.setTextAlign(Paint.Align.CENTER);
            c.drawText(back?"B":"A",center,25,paint);
        }
        paint.setStyle(Paint.Style.FILL);
        paint.setTextAlign(Paint.Align.LEFT);
        paint.setTextSize(16);
        paint.setColor(0xFFE0FCFC);
        c.drawText(back?"Назад":"Выбрать",center+18,24.5f,paint);
    }
}
