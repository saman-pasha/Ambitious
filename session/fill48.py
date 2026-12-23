f='/tmp/claude-0/s/892025117140/scratchpad/findings-48-49.md'; t=open(f,encoding='utf-8').read()
rows=[('statements',1200,'5.6','1.9'),('',2400,'19.6','2.7'),('',4800,'70.8','7.9'),('functions',1200,'7.9','5.8'),('',2400,'21.1','10.4'),('',4800,'53.9','25.2'),
      ('prototypes',1200,'5.2','3.3'),('',2400,'15.7','6.3'),('',4800,'57.8','17.7'),('vector lines',600,'5.6','4.7'),('',1200,'12.2','8.5'),('',2400,'25.1','15.7'),
      ('enumerators',1200,'6.1','5.7'),('',2400,'29.7','26.9'),('',4800,'over 400, stopped','200.1')]
assert '@TABLE@' in t
t=t.replace('    @TABLE@\n', ''.join('    | %s | %s | %s | %s |\n' % (a, format(n, ','), x, y) for a,n,x,y in rows))
old="""    decide kept until one is made. @OBJECTS@
"""
new="""    decide kept until one is made. @OBJECTS@

    What it leaves is the enum. In the file scope's table each name of a tagged enum has the whole
    enum for its type (`'A1'-base([], [enum(small, [enumerator('A0', none), ...])])`, where an untagged
    one's is `int`), so N names hold N times N of them; the table is 128 lists, and `ccl_tab_add1/2`
    copies one out and in at each name. An entry that named the enum by its tag alone would end it.
"""
assert old in t; t=t.replace(old,new); t=t.replace("""of N and a switch over it, N prototypes each called once, and N lines of vector code over six
    element types (seconds of CPU, `-O1 -c`):""","""of N and a switch over it, N prototypes each called once, and N lines of vector code over six
    element types (seconds of CPU, `-O1 -c`; the objects are the same bytes):""")
open(f,'w',encoding='utf-8').write(t)
