"""Writes placeholders for the parts of the game that are not ported yet.
A function that is reached prints its name and stops; data starts as zeros."""
import glob, re, subprocess, sys
objects = sorted(glob.glob(sys.argv[1] + '/*.o'))
objects = [o for o in objects if not o.endswith('/stubs.o')]
link = subprocess.run(['clang', *objects, '-o', '/dev/null', *subprocess.check_output(['pkg-config', '--libs', 'sdl3'], text=True).split(), '-Wl,-undefined,error', '-fsanitize=address'], capture_output=True, text=True).stderr
missing = sorted(set(re.findall(r'^  "_([^"]+)", referenced from', link, re.M)))
calls = set()
for line in subprocess.run(['objdump', '-r', *objects], capture_output=True, text=True).stdout.splitlines():
    p = line.split()
    if len(p) == 3 and 'BRANCH26' in p[1]: calls.add(p[2].lstrip('_') if p[2].startswith('__') is False else p[2][1:])
print('''#include <stdio.h>
#include <stdlib.h>
/* While an arena's script runs, a missing part is only reported, once. */
int native_missing_ok;
static long missing(const char* name, int* told, int process) {
    if (!native_missing_ok || !*told) fprintf(stderr, "not ported yet: %s\\n", name);
    if (!native_missing_ok) abort();
    *told = 1;
    /* a missing process ends itself at once; anything else answers 0 */
    if (process) __asm__ volatile("fmov s0, #-1.0" ::: "d0"); else __asm__ volatile("movi d0, #0" ::: "d0");
    return 0;
}''')
# Not needed in a fight: training mode's and Konquest's bookkeeping, a debug clock, the ladder, the Krypt's
# wagers, the attract mode's pages, and drawing set-up that our own renderer replaces. They answer 0 without a word.
quiet = re.compile('trial_|get_konquest_|get_ladder_position$|debug_get_usec_timer$|init_shadow_system$|SetupShadowPlayerPipeline$|update_camera_facing_matrix$|ck_restore_kiddy$|atm_reset_current_page$|update_fog_render_states$|set_render_state$')
for name in missing:
    if name == 'native_missing_ok': continue
    if quiet.match(name) and name in calls: print(f'long {name}(void) {{ __asm__ volatile("movi d0, #0" ::: "d0"); return 0; }}')
    elif name in calls or re.match(r'v?destroy_|p_|update_', name): print(f'long {name}(void) {{ static int told; return missing("{name}", &told, {int(name.startswith("p_"))}); }}')
    else: print(f'_Alignas(16) char {name}[65536];')
sys.stderr.write(f'{len(missing)} placeholders\n')
