/* This file adapts the stdcall imports of the installed hr.Win32.exe. */
#include "host.h"
#include <math.h>
#include <string.h>
#include <android/log.h>

extern int hr_audio_open(void);
extern void hr_audio_shutdown(void);
extern void hr_audio_tick(void);
extern unsigned hr_audio_event(const char*);
extern const char* hr_audio_category(unsigned);
extern int hr_audio_property(unsigned,unsigned,unsigned*);
extern void hr_audio_listener(const float*,const float*,const float*);
extern int hr_audio_start(unsigned);
extern int hr_audio_levels(unsigned,unsigned,const float*,unsigned);
extern int hr_audio_command(unsigned,int,float,const float*);
enum {OK=0,BAD_HANDLE=30,BAD_PARAM=37,NO_DRIVERS=52,UNSUPPORTED=68};
static unsigned user[128],handles[128],system_live=0,report_count=0;
static uint32_t put(uint32_t p,uint32_t value){
    if(!p||!void_vm_writable(p,4))return BAD_PARAM;
    MEM32(p)=value;return OK;
}
static uint32_t reject(uint32_t addr){
    if(addr)put(addr,0);
    return BAD_HANDLE;
}
/* The lifted game asks Event::getCategory at 008d72f8 and immediately invokes
   the first virtual member, EventCategory::getInfo(this,index**,name**).
   Return a real guest object/name, not an address in the ARM64 process. */
