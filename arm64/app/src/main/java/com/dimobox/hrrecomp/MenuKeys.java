package com.dimobox.hrrecomp;

import android.content.Context;
import android.content.res.ColorStateList;
import android.graphics.drawable.GradientDrawable;
import android.graphics.drawable.RippleDrawable;
import android.util.TypedValue;
import android.view.Gravity;
import android.widget.LinearLayout;
import android.widget.RelativeLayout;
import android.widget.TextView;
import java.util.function.IntConsumer;

/** Optional keyboard navigation along the right edge, above the menu cursor. */
final class MenuKeys extends LinearLayout {
    private final TextView tab;
    private final IntConsumer send;
    private final float density;

    MenuKeys(Context context, IntConsumer send) {
        super(context);
        this.send = send;
        density = getResources().getDisplayMetrics().density;
        setOrientation(VERTICAL);
        setMotionEventSplittingEnabled(false);
        tab = button("≡", "Показать клавиши меню", 0);
        tab.setOnClickListener(v -> expand(getChildAt(1).getVisibility() == GONE));
        button("↑", "Вверх", 38);
        button("↓", "Вниз", 40);
        button("←", "Влево", 37);
        button("→", "Вправо", 39);
        button("Enter", "Выбрать", MenuInput.ENTER);
        button("Esc", "Назад", MenuInput.ESCAPE);
        expand(false);
    }

    void attach(android.view.ViewGroup parent) {
        RelativeLayout.LayoutParams lp = new RelativeLayout.LayoutParams(dp(54), LayoutParams.WRAP_CONTENT);
        lp.addRule(RelativeLayout.ALIGN_PARENT_RIGHT);
        lp.addRule(RelativeLayout.CENTER_VERTICAL);
        lp.rightMargin = dp(8);
        parent.addView(this, lp);
    }

    private int dp(int value) { return Math.round(density * value); }

    private TextView button(String title, String description, int code) {
        TextView view = new TextView(getContext());
        view.setText(title);
        view.setContentDescription(description);
        view.setTextColor(code == MenuInput.ENTER || code == 0 ? Launcher.CYAN : Launcher.INK);
        view.setGravity(Gravity.CENTER);
        view.setMaxLines(1);
        view.setPadding(dp(3), 0, dp(3), 0);
        view.setAutoSizeTextTypeUniformWithConfiguration(9, title.length() == 1 ? 24 : 15,
            1, TypedValue.COMPLEX_UNIT_DIP);
        GradientDrawable bg = new GradientDrawable();
        bg.setColor(code == 0 ? 0x9909111b : 0xe50a131e);
        bg.setStroke(dp(1), 0x9961e7fc);
        bg.setCornerRadius(dp(7));
        view.setBackground(new RippleDrawable(ColorStateList.valueOf(0x665ac9ee), bg, null));
        if (code != 0) view.setOnClickListener(v -> send.accept(code));
        LayoutParams lp = new LayoutParams(LayoutParams.MATCH_PARENT, dp(48));
        lp.topMargin = dp(2);
        addView(view, lp);
        return view;
    }

    @Override protected void onMeasure(int width, int height) {
        int room = MeasureSpec.getSize(height);
        int row = dp(48);
        if (MeasureSpec.getMode(height) != MeasureSpec.UNSPECIFIED && getChildAt(1).getVisibility() == VISIBLE)
            row = Math.max(1, Math.min(row, room / getChildCount() - dp(2)));
        for (int i = 0; i < getChildCount(); i++) getChildAt(i).getLayoutParams().height = row;
        super.onMeasure(width, height);
    }

    private void expand(boolean open) {
        tab.setText(open ? "×" : "≡");
        tab.setContentDescription(open ? "Свернуть клавиши меню" : "Показать клавиши меню");
        for (int i = 1; i < getChildCount(); i++) getChildAt(i).setVisibility(open ? VISIBLE : GONE);
    }

    void showForMenu(boolean visible) {
        if (!visible && getVisibility() == VISIBLE) expand(false);
        setVisibility(visible ? VISIBLE : INVISIBLE);
    }
}
