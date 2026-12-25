#!/usr/bin/env python3
"""Gets everything the build needs that this repository does not contain.

    ./setup.py --gamecube GAME [--ps2 GAME] [--deadly-alliance GAME] [--armageddon GAME]

The GameCube disc is enough to play. With the PS2 disc too, models, pictures, sounds and scripts come from that one,
and only Goro and Shao Kahn, who are not on it, from the GameCube's. The PS2 disc of Mortal Kombat: Deadly Alliance adds
its Test Your Might and Test Your Sight to the main menu, fifteen stages to the arena choice, and twelve outfits for six fighters.
The PS2 disc of Mortal Kombat: Armageddon adds Motor Kombat, its kart racing.
GAME is your own copy of the USA disc: a disc image (.iso, .gcm, .ciso, .rvz for the GameCube, .iso for the PS2), an
archive (.7z, .zip) with one inside, or a folder with the disc's files already taken out. Nothing is changed in any of them.

It fetches the decompiled source at fixed versions, applies patches/, and reads the rest from your discs into
game/, geninclude/ and data/. Git ignores those three folders: they hold parts of the game and must not be published."""
import argparse, hashlib, os, re, shutil, subprocess, sys, tempfile

WINDOWS = sys.platform == 'win32'
EXE = '.exe' if WINDOWS else ''
ROOT = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(ROOT, 'tools'))
import discs
DTK = os.path.join(ROOT, 'game/build/tools/dtk' + EXE)
SOURCES = [   # folder, address, version
    ('game', 'https://github.com/ShulkMaster/mk-deception.git', 'c35b04f'),
    ('game/extern/gameware', 'https://github.com/ShulkMaster/gameware.git', '3bf7a4b82719b139d93ee88b69859c6a95ac2f2b'),
    ('game/extern/sdk', 'https://github.com/PrimeDecomp/sdk.git', '47b4f664402c8fce520bacbc60d49ce682317307')]
PS2_FILES = '''ashrah ashrah_alt attract baraka baraka_alt beetlelair bio_text bios boraicho boraicho_alt cassius
    cassius_alt courtyard dairou dairou_alt darkprison deadpool dka dragonking dragonmountain endings ermac
    ermac_alt fallingcliff fatalityanims fortress freak galleryart gameart hellsfoundry hotaru hotaru_alt jade
    jade_alt kabal kabal_alt kamidogu_earth kangtomb katakombs kenshi kenshi_alt kira kira_alt kobra kobra_alt kon_chaosrealm_1
    kon_earthrealm_0 kon_earthrealm_1 kon_earthrealm_2 kon_edenia_1 kon_netherrealm_1 kon_nexus_1 kon_nexus_1_fight kon_orderrealm_1
    kon_outworld_1 kon_unique_npcs konquest_common konquest_pui_award_tgas kq_cr1_fight kq_ed1_fight kq_er1_fight kq_er2_fight kq_nexus_nis
    kq_nr1_fight kq_nx1_fight kq_or1_fight kq_ow1_fight krypt krypt_art kuatanpalace ladder
    limei limei_alt liukang liukang_alt liukang_ghost livingforest loading_images lostwarriors lower_mines mileena mileena_alt
    misc_anims_list mk_chess mkchess_ingame_art mkda_blaze mkda_cage mkda_drahmin mkda_frost mkda_jax mkda_jax_alt mkda_kano mkda_kitana
    mkda_kunglao mkda_kunglao_alt mkda_mokap mkda_nitara mkda_quanchi mkda_rayden mkda_shang mkda_sonya msel_art netherbelly nexus_arena nightwolf nightwolf_alt noob noob_alt noobsmoke
    noobsmoke_alt permanent_strings pfx_debug portal pselect puzzlefighter pz_ladder raiden raiden_alt reddragon scorpion scorpion_alt
    screen_engine shujinko shujinko_13 shujinko_alt sindel sindel_alt skab skab_alt skytemple slaughterhouse smoke smoke_alt
    subzero subzero_alt tanya tanya_alt thepit yinyang'''.split()
