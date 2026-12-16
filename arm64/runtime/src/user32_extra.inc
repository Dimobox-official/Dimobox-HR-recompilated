int hr_window_client_rect(uint32_t hwnd, int rect[4])
{
    window_t *window = find_window(hwnd);
    if (!window || window->show_state == 2) window = find_window(main_window);
    if (!window || window->show_state == 2 || window->w <= 0 || window->h <= 0)
        return 0;
    rect[0] = window->x;
    rect[1] = window->y;
    rect[2] = window->w;
    rect[3] = window->h;
    return 1;
}

WINAPI_EXPORT(U32, GetWindowInfo, 2)
{
    window_t *w = find_window(ARG(0));
    uint32_t out = ARG(1);
    if (!w) { void_set_last_error(1400); return 0; }
    if (!void_vm_writable(out, 60)) { void_set_last_error(998); return 0; }
    // Hard Reset calls GetWindowInfo with an uninitialized cbSize and then
    // uses rcClient even if the call fails. Fill the validated x86 record.
    memset(GPTR(out),0,60);
    MEM32(out)=60;
    store_rect(out+4,w->x,w->y,w->x+w->w,w->y+w->h);
    store_rect(out+20,w->x,w->y,w->x+(w->show_state==2 ? 0 : w->w),w->y+(w->show_state==2 ? 0 : w->h));
    MEM32(out+36) = w->style;
    MEM32(out+40) = w->exstyle;
    MEM32(out+44) = w->hwnd == focus_window;
    MEM16(out+56) = w->cls ? w->cls->atom : 0;
    return 1;
}
WINAPI_EXPORT(U32, WindowFromPoint, 2)
{
    int32_t x = (int32_t)ARG(0), y = (int32_t)ARG(1);
    for (int i=window_count-1; i>=0; --i) {
        window_t *w = &windows[i];
        if (!w->alive || !w->visible || w->show_state == 2 || (w->style & 0x08000000u)) continue;
        if (x >= w->x && y >= w->y && x < (int64_t)w->x+w->w && y < (int64_t)w->y+w->h)
            return w->hwnd;
    }
    int width, height;
    void_input_screen_size(&width,&height);
    return x>=0 && y>=0 && x<width && y<height ? 0x00010000u : 0;
}
