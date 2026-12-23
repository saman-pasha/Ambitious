// the frames of the built-ins that read an iterable
const s = (f) => { try { f(); } catch (e) { console.log(e.stack.split('\n').slice(0, 4).join(' | ')); } };
s(() => new WeakMap([[1, 2]]));
s(() => new WeakSet([1]));
s(() => new WeakMap(new Set([[1, 2]])));
s(() => new WeakSet(new Set([1])));
s(() => new Map([1]));
s(() => new Map(new Set([1])));
s(() => new (class M extends Map { set() { throw new Error('q'); } })([[1, 2]]));
s(() => Object.fromEntries([1]));
s(() => Object.groupBy([1], () => { throw new Error('g'); }));
s(() => new Set({ [Symbol.iterator]() { throw new Error('i'); } }));
s(() => new Set({ [Symbol.iterator]() { return { next() { throw new Error('n'); } }; } }));
s(() => Array.from([1], () => { throw new Error('m'); }));
s(() => Array.from({ [Symbol.iterator]() { throw new Error('i'); } }));
s(() => Array.from({ [Symbol.iterator]() { return { next() { throw new Error('n'); } }; } }));
s(() => Array.from({ [Symbol.iterator]() { return { next() { return {}; }, return() { throw new Error('r'); } }; } }, () => { throw new Error('m'); }));
