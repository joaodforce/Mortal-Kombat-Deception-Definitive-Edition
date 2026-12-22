"""move_tables.py file: rewrites the generated move tables for 64 bits.
Their words hold either a number or a function's address in 32 bits. C cannot fill a 32-bit word with an address before
the program starts, so those words start at zero and native_fill_move_tables() fills them in."""
import re, sys
out, fill, name, i = [], [], None, 0
text = open(sys.argv[1]).read()
if 'native_fill_move_tables' in text: sys.exit()
for line in text.split('\n'):
    m = re.match(r'MovesScanWord (\w+)\[', line)
    if m: name, i = m[1], 0
    elif name and line.startswith('    {'):
        m = re.match(r'    \{(\(unsigned int\)\w+)\},', line)
        if m: fill.append(f'    {name}[{i}].value = {m[1]};'); line = '    {0u},'
        i += 1
    out.append(line)
union = '    unsigned int value;\n    MovesEntryFn action;\n    void (*void_action)(void);\n'
s = '\n'.join(out); assert union in s and fill
s = s.replace(union, '    unsigned int value;   /* read as plain words, so 32 bits; see WIDE */\n')
open(sys.argv[1], 'w').write(s.rstrip('\n') + '\n\nvoid native_fill_move_tables(void) {\n' + '\n'.join(fill) + '\n}\n')
