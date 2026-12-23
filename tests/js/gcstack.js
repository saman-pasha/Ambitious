// closures that outlive a collection in a generator and an async function
function* g() { let x = { v: 1 }; [1].map(() => x); yield 1; console.log('x', x.v); yield 2; }
const it = g(); it.next();
async function a() { let y = { v: 7 }; [1].map(() => y); await new Promise((r) => setTimeout(r, 5)); console.log('y', y.v); }
a();
setTimeout(() => { let s = []; for (let i = 0; i < 1000; i++) s.push({ i }); setTimeout(() => { it.next(); }, 1); }, 1);
