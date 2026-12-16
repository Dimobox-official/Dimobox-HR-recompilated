#ifndef HR_RAW_PACKETS_H
#define HR_RAW_PACKETS_H

/* Win32 RAWINPUTHEADER, RAWMOUSE and RAWKEYBOARD use 32-bit handles here.
 * Each element is a little-endian DWORD. No host pointers enter guest memory. */
typedef struct { unsigned int words[10]; } HrPacket;
_Static_assert(sizeof(HrPacket)==40, "x86 RAWINPUT size");

static inline HrPacket hr_mouse(int dx, int dy, unsigned flags, int wheel)
{
    HrPacket p = {{0,40,1,0,0,flags | ((unsigned)wheel << 16),0,(unsigned)dx,(unsigned)dy,0}};
    return p;
}

static inline HrPacket hr_keyboard(unsigned key, unsigned scan, int down)
{
    unsigned flags = (down ? 0u : 1u) | ((scan & 128u) ? 2u : 0u);
    HrPacket p = {{1,32,2,0,(scan & 127u) | (flags<<16),key<<16,down ? 256u : 257u,0,0,0}};
    return p;
}
#endif
