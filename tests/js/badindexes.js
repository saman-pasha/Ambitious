// a typed array's element that is not there, defined by a class's field, Array.from and of, a species' constructor: V8's words
const t = (n, f) => { let r; try { r = f(); r = typeof r === 'string' ? r : JSON.stringify(r); } catch (e) { r = e.constructor.name + ': ' + e.message; } console.log(n + ': ' + r); };
const U = function () { return new Uint8Array(0); };
t('from', () => Array.from.call(U, [1])); t('of', () => Array.of.call(U, 1)); t('from like', () => Array.from.call(U, { length: 1 }));
t('species map', () => { const a = [1]; a.constructor = { [Symbol.species]: U }; return a.map((x) => x); });
t('species concat', () => { const a = [1]; a.constructor = { [Symbol.species]: U }; return a.concat([2]); });
t('species filter', () => { const a = [1]; a.constructor = { [Symbol.species]: U }; return a.filter((x) => x); });
t('species slice', () => { const a = [1]; a.constructor = { [Symbol.species]: U }; return a.slice(); });
t('species splice', () => { const a = [1]; a.constructor = { [Symbol.species]: U }; return a.splice(0, 1); });
t('species flat', () => { const a = [1]; a.constructor = { [Symbol.species]: U }; return a.flat(); });
t('species flatMap', () => { const a = [1]; a.constructor = { [Symbol.species]: U }; return a.flatMap((x) => [x]); });
t('defineProperty', () => Object.defineProperty(new Uint8Array(0), 0, { value: 1 })); t('Reflect', () => Reflect.defineProperty(new Uint8Array(0), 0, { value: 1 }));
const F = function () { return Object.freeze([]); }, G = function () { return Object.defineProperty([], 0, { value: 1 }); };
t('from frozen', () => Array.from.call(F, [1])); t('of fixed', () => Array.of.call(G, 1)); t('map fixed', () => { const a = [1]; a.constructor = { [Symbol.species]: G }; return a.map((x) => x); });
t('map frozen', () => { const a = [1]; a.constructor = { [Symbol.species]: F }; return a.map((x) => x); });
