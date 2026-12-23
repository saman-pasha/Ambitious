#!/usr/bin/env python3
"""redecl.py FILE...: a local declared twice in one block (cicilang refuses it since 0.302)"""
import re, sys
src = open('/tmp/claude-0/s/892025117140/scratchpad/fwdproto.py').read().replace('\nmain()\n', '\n')
sys.argv, args = ['x', '/dev/null'], sys.argv[1:]
exec(src)
TYPE = r'(?:const\s+|static\s+|unsigned\s+|signed\s+|struct\s+)*(?:vector\s*<[^;=(){}]*?>|[A-Za-z_]\w*)(?:\s+(?:const|int|long|char|short|double|unsigned))*'
DECL = re.compile(r'^\s*(' + TYPE + r')((?:\s*\*+\s*(?:const\s+)?|\s+)[A-Za-z_]\w*\s*(?:\[[^\]]*\]\s*)*(?:=|;|,|\[))')
NOTYPE = {'return', 'else', 'goto', 'case', 'break', 'continue', 'defer', 'if', 'for', 'while', 'do', 'switch', 'typedef', 'extern', 'sizeof', 'default', 'enum'}
def names_of(stmt):
    """the declarators of a declaration statement (up to its ;)"""
    m = DECL.match(stmt)
    if not m or m.group(1).split()[0] in NOTYPE: return []
    rest, out, depth, cur = stmt[m.end(1):], [], 0, ''
    for ch in rest:
        if ch in '([{': depth += 1
        elif ch in ')]}': depth -= 1
        if depth == 0 and ch in ',;':
            out.append(cur); cur = ''
            if ch == ';': break
        else: cur += ch
    res = []
    for d in out:
        k = re.match(r'\s*\**\s*(?:const\s+)?([A-Za-z_]\w*)', d)
        if k: res.append(k.group(1))
    return res
def params_of(head, macros):
    """the parameters' names of a function's header, its object-like macros (LCTX, CTX) expanded"""
    i = head.find('(')
    if i < 0 or not head.rstrip().endswith(')') or re.match(r'\s*(?:typedef|struct|enum|union)\b[^(]*$', head[:i]): return []
    inner = head[i + 1:head.rstrip().rfind(')')]
    inner = re.sub(r'\b[A-Z][A-Z0-9_]*\b', lambda m: macros.get(m.group(0), m.group(0)), inner)
    out, depth, cur = [], 0, ''
    for ch in inner + ',':
        if ch in '([<': depth += 1
        elif ch in ')]>': depth -= 1
        if ch == ',' and depth <= 0: out.append(cur); cur = ''
        else: cur += ch
    names = []
    for d in out:
        k = re.search(r'([A-Za-z_]\w*)\s*(?:\[[^\]]*\]\s*)*$', d)
        if k and k.group(1) != 'void': names.append(k.group(1))
    return names
for p in args:
    raw = open(p, encoding='utf-8', errors='replace').read()
    macros = {m.group(1): re.sub(r'\\\n', ' ', m.group(2)) for m in re.finditer(r'^#define[ \t]+([A-Z][A-Z0-9_]*)[ \t]+((?:[^\n\\]|\\\n|\\.)*)', raw, re.M)}
    b = blank(raw)
    b = re.sub(r'^\s*#(?:[^\n\\]|\\\n|\\.)*', lambda m: re.sub(r'[^\n]', ' ', m.group(0)), b, flags=re.M)
    stack, stmt, stmt_line, paren, line, pos = [], [], 1, 0, 1, 0
    for m in re.finditer(r'[{}()\[\];]', b):
        c, seg = m.group(0), b[pos:m.start()]
        if not ''.join(stmt).strip():
            lead = len(seg) - len(seg.lstrip())
            stmt_line = line + seg[:lead].count('\n')
        stmt.append(seg); line += seg.count('\n'); pos = m.end()
        if c in '([': paren += 1; stmt.append(c); continue
        if c in ')]': paren -= 1; stmt.append(c); continue
        if paren > 0: stmt.append(c); continue
        text = ''.join(stmt)
        if c == '{':
            if text.rstrip().endswith('=') or (stack and stack[-1] is None): stack.append(None); stmt.append('(')
            else: stack.append({n: stmt_line for n in params_of(text, macros)} if not stack else {}); stmt = []
        elif c == '}':
            top = stack.pop() if stack else None
            if top is not None: stmt = []
            else: stmt.append(')')
        else:
            if stack and stack[-1] is not None:
                for nm in names_of(text + ';'):
                    if nm in stack[-1]: print(f'{p}:{stmt_line}: {nm} (declared at {stack[-1][nm]})  {text.strip()[:70]}')
                    else: stack[-1][nm] = stmt_line
                stmt = []
            elif not stack: stmt = []
            else: stmt.append(c)
