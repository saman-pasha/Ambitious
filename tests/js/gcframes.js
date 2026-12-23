// tests/js/gcframes.js -- what a suspended frame alone holds, through collections, against
// V8's (gcframes.expect, written by node --expose-gc gcframes.js): the environments of an
// async function's, a generator's and an async generator's blocks and of the try statements
// it stands in, its arguments, a loop's turn's binding, the function itself. Each is named by
// nothing but the frame once the closure that captured it is gone; garbage made between takes
// the place of what a collection frees by mistake.
const churn = () => { for (let r = 0; r < 3; r++) { const t = []; for (let i = 0; i < 2000; i++) t.push({ i, f: () => i, s: 's' + i }); gc(); } };
const waiting = [];
const later = () => new Promise((r) => waiting.push(r));   // till the next tick, which collects first
const use = (f) => f();   // calls a closure once and keeps none

(async () => {
    const o = { kept: 'block of an async function' };
    use(() => o.kept);
    await later();
    console.log(o.kept, Object.keys(o).join());
    o.kept = 'written after';
    await later();
    console.log(o.kept);
})();

(async () => {
    for (let i = 0; i < 3; i++) {
        const turn = { n: 'turn ' + i };
        use(() => turn.n + i);
        await later();
        console.log(turn.n, i);
    }
    try {
        const inner = ['in a try'];
        use(() => inner);
        await later();
        console.log(inner[0]);
        throw new Error('thrown after a collection');
    } catch (e) {
        use(() => e);
        await later();
        console.log(e.message);
    } finally {
        const last = 'finally';
        use(() => last);
        await later();
        console.log(last);
    }
})();

(async function () {
    'use strict';
    await later();
    console.log('arguments', arguments.length, arguments[1].v, Array.from(arguments).length);
})(1, { v: 'two' }, 3);

(async function sloppy(a, b) {
    use(() => a);
    arguments[0] = 'mapped';
    await later();
    console.log('mapped arguments', a, arguments[0], arguments[1].v, typeof sloppy);
})(1, { v: 'b' });

function* walk(list) {
    for (const x of list) {
        const seen = { x };
        use(() => seen);
        const got = yield seen.x;
        console.log('sent', got, 'at', seen.x);
    }
    try { const t = 'last'; use(() => t); yield t; console.log('never'); }
    finally { console.log('closed'); }
}
const w = walk(['a', 'b']);
console.log(w.next().value);

(async () => {
    async function* pages() {
        for (let n = 1; n < 4; n++) { const page = { n, text: 'page ' + n }; use(() => page); await later(); yield page; console.log('read', page.text); }
    }
    for await (const p of pages()) { const q = p.text; use(() => q); await later(); console.log(q); }
    console.log('pages done');
})();

let t = 0;
const tick = () => {
    churn();
    for (const r of waiting.splice(0)) r();
    if (++t === 2) console.log(w.next('one').value);
    if (t === 4) console.log(w.next('two').value);
    if (t === 6) console.log(JSON.stringify(w.return('end')));
    if (t < 24) setTimeout(tick, 0);
};
setTimeout(tick, 0);