PS2_SOUNDS = '''announcr announcr_names bg_beetle_lair bg_dark_prison bg_dark_prison_vo bg_dking_temple bg_dragon_mountain
    bg_hell_foundry bg_kollapsing_kliffs bg_kuatan_palace bg_liukang_tomb bg_lost_warriors bg_lower_mines
    bg_nether_belly bg_nexus bg_qc_fortress bg_red_dragon bg_sky_temple bg_slaughterhouse bg_yinyang c_ashrah
    c_baraka c_boraicho c_dairu c_darrius c_dragon_king c_ermac c_havik c_hutaro c_jade c_jax c_kabal c_kenshi
    c_kira c_kobra c_limai c_liukang c_mileena c_nightwolf c_raiden c_scorpion c_shujinko c_sindel c_smoke_noob
    c_subzero c_tanya chess chess_bg_courtyard chess_bg_deadpool chess_bg_living_forest chess_bg_portal
    chess_bg_the_pit chess_music chess_trans crypt fighter_ashrah fighter_baraka fighter_brc fighter_dairu
    fighter_dking fighter_ermac fighter_hotaru fighter_jade fighter_jkelly fighter_kabal fighter_kenshi
    fighter_kira fighter_kobra fighter_limei fighter_lk fighter_mlna fighter_nwolf fighter_raiden fighter_scorp
    fighter_sebek fighter_shuj fighter_shuj_k fighter_sindel fighter_smnoob fighter_sz fighter_tanya fightfx1
    fs_concrete fs_dirt fs_marble fs_wood konq_ed1_map konq_ed1_map_vo konq_ed1_mission konq_er1_map
    konq_er1_map_vo konq_er1_mission konq_er1_mission_vo konq_er2_map konq_er2_map_vo konq_er2_mission
    konq_kr1_map konq_kr1_map_vo konq_kr1_mission konq_map_general konq_mission_general konq_nis_intro
    konq_nr1_map konq_nr1_map_vo konq_nr1_mission konq_nx1_map konq_nx1_map_vo konq_nx1_mission konq_or1_map
    konq_or1_map_vo konq_or1_mission konq_ow1_map konq_ow1_map_vo konq_ow1_mission music_boss_fight music_endings
    music_fatality music_one_player_path music_tune_1 music_tune_10 music_tune_11 music_tune_12 music_tune_2
    music_tune_3 music_tune_4 music_tune_5 music_tune_6 music_tune_7 music_tune_8 music_tune_9
    music_tune_courtyard music_tune_deadpool music_tune_forest music_tune_pit music_tune_portal
    music_tune_yin_yang permanent pf_fat_crusher pf_fat_fire pf_fat_grinder pf_fat_lightning pf_fat_snake
    pf_fat_stomper pf_fat_weight pf_fightfx1 pf_jax pf_scorpion pf_super_arrange pf_super_breaker_buster
    pf_super_doublebomb pf_super_drill pf_super_edger pf_super_freeze pf_super_inviso pf_super_jumble
    pf_super_kollapse pf_super_levitate pf_super_stack pf_super_storm puzzle shell shell_jukebox
    shell_music'''.split()

MOVIES = 'ARCADE CHESS KONQUEST PUZZLE LOGOW TITLEW QUADW OPENINGW'.split()      # those of the menus, and the wide ones of the title loop
GAMECUBE_MOVIES = 'ARCADE.SFD CHESS.SFD KONQUEST.SFD PUZZLE.SFD LOGON.sfd titlen.sfd quadn.sfd openingn.sfd'.split()        # only narrow ones there

