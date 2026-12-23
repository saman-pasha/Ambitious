#!/usr/bin/env python3
"""fwdproto.py [--fix] FILE...: calls of a function that its file defines further down with no declaration before the
call (cicilang 1.1.2 refuses them, C99's rule). With --fix, writes each one's prototype before the item of its first use.

Items are found at column 0, as this tree writes them: a definition's signature ends in a line that ends with '{'; a
prototype's ends with ';'. Comments and strings are blanked first, so that no name in them counts."""
import re, sys, subprocess, os

ROOT = subprocess.check_output(['git', 'rev-parse', '--show-toplevel'], text=True).strip()

def blank(s):
    def b(m):
        t = m.group(0)
        return re.sub(r'[^\n]', ' ', t)
    return re.sub(r'/\*.*?\*/|//[^\n]*|"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])*\'', b, s, flags=re.S)

NAME = re.compile(r'\b([A-Za-z_]\w*)\s*\(')
KEYW = {'if', 'while', 'for', 'switch', 'return', 'sizeof', 'defer', 'do', 'else', 'case', 'typedef'}

def items(lines):
    """(start line, end line of the signature, name, kind) of each function item at column 0"""
    out, i, n = [], 0, len(lines)
    while i < n:
        l = lines[i]
        if l and re.match(r'[A-Za-z_]', l) and not re.match(r'(typedef|enum|struct\s+\w+\s*\{|union|#|extern\s+"C")', l):
            j, sig, depth = i, '', 0
            while j < n and j - i < 40:
                sig += lines[j] + '\n'
                depth += lines[j].count('(') - lines[j].count(')')
                t = lines[j].rstrip()
                if depth <= 0 and (t.endswith('{') or t.endswith(';') or '{' in t):
                    break
                j += 1
            head = sig.split('{')[0] if '{' in sig else sig
            m = NAME.search(head)
            if m and m.group(1) not in KEYW and '=' not in head.split('(')[0]:
                kind = 'def' if '{' in sig else 'proto'
                out.append((i, j, m.group(1), kind))
            i = j + 1
            continue
        i += 1
    return out

def header_names(path, seen=None):
    seen = seen if seen is not None else set()
    names = set()
    for inc in re.findall(r'^\s*#\s*include\s+"([^"]+)"', open(path, encoding='utf-8', errors='replace').read(), re.M):
        for d in (os.path.dirname(path), f'{ROOT}/include', f'{ROOT}/src'):
            p = os.path.normpath(os.path.join(d, inc))
            if os.path.exists(p) and p not in seen:
                seen.add(p)
                b = blank(open(p, encoding='utf-8', errors='replace').read())
                names |= {x[2] for x in items(b.split('\n'))}
                names |= header_names(p, seen)
                break
    return names

def scan(path):
    raw = open(path, encoding='utf-8', errors='replace').read()
    lines = raw.split('\n')
    bl = blank(raw).split('\n')
    its = items(bl)
    defs, decl = {}, {}
    for i, j, name, kind in its:
        if kind == 'def': defs.setdefault(name, (i, j))
        decl[name] = min(decl.get(name, 1 << 30), i)
    hdr = header_names(path)
    need = {}
    for i, l in enumerate(bl):
        for m in NAME.finditer(l):
            n = m.group(1)
            if n in defs and i < decl[n] and n not in hdr and n not in need:
                # a macro's body uses it where the macro is used, not here
                k = i
                while k > 0 and bl[k - 1].rstrip().endswith('\\'): k -= 1
                if bl[k].lstrip().startswith('#'): continue
                need[n] = i
    return raw, lines, bl, its, defs, need

def item_start(lines, bl, use):
    i = use
    while i > 0:
        if bl[i] and re.match(r'[A-Za-z_]', bl[i]) and (i == 0 or not bl[i - 1].rstrip().endswith((',', '\\'))):
            break
        i -= 1
    # above a comment that stands right before the item
    k = i - 1
    if k >= 0 and lines[k].rstrip().endswith('*/'):
        while k > 0 and '/*' not in lines[k]: k -= 1
        i = k
    return i

def main():
    fix = sys.argv[1] == '--fix'
    total = 0
    for path in sys.argv[2:] if fix else sys.argv[1:]:
        raw, lines, bl, its, defs, need = scan(path)
        if not need: continue
        total += len(need)
        ins = {}
        for n, use in sorted(need.items(), key=lambda x: x[1]):
            di, dj = defs[n]
            sig = ' '.join(x.strip() for x in '\n'.join(lines[di:dj + 1]).split('{')[0].split('\n')).strip()
            sig = re.sub(r'\s*/\*.*?\*/', '', sig)
            print(f'{path}:{use + 1}: {n} (defined at {di + 1})')
            ins.setdefault(item_start(lines, bl, use), []).append(sig + ';')
        if fix:
            for at in sorted(ins, reverse=True):
                lines[at:at] = ins[at]
            open(path, 'w', encoding='utf-8').write('\n'.join(lines))
    print(total, 'forward calls without a declaration', file=sys.stderr)

main()
