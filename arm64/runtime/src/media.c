/* Memory-backed media buffers/samples for the 32-bit image. Android's movie
 * playback itself stays in the launcher. No external process is started. */
#include "com.h"
#define BAD_PTR 0x80004003u
#define BAD_ARG 0x80070057u
#define NO_MEM  0x8007000eu
#define NO_IF   0x80004002u
#define UNSUPPORTED 0x80004001u
#define NO_ATTR 0xc00d36e6u
#define RANGE_ERR 0xc00d36b1u
#define BAD_INDEX 0xc00d36bfu
#define WR(p,n) ((p) && void_vm_writable((p),(n)))
#define RD(p,n) ((p) && void_vm_readable((p),(n)))
static void_com_class buffer_class_hr, sample_class_hr;
typedef struct { void_com_object base; uint32_t mem, data, cap, length, locks; } HrBuffer;
typedef struct {
    void_com_object base;
    uint32_t flags, count, has_time, has_duration;
    uint64_t time, duration;
    HrBuffer *slots[32];
} HrSample;
static const uint8_t iid_unknown[16]={0,0,0,0,0,0,0,0,0xc0,0,0,0,0,0,0,0x46};
static const uint8_t iid_buffer[16]={0x93,0xa5,0x5f,0x04,0x99,0x87,0xb8,0x42,0xbc,0x8d,0x89,0x68,0xc6,0x45,0x35,0x07};
static const uint8_t iid_sample[16]={0xf2,0x00,0x0a,0xc4,0x3a,0xb9,0x80,0x4d,0xae,0x8c,0x5a,0x1c,0x63,0x4f,0x58,0xe4};
static const uint8_t iid_attrs[16]={0x21,0xd9,0xd2,0x2c,0x47,0xc4,0xa7,0x44,0xa1,0x3c,0x4a,0xda,0xbf,0xc2,0x47,0xe3};
static void buffer_done(void_com_object *obj) {
    HrBuffer* b=(HrBuffer*)obj;
    void_gfree(b->mem);
    free(b);
}
static void clear_sample(HrSample* s) {
    while(s->count) void_com_release(&s->slots[--s->count]->base);
}
static void sample_done(void_com_object *obj) {
    clear_sample((HrSample*)obj);
    free(obj);
}
static HrBuffer* create_buffer(uint32_t cap,uint32_t mask) {
    HrBuffer* b=calloc(1,sizeof *b);
    if (!b) return NULL;
    b->mem=void_galloc(cap+mask);
    if (!b->mem) { free(b); return NULL; }
    b->data=(b->mem+mask)&~mask;
    b->cap=cap;
    b->base.destroy=buffer_done;
    void_com_wrap(&b->base,&buffer_class_hr,0);
    return b;
}
COM_METHOD(Hrm, QI, 3) {
    uint32_t iid=ARG(1),out=ARG(2);
    if (!WR(out,4) || !RD(iid,16)) return BAD_PTR;
    MEM32(out)=0;
    void_com_object* obj=void_com_host(THIS_);
    if (!void_guid_equal(iid,iid_unknown) &&
        !(obj->cls==&buffer_class_hr && void_guid_equal(iid,iid_buffer)) &&
        !(obj->cls==&sample_class_hr && (void_guid_equal(iid,iid_sample)||void_guid_equal(iid,iid_attrs)))) return NO_IF;
    void_com_addref(obj); MEM32(out)=obj->guest; return 0;
}
COM_METHOD(Hrm, Ref, 1) { return void_com_addref(void_com_host(THIS_)); }
COM_METHOD(Hrm, Drop, 1) { return void_com_release(void_com_host(THIS_)); }
#define BUFFER HrBuffer* b=void_com_host(THIS_)
#define SAMPLE HrSample* s=void_com_host(THIS_)
static uint32_t put32(uint32_t ptr,uint32_t value) {
    if(!WR(ptr,4)) return BAD_PTR;
    MEM32(ptr)=value; return 0;
}
COM_METHOD(Hrm, Lock, 4) {
    BUFFER;
    if (!WR(ARG(1),4) || (ARG(2)&&!WR(ARG(2),4)) || (ARG(3)&&!WR(ARG(3),4))) return BAD_PTR;
    ++b->locks; MEM32(ARG(1))=b->data;
    if(ARG(2)) MEM32(ARG(2))=b->cap;
    if(ARG(3)) MEM32(ARG(3))=b->length;
    return 0;
}
COM_METHOD(Hrm, Unlock, 1) { BUFFER; if(!b->locks) return 0x8000ffffu; --b->locks; return 0; }
COM_METHOD(Hrm, GetSize, 2) { BUFFER; return put32(ARG(1),b->length); }
COM_METHOD(Hrm, SetSize, 2) { BUFFER; if(ARG(1)>b->cap) return BAD_ARG; b->length=ARG(1);return 0; }
COM_METHOD(Hrm, GetCapacity, 2) { BUFFER; return put32(ARG(1),b->cap); }
static const void_fn buffer_methods[]={Hrm_QI,Hrm_Ref,Hrm_Drop,Hrm_Lock,Hrm_Unlock,Hrm_GetSize,Hrm_SetSize,Hrm_GetCapacity};
static void_com_class buffer_class_hr={"IMFMediaBuffer",8,buffer_methods,0};