GAMECUBE_FILES = [f for f in PS2_FILES if f != 'permanent_strings'] + ['goro', 'goro_alt', 'shaokahn', 'shaokahn_alt']
GAMECUBE_SOUNDS = [f for f in PS2_SOUNDS if not re.fullmatch(r'music_tune_.*|music_boss_fight|konq_..\d_mission|announcr_names|fighter_(hotaru|jade|raiden)', f)] + [
    'c_goro', 'c_shao_kahn', 'fighter_goro', 'fighter_sk']

# The videos in the Krypt's koffins, which the Kontent pages play. Both discs have them under the same names.
KRYPT_MOVIES = '''V_MK4FLY V_MKDASK V_MKDATV V_MKDRSB V_MKDTPC V_MKDTRE V_MKDTRL V_MKDTRS V_MKD_OA V_MKMOUT V_MKMPRO V_MKMSZD
    V_MKMTMP V_QCSKLW V_QCVCST V_RAIDLT VP_CHOU VP_CHOY VP_GOJ VP_HUA VP_MIA VP_MNK VP_MOI VP_SIL VP_VAL VP_ZHA'''.split()
CARD_MOVIES = 'VTC_BARA VTC_GORO VTC_JAX VTC_KITA VTC_RAID VTC_SCOR VTC_SHUJ VTC_SIND VTC_SONY VTC_SUBZ'.split()

BOSS_FILES = '''goro goro_alt shaokahn shaokahn_alt mk_chess misc_anims_list fatalityanims pselect screen_engine dairou dairou_alt kenshi
    kenshi_alt subzero subzero_alt msel_art'''.split()        # all that tools/bosses.py looks into
BOSS_SOUNDS = 'c_goro c_shao_kahn fighter_goro fighter_sk announcr'.split()

def say(text): print('==', text, flush=True)
def stop(text): sys.exit('setup: ' + text)
def run(*command, cwd=ROOT, **more): return subprocess.run([str(c) for c in command], cwd=cwd, check=True, **more)
def path(*parts): return os.path.join(ROOT, *parts)

def needs(kind):
    """What the port reads from a game: the files on the disc, and those inside its MKDA.PAK."""
    if kind == 'gamecube':
        return ['sys/main.dol'] + [f'files/art/{f}.ssf' for f in GAMECUBE_FILES] + [f'files/sndsgc/{f}.{end}' for f in GAMECUBE_SOUNDS for end in ('msg', 'mbg')] + [
            'files/moviegc/' + f for f in GAMECUBE_MOVIES + [f'KRYPT/{n}.sfd' for n in KRYPT_MOVIES] + [n + '.sfd' for n in CARD_MOVIES]], []
    banks = ['SNDSPS2/MSLASSET.MS2', 'SNDSPS2/MSLASSET.MS4']
    if kind == 'ps2': return banks + [f'MOVIEPS2/{n}.SFD' for n in MOVIES + [f'KRYPT/{n}' for n in KRYPT_MOVIES] + CARD_MOVIES], [f + '.ssf' for f in PS2_FILES]
    if kind == 'deadly-alliance':
        import deadly_alliance
        return banks[:1], ['tymight.ssf', 'tysight.ssf', 'gameart.ssf'] + [stage['from'] for stage in deadly_alliance.STAGES]
    return banks, ['kart.ssf', 'screen_engine.ssf'] + [f'kart_track_{t}.ssf' for t in ('volcano', 'desert', 'jungle', 'linkuei', 'motortown')]

def check_tools():
    if WINDOWS:
        if os.environ.get('MSYSTEM') != 'CLANG64': stop('run this in the "MSYS2 CLANG64" window (see README.md)')
    elif sys.platform != 'darwin' or os.uname().machine != 'arm64': stop('only Windows and Macs with Apple silicon work so far (see docs/DECISIONS.md)')
    missing = [t for t in ('git', 'clang', 'pkg-config', 'bsdtar', 'zsh') if not shutil.which(t)]
    if missing: stop('missing: ' + ', '.join(missing) + ' (see README.md)')
    if subprocess.run(['pkg-config', '--exists', 'sdl3']).returncode: stop('SDL 3 is missing (see README.md)')

