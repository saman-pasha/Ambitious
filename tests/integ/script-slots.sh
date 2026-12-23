#!/bin/sh
# tests/integ/script-slots.sh -- slots kept with their nodes as a document changes (src/dom/dom.c), and slotchange told as
# Chromium tells it: which slots, in which order. The pages' consoles must be Chromium's line for line
# (tests/pages/NAME.chromium, from tools/bench/console.js):
#   slots-random.html: 400 rounds of random changes of shadow trees one in another, by the names of slots and by assign();
#   slots-assign.html: slots whose nodes scripts assign: the order of those that lose a node, lists of nodes that are
#     elsewhere, fallbacks, a slot in the content of another host.
# Then a page of 6,000 web components, each with two slots and a class, made one by one by a script: it ends in well under a
# second of processor time (when the slots were found anew after each change, it took minutes).
AMB_ROOT=$(cd "$(dirname "$0")/../.." && pwd)
work=$(mktemp -d "${TMPDIR:-/tmp}/amb-sslots.XXXXXX")
export AMB_WORK=$work
pages="$AMB_ROOT/tests/pages"
console() {
  sh "$AMB_ROOT/bin/ambitious" script "$1" < /dev/null 2>&1 |
    sed -n -e 's/^console [a-z]* *\[[0-9]*\] //p' -e 's/^error *[a-z]* *\[[0-9]*\] /error: /p'
}
for p in slots-random slots-assign; do
  echo "-- the $p page's console, against Chromium's:"
  console "$pages/$p.html" > "$work/c.txt"
  if cmp -s "$pages/$p.chromium" "$work/c.txt"; then echo "the same $(wc -l < "$work/c.txt" | tr -d ' ') lines"
  else diff "$pages/$p.chromium" "$work/c.txt"; fi
done
echo "-- 6,000 web components made one by one:"
cat > "$work/many.html" <<'PAGE'
<!doctype html><body><script>
let made = 0, told = 0;
customElements.define('x-card', class extends HTMLElement {
  constructor() { super(); const r = this.attachShadow({ mode: 'open' }); r.innerHTML = '<h2><slot name=title></slot></h2><p><slot></slot></p>'; r.lastChild.firstChild.addEventListener('slotchange', () => told++); }
  connectedCallback() { made++; }
});
const list = document.createElement('div'); document.body.append(list);
for (let i = 0; i < 6000; i++) {
  const c = document.createElement('x-card'), t = document.createElement('b');
  t.slot = 'title'; t.textContent = i; c.append(t, 'text ' + i); list.append(c);
  if (c.shadowRoot.lastChild.firstChild.assignedNodes().length !== 1) console.log('not assigned', i);
}
Promise.resolve().then(() => console.log(made, 'made,', told, 'told'));
</script>
PAGE
timeout 100 sh "$AMB_ROOT/bin/ambitious" script "$work/many.html" < /dev/null 2>&1 | sed -n -e 's/^console [a-z]* *\[[0-9]*\] //p' -e 's/^error *[a-z]* *\[[0-9]*\] /error: /p'
rm -rf "$work"
