import sys
n = int(sys.argv[1])
print('#include <stdio.h>')
print('static const char *const names[%d] = {' % n)
for i in range(0, n, 8):
    print('    ' + ', '.join('"s%d"' % k for k in range(i, min(n, i + 8))) + ',')
print('};')
print('int main(void) { puts(names[%d]); return 0; }' % (n // 2))
