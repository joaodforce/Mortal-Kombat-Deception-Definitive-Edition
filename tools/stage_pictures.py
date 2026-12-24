"""Takes a picture of each of Deadly Alliance's stages for the arena choice, as that game's disc has none. build.sh runs this once the game can draw them.
   stage_pictures.py <the built program>"""
import glob, os, subprocess, sys
os.chdir(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
for stage in sorted(glob.glob('data/da_*.ssf')):
    picture = stage[:-4] + '.png'
    if os.path.exists(picture) and os.path.getmtime(picture) > os.path.getmtime(stage): continue
    done = subprocess.run([os.path.abspath(sys.argv[1]), '--fight', 'raiden', 'raiden', '--arena', stage, '--run', '200', '--empty', '--deep-blacks', '--size', '512x384', '--shot', picture],
                          capture_output=True, env=dict(os.environ, SDL_AUDIODRIVER='dummy'))
    if done.returncode or not os.path.exists(picture): print('no picture of', stage, 'this time; it can still be chosen')
