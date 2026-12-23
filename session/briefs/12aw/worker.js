const say = (...x) => postMessage(['log', ...x].join(' '));
say('worker', typeof window, self.constructor.name, name, location.pathname, typeof document, typeof importScripts, isSecureContext, crossOriginIsolated, navigator.constructor.name, self instanceof WorkerGlobalScope);
say('proto', [Object.getPrototypeOf(self).constructor.name, Object.getPrototypeOf(Object.getPrototypeOf(self)).constructor.name, String(self)].join());
try { importScripts('part.js', 'part2.js'); say('imported', PART, PART2); } catch (e) { say('import threw', e.name, e.message); }
try { importScripts('none.js'); } catch (e) { say('missing', e.name, e.message, e instanceof DOMException); }
Promise.resolve().then(() => say('w micro')); setTimeout(() => say('w timer'), 0); queueMicrotask(() => say('w micro 2'));
onmessage = e => {
  if (e.data === 'throw') { setTimeout(() => { throw new RangeError('from the worker'); }); return; }
  if (e.data === 'reject') { Promise.reject(new Error('late')); return; }
  if (e.data && e.data.buf) { say('got', e.data.buf.byteLength, e.data.buf.constructor.name, e.ports.length, e.origin === '', e.source === null, e.lastEventId === ''); const b = e.data.buf; postMessage({ back: b }, [b]); say('after transfer', b.byteLength, b.detached); return; }
  if (e.ports.length) { const p = e.ports[0]; p.onmessage = m => p.postMessage('port echo ' + m.data); return; }
  if (e.data === 'close') { say('closing'); close(); say('after close'); setTimeout(() => say('never'), 0); return; }
  say('echo', JSON.stringify(e.data), e.constructor.name, e.isTrusted);
};
onmessageerror = e => say('messageerror', e.type); onerror = (m, f, l, c, er) => { say('w onerror', m, f.split('/').pop(), l, c, er && er.name); };
addEventListener('unhandledrejection', e => say('w unhandled', e.reason.message));
