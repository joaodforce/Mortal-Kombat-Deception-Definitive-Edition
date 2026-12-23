"""Builds src/shaders/shaders.glsl into src/shaders/built.h, for Vulkan (SPIR-V), Metal and Direct3D 12 (HLSL, which Windows
itself compiles when the game starts). Needs glslang and spirv-cross; only for those who change the shaders."""
import os, re, struct, subprocess, tempfile
here = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'src', 'shaders')
source = os.path.join(here, 'shaders.glsl'); names = sorted(set(re.findall(r'\b(\w+_(?:vertex|fragment))\b', open(source).read())))
run = lambda *c: subprocess.run(c, check=True, capture_output=True, text=True).stdout
quoted = lambda s: '\n'.join('"%s\\n"' % l.replace('\\', '\\\\').replace('"', '\\"') for l in s.splitlines() if l.strip())
out = ['/* Made by tools/shaders.py from shaders.glsl. */']; rows = []
with tempfile.TemporaryDirectory() as folder:
    for n in names:
        spv = os.path.join(folder, n + '.spv')
        run('glslang', '-V', '--quiet', '-S', 'vert' if n.endswith('vertex') else 'frag', '-D' + n + '=1', '-Os', source, '-o', spv)
        words = open(spv, 'rb').read(); words = struct.unpack('<%dI' % (len(words) // 4), words)
        out.append('#ifdef _WIN32\nstatic const unsigned int %s_spirv[] = {%s};' % (n, ','.join(map(str, words))))
        out.append('static const char %s_text[] =\n%s;\n#else' % (n, quoted(run('spirv-cross', spv, '--hlsl', '--shader-model', '51'))))
        out.append('static const char %s_text[] =\n%s;\n#endif' % (n, quoted(run('spirv-cross', spv, '--msl', '--msl-version', '20100', '--msl-decoration-binding'))))
        rows.append('    {"%s", %s_text, sizeof %s_text,\n#ifdef _WIN32\n     %s_spirv, sizeof %s_spirv\n#endif\n    },' % (n, n, n, n, n))
out.append('static const struct { const char *name, *text; size_t text_size; const unsigned int* spirv; size_t spirv_size; } built_shaders[] = {\n%s\n};' % '\n'.join(rows))
open(os.path.join(here, 'built.h'), 'w').write('\n'.join(out) + '\n')
