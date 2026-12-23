/* See tailnet.h. The other program says a line whenever something changes, and ends when this one does, because its input ends then. */
#include "host_data.h"
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "tailnet.h"

static SDL_Process* child;
static int state = TAILNET_NONE, door, signing_in, looked;
static char program[1024], address[16], page[512], text[1024];
static size_t length;

static void find_program(void) {
    static const char* const places[] = {"mkdnet", "mkdnet.exe", "../Helpers/mkdnet"};      /* the last one in a Mac app */
    const char* base = SDL_GetBasePath();
    if (looked++) return;
#if !defined(SDL_PLATFORM_TVOS) && !defined(SDL_PLATFORM_IOS)       /* no programs beside the game there */
    if (getenv("MKD_TAILNET") && !strcmp(getenv("MKD_TAILNET"), "none")) return;
    for (int i = 0; base && i < 3; i++) {
        snprintf(program, sizeof program, "%s%s", base, places[i]);
        if (SDL_GetPathInfo(program, 0)) { state = TAILNET_OFF; return; }
    }
#endif
    program[0] = 0;
}
int tailnet_state(void) { find_program(); return state; }
int tailnet_door(void) { return state == TAILNET_ON ? door : 0; }
int tailnet_address(char out[16]) { if (state == TAILNET_ON) memcpy(out, address, 16); return state == TAILNET_ON; }
int tailnet_is(uint32_t a) { return SDL_Swap32BE(a) >> 22 == (100 << 2 | 1); }

static void gone(int how) {
    if (child) { SDL_KillProcess(child, false); SDL_DestroyProcess(child); }
    child = 0; state = how; door = 0; length = 0; address[0] = page[0] = 0;
}
void tailnet_start(int sign_in) {
    char* own = 0; const char* folder = getenv("MKD_SAVES");        /* for tests */
    find_program();
    if (state == TAILNET_NONE) return;
    if (child) { if (!sign_in || state == TAILNET_ON) return; gone(TAILNET_OFF); }
    if (folder == 0) folder = own = SDL_GetPrefPath(0, "Mortal Kombat Deception Definitive Edition");
    if (folder == 0) return;
    const char* args[] = {program, "-dir", folder, "-name", "player", sign_in ? "-login" : 0, 0};
    SDL_PropertiesID p = SDL_CreateProperties();
    SDL_SetPointerProperty(p, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, (void*)args);
    SDL_SetNumberProperty(p, SDL_PROP_PROCESS_CREATE_STDIN_NUMBER, SDL_PROCESS_STDIO_APP);
    SDL_SetNumberProperty(p, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER, SDL_PROCESS_STDIO_APP);
    child = SDL_CreateProcessWithProperties(p);
    SDL_DestroyProperties(p); SDL_free(own);
    signing_in = sign_in; length = 0; state = child ? TAILNET_STARTING : TAILNET_FAILED;
    if (child == 0) fprintf(stderr, "Tailscale did not start: %s\n", SDL_GetError());
}
static int is(const char* line, const char* word, const char** rest) { size_t n = strlen(word); if (strncmp(line, word, n)) return 0; *rest = line + n; return 1; }
static void heard(const char* line) {
    const char* v;
    if (is(line, "port ", &v)) door = SDL_clamp(atoi(v), 0, 65535);
    else if (is(line, "ip ", &v)) { SDL_strlcpy(address, v, sizeof address); if (door) state = TAILNET_ON; }
    else if (is(line, "url https://", &v)) { SDL_strlcpy(page, line + 4, sizeof page); state = TAILNET_ASKING; if (signing_in) { signing_in = 0; tailnet_page(); } }
    else if (!strcmp(line, "off")) state = TAILNET_OFF;
    else if (is(line, "error ", &v)) { fprintf(stderr, "Tailscale: %s\n", v); state = TAILNET_FAILED; }
}
void tailnet_step(void) {
    if (child == 0) return;
    SDL_IOStream* from = SDL_GetProcessOutput(child);
    for (int guard = 0; from && guard < 8; guard++) {
        size_t n = SDL_ReadIO(from, text + length, sizeof text - 1 - length);
        if (n == 0) break;
        length += n; text[length] = 0;
        char *at = text, *end;
        while ((end = strchr(at, '\n'))) { *end = 0; if (end > at && end[-1] == '\r') end[-1] = 0; heard(at); at = end + 1; }
        length -= (size_t)(at - text); memmove(text, at, length);
        if (length == sizeof text - 1) length = 0;      /* no line of ours is that long */
    }
    if (SDL_WaitProcess(child, false, 0)) gone(state == TAILNET_FAILED ? TAILNET_FAILED : state == TAILNET_OFF ? TAILNET_OFF : TAILNET_FAILED);
}
void tailnet_page(void) { if (page[0] && !getenv("MKD_SAVES")) SDL_OpenURL(page); }     /* a test opens no browser */
void tailnet_sign_out(void) {
    if (child == 0) return;
    SDL_IOStream* to = SDL_GetProcessInput(child);
    if (to) { SDL_WriteIO(to, "logout\n", 7); SDL_FlushIO(to); }
    state = TAILNET_STARTING; door = 0; page[0] = 0;
}
void tailnet_end(void) {
    if (child == 0) return;
    SDL_IOStream* to = SDL_GetProcessInput(child);
    if (to) SDL_CloseIO(to);
    for (int i = 0; i < 20 && !SDL_WaitProcess(child, false, 0); i++) SDL_Delay(10);        /* it leaves by itself; else it is made to */
    gone(TAILNET_OFF);
}
