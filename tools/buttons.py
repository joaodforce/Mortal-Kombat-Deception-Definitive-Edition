"""Made-up buttons for --input: buttons.py seed ticks [from]. Until `from` only the button that chooses, now and then a direction; then a wild fight."""
import random, sys
seed, ticks = int(sys.argv[1]), int(sys.argv[2]); start = int(sys.argv[3]) if len(sys.argv) > 3 else 700
r = random.Random(seed); out = []; t = 60
while t < ticks:
    if t < start:
        if r.random() < .4: out += [f"{t}:{r.choice('udlr')}", f"{t + 4}:-"]
        else: out += [f"{t}:3", f"{t + 4}:-"]
        t += r.randint(25, 40)
    else:
        out.append(f"{t}:" + (r.choice('udlr') if r.random() < .6 else '') + (r.choice('123412341234bst') if r.random() < .6 else '') or f"{t}:-")
        if out[-1].endswith(':'): out[-1] += '-'
        t += r.randint(3, 14)
print(",".join(out))
