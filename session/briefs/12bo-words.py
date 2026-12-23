# words.py CHROMIUM OURS -- how much of the text Chromium shows is in ours, by words counted, and what is beyond it
import re, sys, collections
def w(p):
    t = open(p, encoding='utf-8', errors='replace').read().replace('­', '')
    t = re.sub(r'(\w)-\n(?=\w)', r'\1', t)     # a word broken at a line's end by hyphenation
    return collections.Counter(x.casefold() for x in re.findall(r'\w+', t))
c, o = w(sys.argv[1]), w(sys.argv[2]); hit = sum((c & o).values()); n = sum(c.values()); m = sum(o.values())
miss = [x for x, _ in (c - o).most_common(12)]
print(f'{hit} of {n} words ({100*hit/max(n,1):.1f}%), {m-hit} beyond; missing most: {" ".join(miss)}')
