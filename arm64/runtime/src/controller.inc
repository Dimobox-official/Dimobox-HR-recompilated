/* 1.1.3.0 XInput and HUD integration. Only the guest window thread touches
 * the game's writable lookup table and borrowed UI atlas descriptors. */
static int hr_pad_request;
static int hr_pad_family;

/* Atlas glyphs are white. The shared UI stream uses B8G8R8A8_UNORM.
 * Keep the original label's fade and leave every other glyph alone. */
uint32_t hr_pad_tint(uint32_t sprite, uint32_t color) {
    static const uint32_t colors[2][4]={
        {0x74E55C,0xFF5750,0x46A7FF,0xFFD43F},
        {0x81B1FF,0xFF686B,0xFF95D0,0x51E4B7}
    };
    uint32_t offset=sprite-(0xCA45F8+32*11);
    if (!hr_pad_family || offset>3*32 || offset%32) return color;
    return (color&0xFF000000) | colors[hr_pad_family-1][offset/32];
}
static int pad_set(int,uint32_t,uint32_t,uint32_t,int,int,int,int);
int hr_gamepad_set(int style,int mask,int lt,int rt,int lx,int ly,int rx,int ry) {
    if(style < -2 || style > 2) return 0;
    int accepted=pad_set(style!=0,mask,lt,rt,lx,ly,rx,ry);
    __atomic_store_n(&hr_pad_request,style,__ATOMIC_RELEASE);
    return accepted;
}

static int hr_pad_icons(int family) {
    const uint32_t table=0xC1F868, sprites=0xCA45F8;
    static uint32_t original[27], names;
    if (!void_vm_writable(table,27*4) || !void_vm_writable(sprites,27*32)) return 0;
    if (!names) {
        for (int i=1;i<=26;i++) {
            uint32_t p=MEM32(table+4*i);
            if (!p || !void_vm_readable(p,40) || memcmp(GPTR(p),"hud_a_pad_",10)
                    || !memchr(GPTR(p),0,40)) return 0;
            original[i]=p;
        }
        names=void_galloc(2*27*48);
        if (!names) return 0;
        for (int pass=0;pass<2;pass++) for(int i=1;i<=26;i++) {
            char *dst=(char*)GPTR(names+48*(27*pass+i));
            snprintf(dst,48,"hud_a_pad_%s_%s",pass?"ps4":"x1",(const char*)GPTR(original[i]+10));
        }
    }
    int replaced=0, deferred=0;
    for(int i=1;i<=26;i++) {
        // The PS4 sheet uses the stock directions for both analog sticks.
        int stock=family==2 && ((i>=2 && i<=5) || (i>=7 && i<=10));
        uint32_t next=stock ? original[i] : names+48*(27*(family-1)+i);
        if(!stock) ++replaced;
        if(MEM32(table+4*i)==next) continue;
        uint32_t entry=sprites+32*i;
        // The game releases owned textures itself. Only invalidate borrowed entries.
        if (MEM32(entry) && MEM8(entry+28)!=1) { deferred++; continue; }
        MEM32(entry)=0;
        MEM32(table+4*i)=next;
    }
    void_log("[pad] HUD %s, %d slots, %d pending",family==2?"PS4":"Xbox",replaced,deferred);
    return 1;
}

static void hr_pad_pump(void) {
    static int applied;
    int state=__atomic_load_n(&hr_pad_request,__ATOMIC_ACQUIRE);
    if (!state && !applied) return;
    if (void_window_thread(void_window_main())!=void_thread_id()) return;
    if (hr_level_controls()<=0 || !void_vm_writable(0xCA4242,0x1b)) return;
    int target=state>0?state:-state;
    if (target && hr_pad_family!=target && hr_pad_icons(target)) hr_pad_family=target;
    if (state && (!applied || !MEM8(0xCA425C))) MEM8(0xCA425C)=1;
    if (applied!=state || (state>0 && !MEM8(0xCA4242))) {
        uint32_t enabled=state>0;
        if (MEM8(0xCA4242)!=enabled) void_call_guest(0x850C10,1,&enabled,1);
        if(applied!=state) void_log("[pad] slot %d, prompts %d, polling %d",state,MEM8(0xCA4242),MEM8(0xCA425C));
        applied=state;
    }
}
