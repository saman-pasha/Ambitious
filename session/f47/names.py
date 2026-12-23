import sys
n = int(sys.argv[1])
A = 'abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ'
B = A + '0123456789_'
names = [a + 'q' * m + b for m in range(1, 8) for b in B for a in A][:n]
print('enum {')
for i in range(0, n, 8):
    print('    ' + ', '.join(names[i:i + 8]) + ',')
print('};')
print('int main(void) { return %s; }' % names[0])
