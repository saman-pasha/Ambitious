/* src/js/console.h -- the console's functions (src/js/console.c) */
#ifndef AMB_JS_CONSOLE_H
#define AMB_JS_CONSOLE_H
#include "js.h"

enum { JCON_DEBUG, JCON_ERROR, JCON_INFO, JCON_LOG, JCON_WARN, JCON_DIR, JCON_DIRXML, JCON_TABLE, JCON_TRACE, JCON_GROUP,
       JCON_GROUPCOLLAPSED, JCON_GROUPEND, JCON_CLEAR, JCON_COUNT, JCON_COUNTRESET, JCON_ASSERT, JCON_PROFILE, JCON_PROFILEEND,
       JCON_TIME, JCON_TIMELOG, JCON_TIMEEND, JCON_TIMESTAMP,
       JCON_CONTEXT, JCON_CREATETASK, JCON_RUN, JCON_TASK, JCON_MEMORY, JCON_SETMEMORY, JCON_TOTAL, JCON_USED, JCON_LIMIT, JCON_N };
jv js_console_native(js_vm *vm, uint32_t which, jv callee, jv thisv, uint32_t args, uint32_t argc);
void js_console_init(js_vm *vm, uint32_t first);

/* what it asks of others: the global parseInt and parseFloat (src/js/builtins.c), a date's text (which: date_text's), a
   regular expression's, a string as JSON has it, what a collection counts (js_uncaught_text's), and what the page's host
   calls one of its objects: 1 with it said ("p#a.b"; "NodeList(3)", and in items how many it has) */
jv js_parse_int(js_vm *vm, jv v, jv radix);
jv js_parse_float(js_vm *vm, jv v);
uint32_t js_date_string(js_vm *vm, uint32_t o, int which);
uint32_t js_re_string(js_vm *vm, uint32_t o);
void js_json_quoted(js_vm *vm, uint32_t s, vector<uint16_t> *out);
int js_counted(js_vm *vm, uint32_t o, uint32_t *n);
int js_host_describe(js_vm *vm, jv v, vector<char> *out, uint32_t *items);
#endif
