#ifndef HRREDUX_PORT_GAME_H
#define HRREDUX_PORT_GAME_H

#include <stddef.h>
#include <stdint.h>

#define PORT_GAME_NAME "Hard Reset Redux"
#define PORT_LOG_TAG "HRReduxRecomp"
#define PORT_LOG_FILE "hrredux-recomp.log"
#define PORT_CRASH_FILE "hrredux-recomp-crash.txt"
#define PORT_JAVA_PACKAGE "com/dimobox/hrrecomp"
#define PORT_JNI(cls, method) Java_com_dimobox_hrrecomp_##cls##_##method

#define PORT_GAME_ROOT "C:\\Games\\Hard Reset Redux"
/* The executable is stored at the root of the Steam installation. */
#define PORT_GAME_BIN "."
#define PORT_GAME_EXE "hr.Win32.exe"
#define PORT_GAME_EXE_PATH PORT_GAME_ROOT "\\" PORT_GAME_EXE
#define PORT_GAME_ARGS ""
#define PORT_GAME_STORAGE "/sdcard/HardReset"
#define PORT_STEAM_APP_ID 407810u
#define PORT_HOST_STACK_SIZE (64u << 20)
#define PORT_TURNIP_SYSMEM 0

extern const char *const port_game_pseudo_dlls[];
extern const size_t port_game_pseudo_dll_count;

typedef struct { const char *from, *to; } port_dll_alias;
extern const port_dll_alias port_game_dll_aliases[];
extern const size_t port_game_dll_alias_count;

typedef struct { const char *key, *name; uint32_t type, dword; const char *text; } port_reg_value;
extern const port_reg_value port_game_registry[];
extern const size_t port_game_registry_count;
extern const char *const port_game_registry_keys[];
extern const size_t port_game_registry_key_count;

typedef struct { const char *path, *key, *text; } port_text;
extern const port_text port_game_texts[];
extern const size_t port_game_text_count;

enum {
    PORT_STATE_UNKNOWN = -1,
    PORT_STATE_GAMEPLAY = 1, PORT_STATE_PROMPT = 2, PORT_STATE_NO_PLAYER = 4, PORT_STATE_MOVIE = 8,
    PORT_STATE_CINEMATIC = 16, PORT_STATE_MENU = 32, PORT_STATE_PAUSED = 64
};
void port_game_frame(void);
int port_game_state(void);
int port_game_hidden_file(const char *leaf);

#endif
