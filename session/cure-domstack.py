F='/home/user/Ambitious/src/script/exception.c'
t=open(F).read()
old='''    uint32_t o = js_obj_new(vm, JK_ERROR, idl_proto(vm, iface));
    vm->objs[o].c = iface << 8;
'''
new='''    uint32_t o = js_obj_new(vm, JK_ERROR, idl_proto(vm, iface));
    vm->objs[o].c = iface << 8;
    vm->objs[o].x = JV_UNDEF;
'''
assert t.count(old)==1
t=t.replace(old,new)
old='''/* one of the browser's: a QuotaExceededError is an interface of its own */
'''
new='''/* one of the browser's, with the calls running and the accessor every error reads them by (js_error_make): a
   QuotaExceededError is an interface of its own */
'''
assert t.count(old)==1
t=t.replace(old,new)
old='''    js_define(vm, o, A_STACK, jv_str(A_EMPTY), JS_SHAPE_HIDDEN);
    return o;
'''
new='''    if (vm->stack_acc) {
        js_define(vm, o, A_STACK, jv_obj(vm->stack_acc), JS_SHAPE_HIDDEN | JS_SHAPE_ACCESSOR);
        js_stack_capture(vm, o, JV_UNDEF);
    }
    return o;
'''
assert t.count(old)==1
t=t.replace(old,new)
open(F,'w').write(t)
G='/home/user/Ambitious/tests/integ/script-stack.sh'
t=open(G).read()
old='''#   stack-thrown.html: what nothing caught, thrown and rejected: every kind of value.
'''
new='''#   stack-thrown.html: what nothing caught, thrown and rejected: every kind of value;
#   stack-dom.html: a DOMException's: the browser's own have the stack every error has, by the
#     same accessor, one a script made has none.
'''
assert t.count(old)==1
t=t.replace(old,new)
old='for p in places hosts console thrown; do'
assert t.count(old)==1
t=t.replace(old,'for p in places hosts console thrown dom; do')
open(G,'w').write(t)
