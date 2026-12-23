"""Writes placeholders for the parts of the game that are not ported yet.
A function that is reached prints its name and stops; data starts as zeros."""
import glob, os, re, subprocess, sys
objects = sorted(glob.glob(sys.argv[1] + '/*.o'))
objects = [o for o in objects if not o.endswith('/stubs.o')]
windows = os.environ.get('TARGET') == 'windows'
def link(*more): return subprocess.run([*os.environ.get('CC', 'clang').split(), *objects, '-o', sys.argv[1] + '/unfinished.exe' if windows else '/dev/null', *os.environ['LIBS'].split(), *more], capture_output=True, text=True, errors='replace').stderr
if not windows: said = link('-Wl,-undefined,error', '-fsanitize=address')
else:
    said = link('-Wl,--error-limit=0')      # LLVM's linker; GNU's has no limit and does not know the word
    if 'symbol: ' not in said: said = link()
missing = set(re.findall(r"undefined (?:reference to `|symbol: )([^'\n]+)", said) if windows else re.findall(r'^  "_([^"]+)", referenced from', said, re.M))
missing = sorted(missing)
calls = set()
if windows:
    called = False
    for line in subprocess.run([os.environ.get('OBJDUMP', 'objdump'), '-dr', '--no-show-raw-insn', *objects], capture_output=True, text=True).stdout.splitlines():
        if 'REL32' in line and called: calls.add(re.split(r'[-+]0x', line.split()[-1])[0])
        elif 'REL' not in line: called = re.search(r'\b(call|jmp)q?\b', line) is not None
else:
    for line in subprocess.run(['objdump', '-r', *objects], capture_output=True, text=True).stdout.splitlines():
        p = line.split()
        if len(p) == 3 and 'BRANCH26' in p[1]: calls.add(p[2].lstrip('_') if p[2].startswith('__') is False else p[2][1:])
print('''#include <stdio.h>
#include <stdlib.h>
#ifdef __x86_64__
#define FLOAT_IS_ZERO() __asm__ volatile("xorps %%xmm0, %%xmm0" ::: "xmm0")
#define FLOAT_IS_MINUS_ONE() __asm__ volatile("movl $0xbf800000, %%eax\\n\\tmovd %%eax, %%xmm0" ::: "eax", "xmm0")
#else
#define FLOAT_IS_ZERO() __asm__ volatile("movi d0, #0" ::: "d0")
#define FLOAT_IS_MINUS_ONE() __asm__ volatile("fmov s0, #-1.0" ::: "d0")
#endif
/* While an arena's script runs, a missing part is only reported, once. */
int native_missing_ok;
static long missing(const char* name, int* told, int process) {
    if (!native_missing_ok || !*told) fprintf(stderr, "not ported yet: %s\\n", name);
    if (!native_missing_ok) abort();
    *told = 1;
    /* a missing process ends itself at once; anything else answers 0 */
    if (process) FLOAT_IS_MINUS_ONE(); else FLOAT_IS_ZERO();
    return 0;
}''')
# Not needed in a fight: training mode's and Konquest's bookkeeping, a debug clock, the ladder, the Krypt's
# wagers, the attract mode's pages, and drawing set-up that our own renderer replaces. They answer 0 without a word.
quiet = re.compile('trial_|get_konquest_|get_ladder_position$|debug_get_usec_timer$|init_shadow_system$|SetupShadowPlayerPipeline$|update_camera_facing_matrix$|ck_restore_kiddy$|atm_reset_current_page$|update_fog_render_states$|set_render_state$')
for name in missing:
    if name == 'native_missing_ok': continue
    if quiet.match(name) and name in calls: print(f'long {name}(void) {{ FLOAT_IS_ZERO(); return 0; }}')
    elif name in calls or re.match(r'v?destroy_|p_|update_', name): print(f'long {name}(void) {{ static int told; return missing("{name}", &told, {int(name.startswith("p_"))}); }}')
    else: print(f'_Alignas(16) char {name}[65536];')
sys.stderr.write(f'{len(missing)} placeholders\n')