static uint32_t categories=0;
static void category_info(void){
    uint32_t obj=ARG(0),idx=ARG(1),name=ARG(2);
    uint32_t status=BAD_HANDLE;
    if(categories&&obj>=categories+64&&obj<categories+64+128*48){
        status=idx?put(idx,(obj-categories-64)/48):OK;
        if(name&&status==OK)status=put(name,obj+4);
    }
    g_eax=status;
    g_esp+=16;
}
static uint32_t category(unsigned id,uint32_t out){
    const char* name=hr_audio_category(id);
    if(!name)return reject(out);
    if(!categories){
        categories=void_vm_alloc(0,8192,0x3000u,0x04u);
        if(!categories)return reject(out);
        MEM32(categories)=void_thunk(category_info,"HR_EventCategory_getInfo");
    }
    uint32_t obj=categories+64+48*(id%128);
    MEM32(obj)=categories;
    memcpy(GPTR(obj+4),name,strlen(name)+1);
    return put(out,obj);
}
static const float* vector(uint32_t p){
    return p&&void_vm_readable(p,12)?(const float*)GPTR(p):NULL;
}
static float asfloat(uint32_t bits){
    float out;
    memcpy(&out,&bits,4);return out;
}
static int read_name(uint32_t p,char* out){
    if(!p)return 0;
    for(unsigned i=0;i<511;i++){
        if(!void_vm_readable(p+i,1))return 0;
        out[i]=*(const char*)GPTR(p+i);
        if(!out[i])return i!=0;
    }
    out[511]=0;return 0;
}
static uint32_t dispatch(uint32_t iat,const uint32_t* a){
    unsigned id=a[0],slot=id%128;
    int result;
    switch(iat){
    case 0xb4f488: return OK; /* no guest allocator used */
    case 0xb4f460:
        if(!id||!void_vm_writable(id,4))return BAD_PARAM;
        system_live=hr_audio_open()?0x48414556u:0;
        put(id,system_live);return system_live?OK:NO_DRIVERS;
    case 0xb4f464:return system_live?put(a[1],0x48415359u):reject(a[1]);
    case 0xb4f45c:return put(a[1],279601); /* compatibility level required at 008d857a */
    case 0xb4f48c:return put(a[1],system_live!=0);
    case 0xb4f494:
        if(a[2])put(a[2],0);
        if(a[3])put(a[3],48000);
        if(a[4])put(a[4],2);
        return system_live?OK:NO_DRIVERS;
    case 0xb4f4cc:{
        const char desc[]="Android AAudio";
        if(a[1]||a[3]<sizeof desc||!void_vm_writable(a[2],sizeof desc))return BAD_PARAM;
        memcpy(GPTR(a[2]),desc,sizeof desc);
        if(a[4]&&void_vm_writable(a[4],16))memset(GPTR(a[4]),0,16);
        return OK;
    }
    case 0xb4f490:case 0xb4f498:case 0xb4f49c:case 0xb4f4a0:
    case 0xb4f4a8:case 0xb4f4ac:case 0xb4f4b0:case 0xb4f458:
        /* Host owns device, resampler and files. Settings from Win32 are hints. */
        return system_live?OK:NO_DRIVERS;
    case 0xb4f3e0:hr_audio_shutdown();system_live=0;return OK;
    case 0xb4f3d8:hr_audio_listener(vector(a[2]),vector(a[4]),vector(a[5]));return OK;
    case 0xb4f3f0:hr_audio_tick();return OK;
    case 0xb4f3ec:return put(a[1],0);
    case 0xb4f3f4:case 0xb4f3f8:case 0xb4f454:case 0xb4f408:case 0xb4f480:
    case 0xb4f4b8:return reject(a[2]);
    case 0xb4f3e8:case 0xb4f440:case 0xb4f438:return reject(a[3]);
    case 0xb4f43c:return reject(a[1]);
    case 0xb4f444:return category(id,a[1]);
    case 0xb4f448:{
        unsigned value=0;
        if(!hr_audio_property(id,a[1],&value))return UNSUPPORTED;
        return put(a[2],value);
    }
    case 0xb4f3fc:{
        char path[512];
        if(!system_live||!read_name(a[1],path))return reject(a[3]);
        unsigned handle=hr_audio_event(path);
        if(report_count++<24||!strncmp(path,"music/",6)||!strncmp(path,"ambient/",8))
            __android_log_print(ANDROID_LOG_INFO,"HRaudio","%s %s",handle?"mapped":"unmapped",path);
        if(!handle)return reject(a[3]);
        handles[handle%128]=handle;user[handle%128]=0;
        return put(a[3],handle);
    }
    case 0xb4f3dc:case 0xb4f4b4:return put(a[1],id);
    case 0xb4f484:return put(a[1],0);
    case 0xb4f4c4:return put(a[1],hr_audio_command(id,7,0,NULL)==25);
    case 0xb4f4c8:return !a[1]&&hr_audio_command(id,7,0,NULL)==25?put(a[2],id):reject(a[2]);
    case 0xb4f478:return put(a[1],slot);
    case 0xb4f474:
        if(!a[2]||!a[3]||a[3]>8||!void_vm_readable(a[2],4*a[3]))return BAD_PARAM;
        return hr_audio_levels(id,a[1],(const float*)GPTR(a[2]),a[3])?OK:UNSUPPORTED;
    case 0xb4f4a4:case 0xb4f4c0:
        result=hr_audio_command(id,iat==0xb4f4a4?9:10,0,NULL);
        return result<0?reject(a[1]):put(a[1],result);
    case 0xb4f47c:return a[2]==1&&hr_audio_command(id,11,a[1],NULL)>=0?OK:UNSUPPORTED;
    case 0xb4f400:return handles[slot]==id?put(a[1],user[slot]):reject(a[1]);
    case 0xb4f44c:if(handles[slot]!=id)return BAD_HANDLE;user[slot]=a[1];return OK;
    case 0xb4f420:return hr_audio_start(id)?OK:BAD_HANDLE;
    case 0xb4f434:result=hr_audio_command(id,1,0,NULL);break;
    case 0xb4f424:result=hr_audio_command(id,2,asfloat(a[1]),NULL);break;
    case 0xb4f414:result=hr_audio_command(id,3,exp2f(asfloat(a[1])/(a[2]==1?12.f:1.f)),NULL);break;
    case 0xb4f42c:result=hr_audio_command(id,4,a[1]&1,NULL);break;
    case 0xb4f410:result=hr_audio_command(id,5,0,vector(a[1]));break;
    case 0xb4f418:result=hr_audio_command(id,6,asfloat(a[1]),NULL);break;
    case 0xb4f428:
        result=hr_audio_command(id,7,0,NULL);
        return result<0?reject(a[1]):put(a[1],result);
    case 0xb4f468:
        result=hr_audio_command(id,8,0,NULL);
        if(result<0||!void_vm_writable(a[1],1))return BAD_HANDLE;
        *(uint8_t*)GPTR(a[1])=(uint8_t)result;return OK;
    default:return UNSUPPORTED;
    }
    return result<0?BAD_HANDLE:OK;
}
#include "imports.inc"
