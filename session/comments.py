import os
R = '/home/user/Ambitious/'
def edit(p, pairs):
    s = open(R + p, encoding='utf-8').read()
    for a, b in pairs:
        assert s.count(a) == 1, (p, s.count(a), a[:90])
        s = s.replace(a, b)
    open(R + p, 'w', encoding='utf-8').write(s)
    print('ok', p)
edit('src/html/tree.c', [("""/* the tree builder: its scalars and its lists. Its owner drops the lists
   (HTML_TB_DROP: a struct's vectors are not autodropped) */""",
"""/* the tree builder: its scalars and its lists, dropped with it at its scope's end */""")])
edit('src/paint/paint.h', [("""   amb_interface(net) first. The canvas's owner drops its pixels
   (AMB_CANVAS_DROP): a struct's vectors are not autodropped. */""",
"""   amb_interface(net) first. A canvas's pixels are dropped with it, at its scope's
   end (cicilang drops a struct's vectors since 1.6.137). */""")])
edit('src/paint/font.h', [("""   amb_fonts, whose owner drops its vectors (AMB_FONTS_DROP). Layout asks it for advances,""",
"""   amb_fonts, its vectors dropped with it. Layout asks it for advances,"""),
("""/* the owner of an amb_fonts drops its vectors: a struct's are not autodropped */

""", "")])
edit('src/css/cssom.h', [("""   changed): its declarations and their texts. A local one is zeroed first and dropped by hand
   (CSS_OM_DL_DROP): a struct's vectors are not autodropped */""",
"""   changed): its declarations and their texts, dropped with it */""")])
edit('src/script/script.h', [("""   the versions they are read at): vectors, which SCRIPT_HOST_DROP frees.""",
"""   the versions they are read at): vectors, dropped with it at its scope's end.""")])
edit('src/js/js.h', [("""/* the VM. Its owner drops its vectors (JS_VM_DROP): a struct's are not autodropped */""",
"""/* the VM, its vectors dropped with it at its scope's end */""")])
edit('src/net/h2.h', [("""/* its vectors dropped, by its owner (toolchain/REPORT.md, finding 10) */

""", "")])
edit('src/net/hpack.h', [("""/* its vectors dropped, by its owner (a function given a pointer to the table may not drop
   them: toolchain/REPORT.md, finding 10) */

""", "\n")])