def disc_image(file, folder):
    """The disc image or folder itself, taken out of an archive first when there is one."""
    file = os.path.abspath(os.path.expanduser(file)); endings = discs.IMAGES
    if os.path.isdir(file) or file.lower().endswith(endings): return file
    if not os.path.isfile(file): stop('no such file: ' + file)
    listed = subprocess.run(['bsdtar', '-tf', file], capture_output=True, text=True)
    inside = [n for n in listed.stdout.splitlines() if n.lower().endswith(endings)]
    if listed.returncode or len(inside) != 1: stop(f'expected one disc image ({", ".join(endings)}) in {file}')
    say('unpacking ' + os.path.basename(file))
    image = os.path.join(folder, 'disc' + os.path.splitext(inside[0])[1].lower())
    with open(image, 'wb') as out: run('bsdtar', '-xOf', file, inside[0], stdout=out)
    return image

def game(wanted, file, folder):
    """The player's game, if it is the wanted one and has all that the port reads."""
    kind, disc = discs.open_game(disc_image(file, folder), DTK)
    if kind != wanted: stop(f'{disc.name} is {discs.TITLES[kind]}, and not {discs.TITLES[wanted]}')
    disc.program = discs.check(kind, disc, *needs(kind)); say(f'found {discs.TITLES[kind]}'); return disc

def fetch():
    for folder, address, version in SOURCES:
        here = path(folder)
        if not os.path.isdir(os.path.join(here, '.git')):
            say('fetching ' + address)
            run('git', 'clone', '-q', '-c', 'core.autocrlf=false', address, here)
            run('git', 'checkout', '-q', '--detach', version, cwd=here)
        elif subprocess.run(['git', 'merge-base', '--is-ancestor', version, 'HEAD'], cwd=here).returncode:
            stop(f'{folder} is not at version {version[:7]}; move it away and run setup again')
    for folder, patch in (('game', 'mk-deception'), ('game/extern/gameware', 'gameware')):
        patch = path('patches', patch + '.patch'); apply = ['git', 'apply', '--unidiff-zero']
        used = os.path.join(path(folder), '.git', 'applied.patch')      # what an earlier setup put in, to take out again after an update
        if subprocess.run([*apply, '--check', '-R', patch], cwd=path(folder), capture_output=True).returncode:
            if os.path.exists(used): run(*apply, '-R', used, cwd=path(folder))
            run(*apply, patch, cwd=path(folder))
        shutil.copy(patch, used)

def reader():
    """decomp-toolkit, which takes the GameCube program apart and reads .rvz images."""
    if os.path.exists(DTK): return
    say('fetching decomp-toolkit')
    run(sys.executable, 'tools/download_tool.py', 'dtk', 'build/tools/dtk' + EXE, '--tag', 'v1.8.3', cwd=path('game'))

def program_from_gamecube(disc):
    """Tables that the decompiled source leaves out, from the program on the disc, by the decompilation's own tools."""
    game = path('game'); dol = path('game/orig/GQNE5D/sys/main.dol'); os.makedirs(os.path.dirname(dol), exist_ok=True)
    with open(dol, 'wb') as f: f.write(disc.program)
    config = open(path('game/config/GQNE5D/config.yml')).read()       # decomp-toolkit wants the program's hash: tell it this one's
    os.makedirs(path('game/build'), exist_ok=True)
    with open(path('game/build/config.yml'), 'w') as f: f.write(re.sub(r'(?m)^hash: \w+', 'hash: ' + hashlib.sha1(disc.program).hexdigest(), config))
    say('reading the GameCube program')
    build = path('game/build/GQNE5D'); out = path('geninclude')
    run(DTK, '--log-level', 'warn', 'dol', 'split', 'build/config.yml', 'build/GQNE5D', cwd=game)
    run(sys.executable, 'tools/generate_gcdisplay_assets.py', build + '/obj/gcdisplay.o', out + '/platform', cwd=game)
    run(sys.executable, 'tools/generate_retail_includes.py', '--object-root', build + '/obj', '--output-root', out, cwd=game)
    run(sys.executable, 'tools/generate_asm_sequences.py', '--manifest', 'config/GQNE5D/asm_sequences.json',
        '--version', 'GQNE5D', '--build-root', 'build', cwd=game)
    os.makedirs(out + '/runtime', exist_ok=True)
    shutil.copy(build + '/include/runtime/asm_sequences.inc', out + '/runtime')
    run(sys.executable, 'tools/move_tables.py', out + '/src/game/moves_scan_tables.inc')

