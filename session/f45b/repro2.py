import sys
n = int(sys.argv[1])
v = [f'v{i}' for i in range(40)]
print('static int ' + ', '.join(v) + ';')
print('#define LOAD() (' + ', '.join(f'{a} = {b}' for a, b in zip(v[0:30:2], v[1:30:2])) + ')')
for m in range(12):
    print(f'#define STEP{m}(X) do {{ LOAD(); v{30 + m % 10} += (X) + ' + ' + '.join(v[:30]) + '; LOAD(); v0++; LOAD(); } while (0)')
for k in range(n):
    print(f'int f{k}(int y) {{\n' + (f'    STEP{k}(y);\n' if k < 12 else '    y += v1;\n') + '    return y;\n}')
print('int main(void) { return f0(1); }')
