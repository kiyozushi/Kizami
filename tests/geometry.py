from pathlib import Path
import re
root=Path(__file__).resolve().parents[1]
lines=[x for x in (root/'assets/kokei.fish').read_text().splitlines() if '104m' in x]
assert len(lines)==6
pixels=[]
for line in lines:
    fmt=line.split("'")[1]
    args=re.findall(r'"\$(upper|lower)"',line)
    part=fmt%tuple('U' if a=='upper' else 'L' for a in args)
    part=re.sub(r'\\e\[104m( +)\\e\[49m',lambda m:'#'*len(m[1]),part)
    assert len(part)==14
    for k in 'UL':
        pixels.append({i for i,c in enumerate(part) if c in ('#',k)})
assert pixels==pixels[::-1]
assert all(max(pixels[i])==11 for i in (0,1,10,11))
for a,b in zip(pixels,pixels[1:]):
    assert len((a & b)-{2,3})>=2
print('14 columns, mirrored diagonals, connected joins and aligned tips passed')