def empty_data():
    """Takes away what an earlier setup read, which may have been from the other disc."""
    for folder in ('data', 'data/sound', 'data/movies'):
        os.makedirs(path(folder), exist_ok=True)
        for f in os.listdir(path(folder)):
            if f.endswith(('.ssf', '.bank', '.SFD')) or f == 'gamecube': os.remove(path(folder, f))

def convert_from_gamecube(disc, folder, files, sounds, to):
    converter = os.path.join(folder, 'converter' + EXE); art = os.path.join(folder, 'art'); banks = os.path.join(folder, 'banks')
    os.mkdir(art); os.mkdir(banks); os.makedirs(os.path.join(to, 'sound'), exist_ok=True)
    run('clang', '-O2', '-Wno-four-char-constants', 'tools/gamecube.c', '-o', converter)
    disc.copy_all([f'files/art/{f}.ssf' for f in files], art)
    for f in files: run(converter, os.path.join(art, f + '.ssf'), os.path.join(to, f + '.ssf'))
    disc.copy_all([f'files/sndsgc/{f}.{end}' for f in sounds for end in ('msg', 'mbg')], banks)
    run(sys.executable, 'tools/gamecube_sounds.py', banks, os.path.join(to, 'sound'))

def files_from_gamecube(disc, folder):
    say('reading models, textures, scripts, sounds and music from the GameCube disc')
    empty_data(); convert_from_gamecube(disc, folder, GAMECUBE_FILES, GAMECUBE_SOUNDS, path('data'))
    say('reading videos from the GameCube disc')
    for f in GAMECUBE_MOVIES + [f'KRYPT/{n}.sfd' for n in KRYPT_MOVIES] + [n + '.sfd' for n in CARD_MOVIES]:
        disc.copy('files/moviegc/' + f, path('data/movies', os.path.basename(f).upper()))
    os.makedirs(path('geninclude/src/runtime'), exist_ok=True)      # the source has the disc's list of files; the port wants to go through it
    s = open(path('game/src/runtime/mk_fileinfo_data.inc')).read()
    tables = re.findall(r'^const MkFileEntry (\w+_file_table)\[', s, re.M)
    with open(path('geninclude/src/runtime/mk_fileinfo_data.inc'), 'w') as out:
        out.write(s + 'const MkFileEntry* const native_disc_files[] = {%s, 0};\n' % ', '.join(tables))
    open(path('data/gamecube'), 'w').close()        # tells build.sh whose files these are

def host_imports():
    """RenderWare's list of outside functions, with this machine's own headers for the C library part."""
    s = open(path('game/extern/gameware/include/gameware/imports.h')).read()
    a, b = s.index('void *memset('), s.index('void *__va_arg(')
    s = s[:a] + ''.join(f'#include <{h}.h>\n' for h in ('stdarg', 'stdlib', 'string', 'stdio', 'math')) + s[b:]
    s = s.replace('GAMEWARE_IMPORTS_H', 'MKD_HOST_IMPORTS_H')
    s = s.replace('#ifdef GW_IMPORTS_HEADER\n#include GW_IMPORTS_HEADER\n#endif\n\n#ifndef GW_IMPORTS_HEADER\n', '')
    s = s.replace('#include "gameware/imports_gxvert.h"\n#endif', '')
    os.makedirs(path('geninclude/host/gameware'), exist_ok=True); open(path('geninclude/host/gameware/imports.h'), 'w').write(s)

