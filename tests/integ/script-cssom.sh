#!/bin/sh
# tests/integ/script-cssom.sh -- the CSS Object Model (src/script/cssom.c; its model, parser and
# serializers src/css/cssom.c and cssom_decl.c; PLAN.md 12al). The pages' consoles must be
# Chromium's line for line (tests/pages/NAME.chromium, from tools/bench/console.js):
#   cssom-sheets.html: document.styleSheets and a shadow root's, each sheet's ownerNode,
#     href, title, media, disabled, type, parentStyleSheet and ownerRule; element.sheet; a
#     MediaList's changes; a linked or imported sheet of a file: page refused (SecurityError);
#     a style element's text, type or place changed (a new sheet), the same text set again
#     (the same one); a disabled sheet and a sheet's media as the cascade sees them;
#   cssom-rules.html: every rule class Chromium has, each one's cssText, type, parentRule,
#     parentStyleSheet and own attributes; CSSKeyframesRule's appendRule, deleteRule and
#     findRule; the setters (selectorText, keyText, name, a counter style's descriptors);
#     the prototypes and constants; a rule deleted;
#   cssom-text.html: selectors, preludes and shorthands written back as Chromium writes them;
#   cssom-edit.html: insertRule, deleteRule, addRule and removeRule on a sheet, a grouping rule
#     and a style rule, each refusal's exception and message, and each change as the next
#     rendering's styles show it;
#   cssom-adopt.html: new CSSStyleSheet() and its options, replace() and replaceSync() (@import
#     refused, with Chromium's warning), adoptedStyleSheets of a document and of shadow trees
#     (declarative ones among them) assigned, pushed, spliced and set by index, each refusal,
#     the order sheets apply in, a sheet adopted by two trees, a frame's sheet refused;
#   cssom-decl.html: CSSStyleDeclaration, a rule's and an element's: getPropertyValue,
#     getPropertyPriority, setProperty (important), removeProperty, cssText, length, item(),
#     custom properties, values and shorthands as Chromium writes them, an element's style
#     attribute after each change;
#   cssom-styletype.html: a style element of another type than CSS's (Less's text/less) no sheet
#     until its type is CSS's, a style's media set by script, a style's disabled (its sheet's
#     flag) and a link's (its attribute: no sheet then), as the next rendering's styles show them;
#   cssom-nesting.html: nested rules (CSS Nesting 1, PLAN.md 12bd): their selectors and blocks
#     written back, insertRule in style rules, @scope and grouping rules, each refusal's, the
#     changes a script makes to them as the next styles show them, & and :scope in querySelector;
#   media-query.html: 907 media queries (src/css/media.c; PLAN.md 12bt): each one's text as matchMedia's
#     .media writes it and whether it holds, and whether a sheet's @media of it gave its rule;
#   pseudo-classes.html, pseudo-more.html, pseudo-checks.html: which elements each pseudo-class (src/css/pseudo.c)
#     holds of, in querySelectorAll and in a sheet, before and after scripts change what it asks, its specificity,
#     and what is no selector, with the message querySelector, matches and closest throw;
#   pseudo-names.html: which of 208 names are a pseudo-class's or a pseudo-element's, with an argument and without;
#   css-math.html: CSS Values 4's math functions in 25 properties (src/css/cssmath.c): how each is written, and computed,
#     set by a script and given by a rule.
# Then the boxes of a page whose sheets its script changes (cssom-apply.html) are held to
# Chromium's by tests/integ/boxes.sh (tests/pages/cssom-apply.chromium).
AMB_ROOT=$(cd "$(dirname "$0")/../.." && pwd)
work=$(mktemp -d "${TMPDIR:-/tmp}/amb-scssom.XXXXXX")
export AMB_WORK=$work
amb() { sh "$AMB_ROOT/bin/ambitious" "$@" < /dev/null 2>&1 | sed "s|$AMB_ROOT|ROOT|g"; }
pages="$AMB_ROOT/tests/pages"
# a page's console as Chromium's is written: its messages, then its uncaught errors
console() { amb script "$1" > "$work/s.txt"; sed -n -e 's/^console [a-z]* *\[[0-9]*\] //p' "$work/s.txt"; sed -n -e 's/^error *[a-z]* *\[[0-9]*\] /error: /p' "$work/s.txt"; }
for p in cssom-sheets cssom-rules cssom-text cssom-edit cssom-adopt cssom-decl cssom-styletype cssom-nesting media-query pseudo-classes pseudo-more pseudo-names pseudo-checks css-math; do
  echo "-- the $p page's console, against Chromium's:"
  console "$pages/$p.html" > "$work/c.txt"
  if cmp -s "$pages/$p.chromium" "$work/c.txt"; then echo "the same $(wc -l < "$work/c.txt" | tr -d ' ') lines"
  else diff "$pages/$p.chromium" "$work/c.txt"; fi
done
rm -rf "$work"
