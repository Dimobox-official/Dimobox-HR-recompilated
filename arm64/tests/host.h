/* Host services for the four PC-only test entries. No game functions here. */
#pragma once
#include <stdint.h>
extern uint32_t guest_words[16384];
#define VOID_GUEST_BASE ((uintptr_t)guest_words)
#include "recomp_types.h"
recomp_func_t void_dispatch_find(uint32_t address);
uint32_t void_call_guest(uint32_t address,int argc,const uint32_t *args,int stdcall);
uint32_t void_galloc(uint32_t size);
void void_gfree(uint32_t p);
int void_vm_writable(uint32_t p,uint32_t size);
void void_log(const char *format,...);
