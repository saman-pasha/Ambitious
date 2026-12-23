// a script the page asks its own origin for, then another (tests/pages/events-cross.html)
function thrower() { throw new Error('thrown when ' + where); }
setTimeout(function () { null.q; }, 100);
Promise.reject(new Error('rejected when ' + where));
throw new RangeError('external, ' + where);
