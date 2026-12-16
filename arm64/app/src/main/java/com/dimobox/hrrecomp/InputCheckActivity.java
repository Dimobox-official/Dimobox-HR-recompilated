package com.dimobox.hrrecomp;

import android.app.Activity;
import android.os.Bundle;
import android.view.KeyEvent;
import android.view.View;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.TextView;

public final class InputCheckActivity extends Activity {
    private final PcInput input = new PcInput();
    private TextView status;
    private View capture;

    @Override protected void onCreate(Bundle state) {
        super.onCreate(state);
        LinearLayout content = new LinearLayout(this);
        content.setOrientation(LinearLayout.VERTICAL);
        int padding = Math.round(20 * getResources().getDisplayMetrics().density);
        content.setPadding(padding, padding, padding, padding);

        Button captureButton = new Button(this);
        capture = captureButton;
        capture.setFocusableInTouchMode(true);
        captureButton.setText("Захватить мышь");
        captureButton.setOnClickListener(v -> {
            v.requestFocus();
            v.requestPointerCapture();
        });
        capture.setOnCapturedPointerListener((view, event) -> {
            if (!input.onCapturedPointer(event)) {
                return false;
            }
            showState();
            return true;
        });
        content.addView(captureButton);

        Button close = new Button(this);
        close.setText("Вернуться к файлам");
        close.setOnClickListener(v -> finish());
        content.addView(close);

        status = new TextView(this);
        content.addView(status);
        setContentView(content);
        showState();
    }

    @Override public boolean dispatchKeyEvent(KeyEvent event) {
        if (event.getKeyCode() == KeyEvent.KEYCODE_ESCAPE && capture.hasPointerCapture()
                && event.getAction() == KeyEvent.ACTION_DOWN) {
            capture.releasePointerCapture();
            input.reset();
            showState();
            return true;
        }
        if (input.onKey(event)) {
            showState();
            return true;
        }
        return super.dispatchKeyEvent(event);
    }

    @Override public void onWindowFocusChanged(boolean focused) {
        super.onWindowFocusChanged(focused);
        if (!focused) {
            input.reset();
            showState();
        }
    }

    private void showState() {
        StringBuilder keys = new StringBuilder();
        for (int vk = 1; vk <= 0xFF; vk++) {
            if (input.isDown(vk)) {
                if (keys.length() != 0) keys.append(", ");
                keys.append(Integer.toHexString(vk).toUpperCase(java.util.Locale.ROOT));
            }
        }
        float[] mouse = input.consumeMouseDelta();
        status.setText("WASD, Shift, пробел, стрелки и кнопки мыши. Esc освобождает указатель.\n\n"
                + "Нажатые клавиши (Win32 VK): " + (keys.length() == 0 ? "—" : keys)
                + "\nСмещение мыши: " + mouse[0] + ", " + mouse[1]);
    }
}
