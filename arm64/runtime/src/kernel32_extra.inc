/* Included after the host locale implementation in the same translation unit. */
static uint32_t hr_format_w(int date)
{
    uint32_t lcid = canonical_lcid(ARG(0)), flags = ARG(1), src = ARG(2), out = ARG(4), cap = ARG(5);
    if (cap > INT32_MAX || (src && !void_vm_readable(src, 16)) || (!out && cap)) {
        void_set_last_error(87); return 0;
    }
    uint16_t st[8];
    if (src) memcpy(st, GPTR(src), sizeof st);
    else current_systemtime(st);
    if (date) {
        static const int days[] = {31,28,31,30,31,30,31,31,30,31,30,31};
        int y = st[0], m = st[1], d = st[3];
        int leap = y%4 == 0 && (y%100 != 0 || y%400 == 0);
        if (y < 1601 || m < 1 || m > 12 || d < 1 || d > days[m-1] + (m == 2 && leap)) {
            void_set_last_error(87); return 0;
        }
        static const int offset[] = {0,3,2,5,0,3,5,1,4,6,2,4};
        if (m < 3) --y;
        st[2] = (uint16_t)((y+y/4-y/100+y/400+offset[m-1]+d)%7);
    } else if (st[4] > 23 || st[5] > 59 || st[6] > 59) {
        void_set_last_error(87); return 0;
    }
    char *custom = ARG(3) ? void_wstr_utf8(ARG(3)) : NULL;
    char tmp[32], text[1024];
    const char *picture = custom ? custom : locale_value(lcid,date ? (flags & 2 ? 0x20 : 0x1f) : 0x1003,tmp);
    if (!date && !custom && flags) {
        int use24 = (flags & 8) || lcid == LCID_RU_RU;
        snprintf(tmp, sizeof tmp, "%s%s%s%s", use24 ? "HH" : "h", flags & 1 ? "" : ":mm",
                 flags & 3 ? "" : ":ss", use24 || (flags & 4) ? "" : " tt");
        picture = tmp;
    }
    if (!picture || strlen(picture) > 250) {
        free(custom); void_set_last_error(87); return 0;
    }
    format_picture(picture, st, lcid == LCID_RU_RU, text, sizeof text);
    free(custom);
    uint32_t need = void_utf8_to_gw(text, 0, 0);
    if (!cap) return need;
    if (cap < need) { void_set_last_error(122); return 0; }
    if (!void_vm_writable(out, need*2)) { void_set_last_error(998); return 0; }
    return void_utf8_to_gw(text,out,need)+1;
}
WINAPI_EXPORT(K32, GetDateFormatW, 6) { return hr_format_w(1); }
WINAPI_EXPORT(K32, GetTimeFormatW, 6) { return hr_format_w(0); }
