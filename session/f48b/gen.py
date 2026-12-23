import sys
what, n = sys.argv[1], int(sys.argv[2])
if what == 'statements':                       # one function of n statements
    print('int f(int *p, int n) {\n    int s = 0;')
    for k in range(n): print(f'    s += p[{k % 90}] * n;')
    print('    return s;\n}')
elif what == 'functions':                      # n functions, each called once by the next
    print('static int f0(int a) { return a; }')
    for k in range(1, n): print(f'static int f{k}(int a) {{ return f{k - 1}(a + {k % 7}) + 1; }}')
    print(f'int main(void) {{ return f{n - 1}(1); }}')
elif what == 'enumerators':                    # n enumerators and n uses
    print('enum e { ' + ', '.join(f'E_{k}' for k in range(n)) + ' };')
    print('int f(int x) {\n    switch (x) {')
    for k in range(n): print(f'    case E_{k}: return {k % 9};')
    print('    }\n    return 0;\n}')
elif what == 'prototypes':                     # n prototypes of other units' functions, each called
    for k in range(n): print(f'int g{k}(int a, const char *s);')
    for k in range(0, n, 10): print(f'int h{k}(int a) {{ return ' + ' + '.join(f'g{j}(a, "x")' for j in range(k, min(k + 10, n))) + '; }')
elif what == 'vectors':                        # n lines of vector code over six element types
    print('#include <ccllib/vector.pl>')
    ts = ['int', 'double', 'char', 'short', 'long', 'float']
    for k in range(n // 6):
        for t in ts: print(f'static void v{k}_{t}(vector<{t}> *v, {t} x) {{ push(*v, x); if (len(*v) > 3) pop(*v); }}')
    print('int main(void) { return 0; }')
