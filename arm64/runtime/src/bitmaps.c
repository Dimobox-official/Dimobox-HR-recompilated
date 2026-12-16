#include "host.h"
#include <stdlib.h>
#include <string.h>
uint32_t void_resource_find(uint32_t,uint32_t,uint32_t,uint32_t*);

/* Bitmap and icon records for the game's resource-backed cursor builder.
 * Win32 guest execution is serialized by the host machine lock. */
enum { FIRST=0x00550000, LIMIT=128, STOCK=0x50010 };
typedef struct { uint32_t w,h,*pixels,selected,kind,xhot,yhot; } Gdi;
static Gdi objects[LIMIT];
static Gdi *get(uint32_t id, unsigned kind) {
    unsigned i=id-FIRST;
    return i<LIMIT && objects[i].kind==kind ? objects+i : NULL;
}
static uint32_t make(uint32_t w,uint32_t h,unsigned kind) {
    if (!w || !h || w>512 || h>512) return 0;
    for(unsigned i=0;i<LIMIT;i++) if (!objects[i].kind){
        uint32_t *p=kind==2 ? NULL : calloc(w*h,sizeof(uint32_t));
        if(!p && kind!=2)return 0;
        objects[i]=(Gdi){w,h,p,STOCK,kind,0,0};
        return FIRST+i;
    }
    return 0;
}
static uint32_t drop(uint32_t id,unsigned kind) {
    Gdi *g=get(id,kind);
    if(!g)return id<FIRST || id>=FIRST+LIMIT;
    free(g->pixels);
    *g=(Gdi){0};
    return 1;
}
#define GDI "gdi32.dll"
WINAPI_EXPORT(GDI,CreateCompatibleDC,1){return make(1,1,2);}
WINAPI_EXPORT(GDI,DeleteDC,1){return drop(ARG(0),2);}
WINAPI_EXPORT(GDI,DeleteObject,1){return drop(ARG(0),1);}
WINAPI_EXPORT(GDI,SelectObject,2){
    Gdi *dc=get(ARG(0),2);
    if(!dc)return STOCK;
    uint32_t prev=dc->selected;
    if(ARG(1)==STOCK||get(ARG(1),1))dc->selected=ARG(1);
    return prev;
}
WINAPI_EXPORT(GDI,CreateCompatibleBitmap,3){return make(ARG(1),ARG(2),1);}
WINAPI_EXPORT("user32.dll",LoadBitmapA,2){
    uint32_t size=0;
    if(ARG(1)>65535)return 0;
    uint32_t data=void_resource_find(ARG(0),2,ARG(1),&size);
    if(!data || size<40 || !void_vm_readable(data,size) || MEM32(data)!=40 || MEM32(data+16))return 0;
    uint32_t w=MEM32(data+4), h=MEM32(data+8), b=MEM16(data+14);
    if(!w||!h||w>512||h>512||(b!=24 && b!=32))return 0;
    uint32_t stride=((w*b+31)/32)*4;
    if(size-40<stride*h)return 0;
    uint32_t id=make(w,h,1);
    Gdi *g=get(id,1);if(!g)return 0;
    for(unsigned y=0;y<h;y++)for(unsigned x=0;x<w;x++){
        uint32_t p=data+40+(h-1-y)*stride+x*(b/8);
        g->pixels[y*w+x]=MEM8(p+2)|(MEM8(p+1)<<8)|(MEM8(p)<<16);
    }
    void_log("[bitmap] loaded resource %u %ux%u",ARG(1),w,h);
    return id;
}
WINAPI_EXPORT(GDI,GetObjectA,3){
    Gdi *g=get(ARG(0),1);
    if(!g)return 0;
    uint32_t out=ARG(2);if(!out)return 24;
    if(ARG(1)<24||!void_vm_writable(out,24))return 0;
    uint32_t bitmap[6]={0,g->w,g->h,g->w*4,0x00200001u,0};
    memcpy(GPTR(out),bitmap,24);
    return 24;
}
static uint32_t pixel(uint32_t id,uint32_t x,uint32_t y,int write,uint32_t color){
    Gdi *dc=get(id,2),*g=dc?get(dc->selected,1):NULL;
    if(!g||x>=g->w||y>=g->h)return ~0u;
    if(write)g->pixels[y*g->w+x]=color&0xffffff;
    return g->pixels[y*g->w+x];
}
WINAPI_EXPORT(GDI,GetPixel,3){return pixel(ARG(0),ARG(1),ARG(2),0,0);}
WINAPI_EXPORT(GDI,SetPixel,4){return pixel(ARG(0),ARG(1),ARG(2),1,ARG(3));}
WINAPI_EXPORT("user32.dll",CreateIconIndirect,1){
    uint32_t p=ARG(0);
    if(!void_vm_readable(p,20))return 0;
    Gdi *color=get(MEM32(p+16),1), *mask=get(MEM32(p+12),1);
    if(!color || !mask || mask->w!=color->w || mask->h!=color->h)return 0;
    uint32_t id=make(color->w,color->h,3);Gdi *g=get(id,3);if(!g)return 0;
    g->xhot=MEM32(p+4);g->yhot=MEM32(p+8);
    for(unsigned i=0;i<g->w*g->h;i++)g->pixels[i]=color->pixels[i]|(mask->pixels[i]?0:0xff000000u);
    return id;
}
