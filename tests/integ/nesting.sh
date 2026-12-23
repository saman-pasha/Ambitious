#!/bin/sh
# tests/integ/nesting.sh -- nested rules (CSS Nesting 1, PLAN.md 12bd) as the reasoner has them,
# over tests/pages/nesting-page.html: a value explained by the nested rule that gave it, named by
# the selector it stands for and the way it is written; a grouping rule's declarations in a style
# rule; what lost, and at which step; each nested rule's path; the @scope of a rule and its match's
# distance; the diagnostics' words for a nested rule; and of hosts in slots (nesting-host.html) which
# tree's rules lost to which. The values themselves are held to Chromium's by tests/integ/cssref.sh
# (nesting, nesting-decls, nesting-shadow, nesting-host and the others), the page's boxes and drawing
# by boxes.sh and paintref.sh, the rules' reading by scripts by script-cssom.sh (cssom-nesting).
AMB_ROOT=$(cd "$(dirname "$0")/../.." && pwd)
work=$(mktemp -d "${TMPDIR:-/tmp}/amb-nesting.XXXXXX")
export AMB_WORK=$work
page="$AMB_ROOT/tests/pages/nesting-page.html"
amb() { sh "$AMB_ROOT/bin/ambitious" "$@"; }
echo "-- values nested rules gave, each named by its selector and its path:"
amb query "$page" "member(I-P, [n1-background_color, n2-opacity, n2-margin_left, i2-background_color, i3-margin_top, p1-padding_top, t2-background_color, c3-background_color, t3-font_weight]), dom_attr(N, id, I), css_explain(N, P, X)"
echo "-- a grouping rule's declarations in a style rule: of its selector, met or not:"
amb query "$page" "dom_attr(N, id, main), member(P, [grid_template_columns, row_gap]), css_explain(N, P, X)"
amb query "$page" "member(I, [f1, f2]), dom_attr(N, id, I), css_explain(N, text_align, X)"
echo "-- what lost the third card's title its weight, and the even item its border's colour:"
amb query "$page" "member(I-P, [t3-font_weight, i2-border_left_color]), dom_attr(N, id, I), css_lost(N, P, D, Why), css_decl(D, R, _, Written, _), css_rule_path(R, Path)"
echo "-- the nested rules of the navigation, what each stands for and as it is written:"
amb query "$page" "css_rule_nest(R, _), css_rule(R, _, Selector, Specificity, _), css_rule_path(R, Path), memberchk(nav, Path)"
echo "-- the scoped rules, and how far their matches' roots are:"
amb query "$page" "css_rule_scope(R, C), css_scope(C, Start, Limits, _, _), css_rule(R, _, S, _, _), css_match_proximity(N, R, Far), dom_attr(N, id, I)"
echo "-- the diagnostics of the page's rules:"
amb advise "$page" | grep -E 'unused_rule|container_unmet'
echo "-- hosts in slots: the slot's tree wins over the host's own, and loses when the two are important:"
amb query "$AMB_ROOT/tests/pages/nesting-host.html" "member(I, [f, m]), dom_attr(N, id, I), css_lost(N, P, D, Why), css_decl(D, R, _, Written, _), css_rule(R, _, Selector, _, _)"
rm -rf "$work"
