/* What only Windows needs. */
#ifdef _WIN32
#define COBJMACROS
#include <windows.h>
#include <d3dcompiler.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "windows_host.h"

/* Direct3D 12 takes shaders that are compiled already, and every Windows since 8.1 has the compiler. */
void* windows_compile(const char* text, size_t size, const char* name, const char* model, size_t* made) {
    HMODULE library = LoadLibraryA("d3dcompiler_47.dll");
    pD3DCompile compile = library ? (pD3DCompile)(void*)GetProcAddress(library, "D3DCompile") : 0;
    ID3DBlob *code = 0, *said = 0;
    void* out = 0;
    if (compile == 0) { fprintf(stderr, "d3dcompiler_47.dll is missing\n"); return 0; }
    if (FAILED(compile(text, size, name, 0, 0, "main", model, D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, &said))) fprintf(stderr, "%s: %s\n", name, said ? (char*)ID3D10Blob_GetBufferPointer(said) : "not compiled");
    else {
        *made = ID3D10Blob_GetBufferSize(code); out = malloc(*made);
        if (out) memcpy(out, ID3D10Blob_GetBufferPointer(code), *made);
    }
    if (code) ID3D10Blob_Release(code);
    if (said) ID3D10Blob_Release(said);
    return out;
}

void* windows_section(const char* name, size_t* size) {
    char* base = (char*)GetModuleHandleA(0);
    const IMAGE_NT_HEADERS* h = (const IMAGE_NT_HEADERS*)(base + ((IMAGE_DOS_HEADER*)base)->e_lfanew);
    const IMAGE_SECTION_HEADER* s = IMAGE_FIRST_SECTION(h);
    for (int i = 0; i < h->FileHeader.NumberOfSections; i++) if (!strncmp((const char*)s[i].Name, name, 8)) { *size = s[i].Misc.VirtualSize & ~(size_t)7; return base + s[i].VirtualAddress; }
    *size = 0; return 0;
}

int windows_written(void* from, size_t size, void** pages, size_t* count) {
    ULONG_PTR n = *count; DWORD grain;
    if (GetWriteWatch(WRITE_WATCH_FLAG_RESET, from, size, pages, &n, &grain) || grain != 4096) return 0;
    *count = n; return 1;
}

/* Says where the program stopped: addresses for addr2line, the last calls first. */
static LONG WINAPI stopped(EXCEPTION_POINTERS* e) {
    const CONTEXT* c = e->ContextRecord;
    const DWORD64 *at = (const DWORD64*)c->Rsp, *end = (const DWORD64*)((NT_TIB*)NtCurrentTeb())->StackBase;
    fprintf(stderr, "stopped by %08lx at %llx (address %llx), called from", e->ExceptionRecord->ExceptionCode, c->Rip, e->ExceptionRecord->NumberParameters > 1 ? (unsigned long long)e->ExceptionRecord->ExceptionInformation[1] : 0ull);
    size_t length;
    const DWORD64 code = (DWORD64)windows_section(".text", &length);
    for (int n = 0; at < end && n < 24; at++) if (*at > code && *at < code + length) { fprintf(stderr, " %llx", *at); n++; }
    fprintf(stderr, "\n"); fflush(stderr);
    return EXCEPTION_EXECUTE_HANDLER;
}
__attribute__((constructor)) static void watch(void) {
    SetUnhandledExceptionFilter(stopped);
    /* there is no console window; started from one, the messages go there, and otherwise to a file next to the game */
    if (_fileno(stderr) < 0 || GetStdHandle(STD_ERROR_HANDLE) == 0) {
        const char* to = AttachConsole(ATTACH_PARENT_PROCESS) ? "CONOUT$" : "log.txt";
        freopen(to, "w", stderr); freopen(to, "a", stdout); setvbuf(stderr, 0, _IONBF, 0);
    }
}

void* memmem(const void* in, size_t size, const void* what, size_t length) {
    for (const char *p = in, *end = p + size; (size_t)(end - p) >= length && (p = memchr(p, *(const char*)what, end - p - length + 1)); p++) if (memcmp(p, what, length) == 0) return (void*)p;
    return 0;
}

/* setjmp and longjmp without looking at the calls in between. */
__asm__(".text\n.p2align 4\n.globl native_setjmp\nnative_setjmp:\n"
        "movq (%rsp), %rax\nmovq %rax, (%rcx)\nleaq 8(%rsp), %rax\nmovq %rax, 8(%rcx)\n"
        "movq %rbx, 16(%rcx)\nmovq %rbp, 24(%rcx)\nmovq %rdi, 32(%rcx)\nmovq %rsi, 40(%rcx)\n"
        "movq %r12, 48(%rcx)\nmovq %r13, 56(%rcx)\nmovq %r14, 64(%rcx)\nmovq %r15, 72(%rcx)\n"
        "movups %xmm6, 80(%rcx)\nmovups %xmm7, 96(%rcx)\nmovups %xmm8, 112(%rcx)\nmovups %xmm9, 128(%rcx)\nmovups %xmm10, 144(%rcx)\n"
        "movups %xmm11, 160(%rcx)\nmovups %xmm12, 176(%rcx)\nmovups %xmm13, 192(%rcx)\nmovups %xmm14, 208(%rcx)\nmovups %xmm15, 224(%rcx)\n"
        "xorl %eax, %eax\nret\n"
        ".p2align 4\n.globl native_longjmp\nnative_longjmp:\n"
        "movq 16(%rcx), %rbx\nmovq 24(%rcx), %rbp\nmovq 32(%rcx), %rdi\nmovq 40(%rcx), %rsi\n"
        "movq 48(%rcx), %r12\nmovq 56(%rcx), %r13\nmovq 64(%rcx), %r14\nmovq 72(%rcx), %r15\n"
        "movups 80(%rcx), %xmm6\nmovups 96(%rcx), %xmm7\nmovups 112(%rcx), %xmm8\nmovups 128(%rcx), %xmm9\nmovups 144(%rcx), %xmm10\n"
        "movups 160(%rcx), %xmm11\nmovups 176(%rcx), %xmm12\nmovups 192(%rcx), %xmm13\nmovups 208(%rcx), %xmm14\nmovups 224(%rcx), %xmm15\n"
        "movl %edx, %eax\nmovq 8(%rcx), %rsp\njmpq *(%rcx)\n");
#endif
