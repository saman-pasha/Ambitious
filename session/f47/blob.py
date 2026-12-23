import random, sys
n = int(sys.argv[1])
random.seed(1)
B = 'abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789+/'
with open('blob.h', 'w') as h:
    print('static const char *const blob[%d] = {' % n, file=h)
    for i in range(n):
        print('    "%s",' % ''.join(random.choice(B) for _ in range(96)), file=h)
    print('};', file=h)
print('#include "blob.h"\n#include <stdio.h>\nint main(void) { puts(blob[%d]); return 0; }' % (n // 2))
