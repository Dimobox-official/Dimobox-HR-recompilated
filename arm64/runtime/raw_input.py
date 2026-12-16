"""Add Win32 raw input beside the host's existing event stream, preserving its locking."""
def patch_input(text):
    edits = [
        ('    if (shown) {\n        pad_pressed |=',
         '    if (!present) { pad_pressed=0; pad_left_peak=pad_right_peak=0; }\n'
         '    if (shown) {\n        pad_pressed |='),
        ('static pthread_mutex_t input_lock = PTHREAD_MUTEX_INITIALIZER;',
         'static pthread_mutex_t input_lock = PTHREAD_MUTEX_INITIALIZER;\n#include "raw_input.inc"\nstatic _Thread_local int hr_menu_pointer;'),
        ('    pend(down ? 0x0100u : 0x0101u, message_vk, lparam);',
         '    hr_enqueue(hr_keyboard(message_vk,dik,down));\n'
         '    if (!hr_reg[1].active || (hr_reg[1].flags&0x30)!=0x30)\n'
         '        pend(down ? 0x0100u : 0x0101u, message_vk, lparam);'),
        ('    mouse_dx += dx; mouse_dy += dy;\n    if (touch_dispatch)',
         '    if (dx || dy) hr_enqueue(hr_mouse(dx,dy,0,0));\n'
         '    mouse_dx += dx; mouse_dy += dy;\n    if (touch_dispatch)'),
        ('    mouse_buttons[button] = down ? 0x80 : 0;',
         '    if (!hr_menu_pointer && (unsigned)button<5) hr_enqueue(hr_mouse(0,0,1u<<(2*button+!down),0));\n'
         '    mouse_buttons[button] = down ? 0x80 : 0;'),
        ('    mouse_dz += delta;\n',
         '    hr_enqueue(hr_mouse(0,0,0x400,delta));\n    mouse_dz += delta;\n'),
        ('    int dx = cursor_x - old_x, dy = cursor_y - old_y;\n    mouse_dx += dx;',
         '    int dx = cursor_x - old_x, dy = cursor_y - old_y;\n'
         '    if (hr_menu_pointer && (dx || dy)) hr_enqueue(hr_mouse(dx,dy,0,0));\n'
         '    mouse_dx += dx;'),
        ('static void pend(uint32_t msg, uint32_t wparam, uint32_t lparam)\n{',
         'static void pend(uint32_t msg, uint32_t wparam, uint32_t lparam)\n{\n'
         '    if (!hr_menu_pointer && hr_reg[0].active && (hr_reg[0].flags&0x30)==0x30 && msg>=0x200u && msg<=0x20eu) return;'),
        ('void void_input_pump(void)\n{',
         'void void_input_pump(void)\n{\n    hr_pump_raw();'),
        ('void void_input_mouse_wheel(int delta)\n{',
         'static int hr_menu_rect[4];\n'
         'void hr_set_menu_pointer_rect(int x, int y, int width, int height)\n{\n'
         '    pthread_mutex_lock(&input_lock);\n'
         '    if (hr_menu_rect[0] != x || hr_menu_rect[1] != y || hr_menu_rect[2] != width || hr_menu_rect[3] != height) {\n'
         '        hr_menu_rect[0] = x; hr_menu_rect[1] = y; hr_menu_rect[2] = width; hr_menu_rect[3] = height;\n'
         '        void_log("[touch menu] client %d,%d %dx%d (screen %dx%d)", x, y, width, height, screen_w, screen_h);\n'
         '    }\n'
         '    pthread_mutex_unlock(&input_lock);\n}\n'
         'void hr_menu_mouse_warp(int x, int y)\n{\n'
         '    pthread_mutex_lock(&input_lock);\n'
         '    int width = hr_menu_rect[2], height = hr_menu_rect[3];\n'
         '    int px = (int)((int64_t)x * (width > 0 ? width : screen_w) / 10000) + hr_menu_rect[0];\n'
         '    int py = (int)((int64_t)y * (height > 0 ? height : screen_h) / 10000) + hr_menu_rect[1];\n'
         '    pthread_mutex_unlock(&input_lock);\n'
         '    hr_menu_pointer = 1;\n    void_input_mouse_warp(px, py);\n    hr_menu_pointer = 0;\n}\n'
         'void hr_menu_mouse_button(int down)\n{\n'
         '    hr_menu_pointer = 1;\n'
         '    void_input_mouse_button(0, down);\n'
         '    if (down) { uint32_t x, y; void_input_cursor(&x, &y); void_log("[touch menu] click at %u,%u", x, y); }\n'
         '    hr_menu_pointer = 0;\n}\n'
         'void void_input_mouse_wheel(int delta)\n{'),
    ]
    for before, after in edits:
        if text.count(before)!=1:
            raise RuntimeError(f"Upstream event source changed: {before}")
        text=text.replace(before,after)
    return text
