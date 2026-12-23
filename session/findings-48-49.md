
48. **More of the compiler's tables grow by copying, or are searched from the start at every ask**:
    a file's compile time still grows with the square of its statements, functions, enumerators,
    called prototypes and container instances once findings 45's and 47's patches are in. As in 47,
    `nb_setval/2` copies its value, and the first `nb_getval/2` after it copies it back.

    - `$ir_body` (`library/ccl_ir.pl`) is the list of the function's lines, stored again whole at
      each line.
    - `ccl_cached/4` and `ccl_cached_named/4` (`library/ccl_infer.pl`) keep a cache's answers in one
      list, and its names in another: each ask walks it, each new answer copies it.
    - `$ccl_enums`: `ccl_enum_value/2`, `ccl_enumerator_tag/3` and `ccl_enum_past_int/1` walk every
      enumerator of the unit, for an ordinary name too (it might be one).
    - `$ir_externs`, `$ir_seen_fns`, `$ir_gfmt`, `$ccl_prog_names`: a list each of the functions
      called, of those seen, of the format strings, of the program's names.
    - `$ccl_instances`: `ck_ccl_borrowing_fn/2`, `ck_trusted_fn/1`, `ccl_inst_fn_name/1`,
      `ccl_iop_inst_type/2`, `ccl_inst_drop_of/2`, `ccl_inst_ensure/1` and others build and compare a
      name for each instance, at each call of any function.
    - A few walks repeat within themselves: `ck_sub_term/2` makes a list of a term's arguments at
      each step; `ccl_comma_at/4` counts the tokens left though no comma was noted; a header's
      defined names are looked for in its items one name at a time; and with `--no-kb`, the unit's
      intermediate code is written to a store that ends with the process.

    The reductions, of N statements in one function, N functions each calling the one before, an enum
    of N and a switch over it, N prototypes each called once, and N lines of vector code over six
    element types (seconds of CPU, `-O1 -c`):

    | | N | 1.6.195 | with the three patches |
    |---|---|---|---|
    @TABLE@

    The cure, tried in a private copy, is `toolchain/cicilang-48.patch` (against `badc788` with the
    patches of 45 and 47 in): one global a name, each beside the number of its generation, which an
    emptied index changes; the body's lines put away 48 at a time; an answer that the instances alone
    decide kept until one is made. @OBJECTS@

49. **A large object moved whole takes a minute to compile, and a hundred kilobytes of code.** For
    `T a = *b;`, `*t = m;` or `T x = { 0 };` cicilang writes one `load` and one `store` of the whole
    aggregate (or `store ... zeroinitializer`). LLVM takes such a value apart into a move for each
    scalar, and its instruction selection takes the square of a block's size:

    ```c
    typedef struct big { char lang[9]; char val[24][72]; char ext[8][257]; int n; } big;   /* 3.8 KB */
    void use(big *b);
    void copies(big *t) { big m = *t; use(&m); *t = m; }
    ```

    takes 65.7 s and makes 224,820 bytes of code; clang 18 takes 0.013 s and makes 131, with
    `llvm.memcpy`. By the object's size:

    | bytes | 1.6.195 | its code | 1.6.195 and the patch | its code |
    |---|---|---|---|---|
    | 250 | 0.65 s | 510 bytes | 0.32 s | 133 bytes |
    | 1,000 | 2.27 s | 3,415 | 0.39 s | 131 |
    | 2,000 | 18.2 s | 116,878 | 0.45 s | 133 |
    | 3,800 | 65.7 s | 224,820 | 0.37 s | 131 |

    `src/shell/main.c` spent 48 s of its 82 so (53 zeroings and 7 copies; 1.8 s with the patch), and
    `src/js/intl.c` took six minutes, and one since its ten copies are written as `memcpy`. The cure, tried in a
    private copy, is `toolchain/cicilang-49.patch` (against `badc788`, with the others or alone): an
    object over 128 bytes that is not volatile is zeroed by `llvm.memset`, and copied by `llvm.memcpy`
    where its value was loaded from a place and only addresses were computed since. A program of
    chained assignments, moved and packed and volatile objects, arguments and results by value and
    literals prints what clang's prints, clean under valgrind.