def from_ps2(disc, folder, bosses):
    say('reading models, textures and scripts from the PS2 disc')
    names = discs.packed_files(disc)
    empty_data()
    for name in PS2_FILES: open(path('data', name + '.ssf'), 'wb').write(disc.read(*names[name + '.ssf']))
    say('reading videos from the PS2 disc')
    for name in MOVIES + [f'KRYPT/{n}' for n in KRYPT_MOVIES] + CARD_MOVIES:
        disc.copy(f'MOVIEPS2/{name}.SFD', path('data/movies', os.path.basename(name) + '.SFD'))
    say('reading sounds and music from the PS2 disc')
    parts = []
    for name in ('SLUS_208.81', 'SNDSPS2/MSLASSET.MS2', 'SNDSPS2/MSLASSET.MS4'):
        parts.append(os.path.join(folder, os.path.basename(name))); disc.copy(name, parts[-1])
    os.makedirs(path('geninclude/src/runtime'), exist_ok=True)
    run(sys.executable, 'tools/file_tables.py', parts[0], 'game/include/runtime/mk_fileinfo.h',
        'geninclude/src/runtime/mk_fileinfo_data.inc', stdout=subprocess.DEVNULL)
    run(sys.executable, 'tools/sounds.py', *parts, *PS2_SOUNDS, stdout=subprocess.DEVNULL)
    say('adding Goro and Shao Kahn')
    run(sys.executable, 'tools/bosses.py', bosses, os.path.join(bosses, 'sound'), 'geninclude', 'data')

def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('--gamecube', required=True, metavar='GAME'); p.add_argument('--ps2', metavar='GAME'); p.add_argument('--deadly-alliance', metavar='GAME'); p.add_argument('--armageddon', metavar='GAME')
    a = p.parse_args(); check_tools()
    with tempfile.TemporaryDirectory(prefix='.setup-', dir=ROOT, ignore_cleanup_errors=True) as folder:
        fetch()
        reader(); cube = game('gamecube', a.gamecube, folder)
        program_from_gamecube(cube); host_imports()
        def unpacked_away():        # a disc image is large; keep one at a time
            for f in os.listdir(folder):
                if f.startswith('disc.'): os.remove(os.path.join(folder, f))
        if a.ps2:
            say('reading Goro and Shao Kahn from the GameCube disc')
            bosses = os.path.join(folder, 'bosses'); convert_from_gamecube(cube, folder, BOSS_FILES, BOSS_SOUNDS, bosses)
            cube.close(); unpacked_away()
            from_ps2(game('ps2', a.ps2, folder), folder, bosses)
        else: files_from_gamecube(cube, folder); cube.close()
        for file, kind, what in ((a.deadly_alliance, 'deadly-alliance', 'Test Your Might, Test Your Sight and fifteen stages from the Deadly Alliance disc'),
                                 (a.armageddon, 'armageddon', 'Motor Kombat from the Armageddon disc')):
            if not file: continue
            unpacked_away(); image = disc_image(file, folder); game(kind, image, folder).close()
            say('reading ' + what)
            run(sys.executable, f'tools/{kind.replace("-", "_")}.py', image, stdout=subprocess.DEVNULL)
    say('making the icons from the title screen'); run(sys.executable, 'tools/icon.py')
    say('ready: now run ./build.sh')

if __name__ == '__main__':
    if WINDOWS and not sys.flags.utf8_mode:         # the source is in UTF-8, which Windows does not take for granted
        sys.exit(subprocess.run([sys.executable, *sys.argv], env=dict(os.environ, PYTHONUTF8='1')).returncode)
    try: main()
    except discs.Problem as e: stop(str(e))