WINAPI_EXPORT("mfplat.dll", MFCreateAlignedMemoryBuffer, 3) {
    uint32_t cap=ARG(0),mask=ARG(1),out=ARG(2);
    if (!WR(out,4)) return BAD_PTR;
    MEM32(out)=0;
    if (!cap || cap>(128u<<20) || mask>65535 || (mask&(mask+1))) return BAD_ARG;
    HrBuffer* b=create_buffer(cap,mask);
    if (!b) return NO_MEM;
    MEM32(out)=b->base.guest; return 0;
}

static uint32_t sample_size(const HrSample* s) {
    uint64_t total=0;
    for(uint32_t i=0;i<s->count;++i) total+=s->slots[i]->length;
    return total>UINT32_MAX?UINT32_MAX:(uint32_t)total;
}
static uint32_t copy_to(HrSample* s,HrBuffer* b) {
    if (b->cap<sample_size(s)) return RANGE_ERR;
    uint32_t off=0;
    for(uint32_t i=0;i<s->count;++i) {
        HrBuffer* src=s->slots[i];
        memmove(GPTR(b->data+off),GPTR(src->data),src->length);
        off+=src->length;
    }
    b->length=off;
    return 0;
}
static HrBuffer* buffer_arg(uint32_t ptr) {
    if (!RD(ptr,16)|| MEM32(ptr)!=buffer_class_hr.vtable || !buffer_class_hr.vtable) return NULL;
    void_com_object* obj=void_com_host(ptr);
    return obj && obj->cls==&buffer_class_hr ? (HrBuffer*)obj : NULL;
}
COM_METHOD(Hrm, ReadFlags, 2) { SAMPLE; return put32(ARG(1),s->flags); }
COM_METHOD(Hrm, WriteFlags, 2) { SAMPLE; s->flags=ARG(1);return 0; }
COM_METHOD(Hrm, ReadTime, 2) {
    SAMPLE; if(!WR(ARG(1),8))return BAD_PTR;
    if(!s->has_time)return 0xc00d36c8u;
    memcpy(GPTR(ARG(1)),&s->time,8);return 0;
}
COM_METHOD(Hrm, WriteTime, 3) { SAMPLE; s->time=ARG(1)|((uint64_t)ARG(2)<<32);s->has_time=1;return 0; }
COM_METHOD(Hrm, ReadDuration, 2) {
    SAMPLE; if(!WR(ARG(1),8))return BAD_PTR;
    if(!s->has_duration)return 0xc00d36c9u;
    memcpy(GPTR(ARG(1)),&s->duration,8);return 0;
}
COM_METHOD(Hrm, WriteDuration, 3) { SAMPLE; s->duration=ARG(1)|((uint64_t)ARG(2)<<32);s->has_duration=1;return 0; }
COM_METHOD(Hrm, Count, 2) { SAMPLE; return put32(ARG(1),s->count); }
COM_METHOD(Hrm, At, 3) {
    SAMPLE; uint32_t i=ARG(1),out=ARG(2);
    if(!WR(out,4))return BAD_PTR;
    MEM32(out)=0;
    if(i>=s->count)return BAD_INDEX;
    void_com_addref(&s->slots[i]->base); MEM32(out)=s->slots[i]->base.guest;return 0;
}
COM_METHOD(Hrm, Join, 2) {
    SAMPLE; uint32_t out=ARG(1);
    if(!WR(out,4))return BAD_PTR;
    MEM32(out)=0;
    if(!s->count)return 0x8000ffffu;
    if(s->count>1) {
        uint32_t total=sample_size(s);
        if(total>(128u<<20))return NO_MEM;
        HrBuffer* b=create_buffer(total?total:1,15);
        if(!b)return NO_MEM;
        copy_to(s,b);clear_sample(s);s->slots[s->count++]=b;
    }
    void_com_addref(&s->slots[0]->base);MEM32(out)=s->slots[0]->base.guest;return 0;
}
COM_METHOD(Hrm, Add, 2) {
    SAMPLE; HrBuffer* b=buffer_arg(ARG(1)); if(!b)return BAD_PTR;
    if(s->count==32)return NO_MEM;
    void_com_addref(&b->base);s->slots[s->count++]=b;return 0;
}
COM_METHOD(Hrm, Remove, 2) {
    SAMPLE; uint32_t i=ARG(1);
    if(i>=s->count)return BAD_INDEX;
    void_com_release(&s->slots[i]->base); --s->count;
    memmove(s->slots+i,s->slots+i+1,sizeof(s->slots[0])*(s->count-i));return 0;
}
COM_METHOD(Hrm, Clear, 1) { SAMPLE;clear_sample(s);return 0; }
COM_METHOD(Hrm, Total, 2) { SAMPLE; return put32(ARG(1),sample_size(s)); }
COM_METHOD(Hrm, Copy, 2) { SAMPLE; HrBuffer* b=buffer_arg(ARG(1));return b?copy_to(s,b):BAD_PTR; }
/* Unsupported IMFAttributes operations preserve their actual x86 stack widths.
 * Android's player handles container metadata independently. */
