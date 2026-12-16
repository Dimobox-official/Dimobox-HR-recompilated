#include "host.h"
#include <strings.h>

extern uint32_t void_resource_find(uint32_t, uint32_t, uint32_t, uint32_t *);
#define VERSION_DLL "version.dll"

/* Read RT_VERSION directly out of the verified guest executable. */
static uint32_t version_resource(uint32_t path, uint32_t *size) {
    char *file = path ? void_astr_utf8(path) : NULL;
    if (!file) { void_set_last_error(87); return 0; }
    const char *leaf = file;
    for (char *p=file; *p; ++p) if (*p=='/' || *p=='\\') leaf = p+1;
    int match = strcasecmp(leaf, PORT_GAME_EXE) == 0;
    free(file);
    if (!match) { void_set_last_error(2); return 0; }
    return void_resource_find(0, 16, 1, size);
}

WINAPI_EXPORT(VERSION_DLL, GetFileVersionInfoSizeA, 2) {
    if (ARG(1)) {
        if (!void_vm_writable(ARG(1),4)) { void_set_last_error(998); return 0; }
        MEM32(ARG(1)) = 0;
    }
    uint32_t n=0;
    return version_resource(ARG(0), &n) ? n*2+8 : 0;
}

WINAPI_EXPORT(VERSION_DLL, GetFileVersionInfoA, 4) {
    uint32_t size = 0, out = ARG(3);
    uint32_t src = version_resource(ARG(0), &size);
    if (!src) return 0;
    if (ARG(2) < size*2+8) { void_set_last_error(122); return 0; }
    if (!void_vm_writable(out,size*2+8)) { void_set_last_error(998); return 0; }
    memcpy(GPTR(out),GPTR(src),size);
    memset(GPTR(out+size),0,size+8);
    return 1;
}

typedef struct {
    uint32_t key, key_units, value, units, children, end;
    int text;
} version_node;
static int version_parse(uint32_t start, uint32_t limit, version_node *node) {
    if (start>limit || limit-start<8) return 0;
    uint32_t size = MEM16(start);
    if (size<8 || size>limit-start) return 0;
    node->end = start+size;
    node->units = MEM16(start+2);
    node->text = MEM16(start+4)==1;
    node->key = start+6;
    uint32_t p=node->key;
    while (p+2<=node->end && MEM16(p)) p+=2;
    if (p+2>node->end) return 0;
    node->key_units = (p-node->key)/2;
    node->value = (p+5)&~3u;
    uint32_t bytes=node->units*(node->text ? 2 : 1);
    if (node->value>node->end || bytes>node->end-node->value) return 0;
    node->children = (node->value+bytes+3)&~3u;
    return 1;
}
static int version_match(const version_node *node, const char *key) {
    if (node->key_units!=strlen(key)) return 0;
    for (uint32_t i=0; i<node->key_units; ++i) {
        uint16_t u=MEM16(node->key+i*2);
        if (u>127 || void_ansi_lower((uint8_t)u)!=void_ansi_lower((uint8_t)key[i])) return 0;
    }
    return 1;
}
WINAPI_EXPORT(VERSION_DLL, VerQueryValueA, 4) {
    uint32_t root=ARG(0), out=ARG(2), length=ARG(3);
    if (!void_vm_writable(out,4) || !void_vm_writable(length,4) ||
        !void_vm_readable(root,6) || !ARG(1)) return 0;
    MEM32(out)=0;
    MEM32(length)=0;
    uint32_t size=MEM16(root);
    version_node node;
    if (root>UINT32_MAX-2*size-8 || !void_vm_readable(root,size) ||
        !version_parse(root,root+size,&node) || !version_match(&node,"VS_VERSION_INFO")) return 0;
    char *path=void_astr_utf8(ARG(1));
    if (!path) return 0;
    char *save=NULL;
    for (char *key=strtok_r(path,"\\",&save); key; key=strtok_r(NULL,"\\",&save)) {
        version_node sub;
        int found=0;
        for (uint32_t p=node.children; p<node.end;) {
            if (!version_parse(p,node.end,&sub)) break;
            if (version_match(&sub,key)) { node=sub; found=1; break; }
            p=(sub.end+3)&~3u;
        }
        if (!found) { free(path); void_set_last_error(1813); return 0; }
    }
    free(path);
    uint32_t address=node.value;
    if (node.text && node.units) {
        address=node.value+size;
        if (!void_vm_writable(address,node.units)) return 0;
        for (uint32_t i=0; i<node.units; ++i) {
            uint8_t c;
            void_u16_to_ansi(MEM16(node.value+i*2),&c);
            MEM8(address+i)=c;
        }
    }
    MEM32(out)=address;
    MEM32(length)=node.units;
    return 1;
}