COM_METHOD(Hrm, Empty, 1) { return 0; }
COM_METHOD(Hrm, Zero, 2) { return put32(ARG(1),0); }
COM_METHOD(Hrm, Missing, 3) { return NO_ATTR; }
COM_METHOD(Hrm, No2, 2) { return UNSUPPORTED; }
COM_METHOD(Hrm, No3, 3) { return UNSUPPORTED; }
COM_METHOD(Hrm, No4, 4) { return UNSUPPORTED; }
COM_METHOD(Hrm, No5, 5) { return UNSUPPORTED; }
static const void_fn sample_methods[]={
    Hrm_QI,Hrm_Ref,Hrm_Drop,Hrm_Missing,Hrm_Missing,Hrm_No4,Hrm_No4,Hrm_Missing,
    Hrm_Missing,Hrm_Missing,Hrm_Missing,Hrm_Missing,Hrm_No5,Hrm_No4,Hrm_Missing,Hrm_No5,
    Hrm_No4,Hrm_No4,Hrm_No3,Hrm_No2,Hrm_Empty,Hrm_No3,Hrm_No4,Hrm_No4,Hrm_No3,
    Hrm_No3,Hrm_No4,Hrm_No3,Hrm_Empty,Hrm_Empty,Hrm_Zero,Hrm_No4,Hrm_No2,
    Hrm_ReadFlags,Hrm_WriteFlags,Hrm_ReadTime,Hrm_WriteTime,Hrm_ReadDuration,Hrm_WriteDuration,
    Hrm_Count,Hrm_At,Hrm_Join,Hrm_Add,Hrm_Remove,Hrm_Clear,Hrm_Total,Hrm_Copy
};
_Static_assert(sizeof(sample_methods)/sizeof(sample_methods[0])==47,"IMFSample vtable");
static void_com_class sample_class_hr={"IMFSample",47,sample_methods,0};
WINAPI_EXPORT("mfplat.dll", MFCreateSample, 1) {
    uint32_t out=ARG(0);
    if(!WR(out,4))return BAD_PTR;
    MEM32(out)=0;
    HrSample* s=calloc(1,sizeof *s);
    if (!s)return NO_MEM;
    s->base.destroy=sample_done;
    MEM32(out)=void_com_wrap(&s->base,&sample_class_hr,0);return 0;
}
WINAPI_EXPORT("ole32.dll", PropVariantClear, 1) {
    uint32_t v=ARG(0);
    if(!WR(v,16))return BAD_PTR;
    uint16_t t=MEM16(v);
    if(!(t&0x4000u)) {
        switch(t) {
            case 0:case 1:case 2:case 3:case 4:case 5:case 6:case 7:
            case 10:case 11:case 16:case 17:case 18:case 19:case 20:case 21:
            case 22:case 23:case 64:break;
            default:return UNSUPPORTED; // keep ownership intact on a type we cannot release
        }
    }
    memset(GPTR(v),0,16);return 0;
}
/* Do not launch arbitrary desktop programs on Android or enter a network
 * wait expecting Windows asynchronous socket notifications. */
WINAPI_EXPORT("shell32.dll", ShellExecuteA, 6) {
    void_set_last_error(50);return 31; /* SE_ERR_NOASSOC */
}
WINAPI_ORDINAL("wsock32.dll", WSAAsyncSelect, 101, 4) {
    if(!ARG(3))return 0;
    void_set_last_error(10045);return UINT32_MAX;
}
