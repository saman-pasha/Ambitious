/* src/css/css.c -- the CSS module (contracts/css.pl): style sheets parsed,
   selectors matched against the DOM, the cascade run, and each element's
   computed values kept with where they came from; and the module's generated
   implementation.

   A fetched sheet is decoded from its encoding (CSS Syntax 3, 3.2: its byte order
   mark's, its Content-Type's charset, its @charset, else its document's or its
   importing sheet's), and its URLs' queries are written in that encoding, a style
   element's in its document's (the URL standard's encoding argument).

   Parsing has CSS Syntax 3's shapes: comments, strings, the top level's <!-- and
   -->, at-rules (an @media whose query holds of the viewport and the reader's
   settings, by src/css/media.c, an @supports
   whose condition does, @layer, an @import fetched through the loader,
   @font-face, @keyframes, @property, @scope, @container and @counter-style are
   read; every other at-rule skipped), style rules, declarations with
   !important. The 106
   longhands of css_pdefs are read, each by its grammar: keywords, lengths and
   percentages, colours, numbers, and the values kept as their text (track
   lists, grid lines and areas, images and gradients, shadows, transforms, content,
   counters, quotes), each checked by a reader of its own. A shorthand is
   expanded into its longhands (css_shorts: margin, padding, inset, the border
   shorthands and border-radius, outline, font, background's layers,
   list-style, text-decoration, overflow, flex, flex-flow, gap, place-*,
   grid-row, grid-column, grid-area, grid-template, and CSS Logical 1's of an
   axis or a side). A value a property does not take drops its declaration, as
   CSS has it. CSS Logical 1's flow-relative properties (margin-block-start,
   inline-size, ...; Chromium's old -webkit- names of them) are declarations'
   alone: the cascade takes each for the physical property the element's
   writing-mode and direction make it, in its place in the cascade's order.

   Values: px and the absolute units, em, ex and ch (half an em), rem (the
   root's font size), the viewport's units against the reader's viewport (800 x 600
   over the zoom: css_set_env, which also gives the default font size and the
   prefers-color-scheme and prefers-reduced-motion media features); calc(), min(),
   max() and clamp() over them, reckoned once the font is known, a percentage
   kept beside px for layout (under min(), max() and clamp(), the expression
   kept as text, its lengths made px). Custom properties (--name) are
   inherited, their var()s replaced at computed-value time: a cycle, or a var()
   of nothing with no fallback, makes a value invalid at computed-value time,
   and its property is then unset. The container units (cqw, cqh, cqi, cqb,
   cqmin, cqmax) are reckoned when a style is made, against the content box of
   the nearest ancestor container of each axis whose size layout gave (an
   element's own pseudo-elements count it), else the small viewport's.

   Container queries (CSS Conditional 5, 6): container-type (normal, size,
   inline-size; scroll-state read, not answered), container-name and the
   container shorthand computed as Chromium computes them. An @container's rules
   are matched as any rule is, each knowing its query (cquery); where its
   condition does not hold for an element, the match is kept, unmet, and not
   applied. A condition (size features in plain, boolean and range syntax: width,
   height, inline-size, block-size, aspect-ratio, orientation; and, or, not; em
   in it the container's; style() over custom properties) asks the nearest
   ancestor of the name it gives whose type gives the axes it needs; a container
   whose size layout has not given answers unknown, which is false. The cascade
   cannot know a size, so it answers what it can (style queries; a size query
   false), keeps its state (css_cq) and lets layout ask again: at each container
   it sizes, layout calls css_container_restyle, which makes the container's
   subtree's styles again from the kept matches, with its size known, before
   layout lays the subtree out (src/css/css.h; PLAN.md 12s). Not done:
   scroll-state() queries (unknown); a container unit inside a query is the
   small viewport's, where Chromium takes the query container's own container's;
   container units in a @keyframes keyframe are not reckoned.

   Counter styles (CSS Counter Styles 3): @counter-style rules kept (cstyle) and
   the predefined styles Chromium has (css_cs_ua), each value written by its
   system's algorithm (css_counter_text), for list markers and counter(). Not
   done: a pad counts code points, combining marks left out, where Chromium
   counts grapheme clusters.

   Selectors 4: type, universal, #id, .class, [a], [a=v], [a~=v], [a|=v],
   [a^=v], [a$=v], [a*=v] (their i and s flags; HTML's attributes whose values
   compare without case), :first-child, :last-child,
   :only-child, :first-of-type, :last-of-type, :only-of-type, :nth-child(),
   :nth-last-child(), :nth-of-type(), :nth-last-of-type(), :not(), :is(),
   :where(), :has() (its relative selectors over the subject's descendants, for
   ' ' and >, or its later siblings and theirs, for + and ~), :root, :empty, :link, :any-link, :checked,
   :disabled, :enabled; the combinators ' ', >, + and ~. The pseudo-classes of
   state read the page's state (css_set_state; the command's --hover, --focus and
   --active): :hover and :active hold of the element in that state and its
   ancestors, :focus and :focus-visible of the focused element, :focus-within of
   it and its ancestors, :target of the element the URL's fragment names; a page
   at rest has none of these, and :visited holds of nothing (no history is read).
   :not(), :is(), :where() and :has() nest at most 16 deep, and one match tests at
   most 4096 compounds: past either, the selector matches nothing.

   Pseudo-elements: ::before, ::after, ::first-line and ::first-letter (CSS 2's
   single colon too), ::marker and ::placeholder. A rule whose subject ends in one
   is matched as its element is, and makes a style under the element's
   (css_pseudo_style_of): a ::before's or an ::after's only when its content is
   something, as only then is it generated.

   The cascade (Cascade 4): origin and importance, element-attached style over
   rules, specificity, order of appearance; then inheritance and initial
   values. Presentational hints (HTML 15.3: bgcolor, text, color, size, width,
   height, align (an image's left or right a float), a table's border and cellspacing, a cell's nowrap; dir,
   as Chromium maps it; an img's, a video's, a canvas's and an image input's width and height together an
   aspect-ratio of auto and theirs) are author rules of specificity 0 before
   every other author rule; so are an SVG element's presentation attributes (SVG 2, 6.6: its
   painting properties, opacity, color, display, visibility, the font's, overflow, ...; a
   bare number a length's px) and the outermost svg element's width and height. SVG's
   properties are longhands as the others are: fill and stroke kept as their text (none and
   currentcolor keywords, currentcolor each element's own colour), their opacities, the
   stroke's width, caps, joins, miter limit, dash array and offset, the fill and clip rules,
   stop-color and stop-opacity, clip-path (none or url()), text-anchor; marker-start, -mid and -end (none or url(), the
   marker shorthand setting the three), paint-order, mask-type, vector-effect,
   dominant-baseline, flood-color and flood-opacity, color-interpolation-filters, lighting-color, color-interpolation,
   and the geometry properties (cx, cy,
   r, rx, ry, x, y; d as path()), which src/paint/svg.c reads over the attributes when a rule declares them; filter
   is a presentation attribute too, and so is mask, CSS Masking's shorthand of mask-image (none, or
   its layers: url()s, a mask element's among them, and gradients), -position, -size, -repeat,
   -origin, -clip, -composite and -mode, each a list (their -webkit- names Chromium's aliases).
   A computed value is as each property's spec has
   it: lengths px, percentages kept for layout, currentcolor the colour, a
   border's width 0 under style none, border-spacing's lengths whole px (Blink
   keeps a short each), display blockified for a float, an
   absolute box, the root and a flex or grid item. Two differ from Chromium's:
   an outline's width under style none is kept (as Chromium keeps it), and a
   computed font family is the family drawn with -- a generic one, or the first
   the list names that the module knows the kind of.

   Quirks mode (the document's mode, which the HTML parser keeps on the document; the
   Quirks Mode Standard, as Chromium has it): the user agent's sheet's quirks additions
   (a table resets the text's properties, its colour the body's; a text field's and a
   textarea's box-sizing border-box; a form's bottom margin; a floated image's 3px), the
   hashless colours and unitless lengths of an author sheet or a style attribute for the
   properties that take them (css_quirky), class and id selectors without ASCII case,
   and :hover or :active alone holding of links alone. Limited-quirks mode changes
   nothing here (its quirk is layout's).

   Shadow trees (CSS Scoping 1, CSS Shadow Parts 1; PLAN.md 12z): the cascade styles the
   flat tree's elements (src/dom/dom.h), each under its parent there, which it inherits from;
   a host's child no slot takes has no style. A shadow tree's style elements and links make
   sheets of its tree, whose rules match its elements alone, their combinators going up to
   its featureless host; :host, :host() and :host-context() rules match the host, ::slotted()
   ones an element assigned to the tree's slots, ::part() ones an element of a host's tree
   by its part names (and exportparts). A sheet's depth (its tree's) is its encapsulation
   context, ranked after origin and importance, before the style attribute: the outer wins a
   normal declaration, the inner an important one (Cascade 5, 6.1). A tree's cascade layers are
   its own, and so are the names its sheets give (3.4): an animation-name's @keyframes are those
   of the tree it was declared in, a counter style's those of that tree or of one about it; its
   @font-face and @property are read past, as Chromium reads them.

   Nesting (CSS Nesting 1; src/css/nesting.c): a style rule's block is its own first
   declarations, then rules nested in it and declarations among them, in grouping rules or not
   (css_block). Each complex selector of a nested rule is a rule record of its own, its selector
   the one that says alone what it matches (the parent's written for its &), its place as written
   beside it (cnest) for the reasoner; declarations after a nested rule are rules of the parent's
   selectors at their place in the order of appearance. An @scope's rules keep their scope (cscope:
   its roots' and limits' selectors, the scope it is in, the root of one that names none), and a
   match its root's distance.

   Speed (PLAN.md 11): the user agent's sheet is read once a process
   (css_ua_load); names and keywords are found by hash; elements under one
   parent style start from that style's template of inherited and initial
   values, so only the declarations that won are computed. The DOM is read
   through its fields, never changed. */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include <vector.pl>
#include <amb.pl>

amb_interface(dom);
amb_interface(net);
amb_implementation(css);
#include "css.h"
#include "tableattr.h"
#include "../dom/dom.h"
#include "../net/url.h"
#include "../net/ask.h"
#include "cssom.h"
#include "cssom_int.h"
#include "cssmath.h"
#include "nesting.h"
#include "media.h"
<<<<<<< HEAD
#include "match.h"
=======
#include "measure.h"
>>>>>>> main

/* the HTML module's encodings (src/html/encoding.h, whose own declarations need the DOM's and
   HTML's interfaces): the one a label names (-1 none), and a decoder into UTF-8 */
int html_enc_of_label(const char *label, size_t n);
size_t html_decode(int enc, const char *src, size_t n, vector<char> *out);

/* the reader's settings the cascade reads (css_set_env, from the profile's preferences):
   the viewport media queries and the viewport units read, in CSS px (the window over
   the zoom); the default font size (medium, font-size's initial value, rem's at the root,
   a media query's em); prefers-color-scheme and prefers-reduced-motion */
static double css_view_w = 800.0, css_view_h = 600.0, css_font_px = 16.0;
static int css_pref_dark = 0, css_pref_reduce = 0;
/* the screen in CSS px, and the device's px to one of them (css_set_screen) */
static double css_screen_w = 800.0, css_screen_h = 600.0, css_screen_dppx = 1.0;
/* scripting (Media Queries 5, 7.1): whether the page's scripts run; they do, as Chromium's */
static int css_scripting = 1;
/* the document's mode, as a cascade has it (contracts/dom.pl's document_mode; the Quirks Mode
   Standard): css_quirks, the document is in quirks mode, so that class and id selectors and the
   rules' keys compare without ASCII case; css_quirk_read, an author sheet or a style attribute of
   such a document is being read, its hashless colours and unitless lengths taken (css_quirky);
   css_quirk_ua, the quirks sheet is, its -internal-quirk-inherit taken */
static int css_quirks, css_quirk_read, css_quirk_ua;
/* the declaration being read may be quirky (css_expand sets it; see the quirky values below) */
static int css_quirk_now;
/* sheets read, ever: the counter styles read for a store (css_cs_get's cache) are as the sheets were when it read them */
static uint32_t css_sheets_read;
void css_set_scripting(int on) { css_scripting = on != 0; }
#define CSS_VIEWPORT_W css_view_w
#define CSS_VIEWPORT_H css_view_h

void css_set_env(double view_w, double view_h, double font_size, int dark, int reduced_motion) {
    css_view_w = view_w > 0 ? view_w : 800.0;
    css_view_h = view_h > 0 ? view_h : 600.0;
    css_font_px = font_size > 0 ? font_size : 16.0;
    css_pref_dark = dark != 0;
    css_pref_reduce = reduced_motion != 0;
}
void css_set_screen(double w, double h, double dppx) {
    css_screen_w = w > 0 ? w : 800.0;
    css_screen_h = h > 0 ? h : 600.0;
    css_screen_dppx = dppx > 0 ? dppx : 1.0;
}
/* a selector's functional pseudo-classes nest at most so deep, and one match of an
   element against a selector tests so many compounds as it is read; a rule one of whose
   matches needs more has them made with what they find kept (src/css/match.c), each of at most
   CSS_MATCH_BUDGET tests, and past those of the CSS_MATCH_MORE the cascade has for all of them: a
   selector made to backtrack without end matches nothing, and costs no more. A rule whose selector is
   longer than CSS_MATCH_LONG, or one its @scopes have, is made so from the first, for each test of it
   would read the text again (a list of a hundred selectors, in each rule nested in its rule) */
#define CSS_MAX_NESTING 16
#define CSS_MATCH_LIGHT 256
#define CSS_MATCH_LONG 512
/* a name in a selector longer than this has its end kept by a heavy match */
#define CSS_NAME_LONG 64
#define CSS_MATCH_BUDGET 4096
#define CSS_MATCH_MORE (1 << 22)

/* ---- the user agent's style sheet: the HTML Standard's rendering section (15.3), abridged; its margins and paddings
   flow-relative, as Chromium's html.css has them (a vertical page's paragraphs spaced along its block axis) ---- */
static const char css_ua_sheet[] =
    "area, base, basefont, datalist, head, link, meta, noembed, noframes, param, rp, script, style, template, title { display: none }\n"
    "[hidden] { display: none }\n"
    "@media (scripting: enabled) { noscript { display: none !important } }\n"
    "html, body { display: block }\n"
    "body { margin: 8px }\n"
    "address, blockquote, center, dialog, div, figure, figcaption, footer, form, header, hr, legend, listing, main, p, plaintext, pre, search, xmp { display: block; unicode-bidi: isolate }\n"
    "blockquote, figure, listing, p, plaintext, pre, xmp { margin-block-start: 1em; margin-block-end: 1em }\n"
    "blockquote, figure { margin-inline-start: 40px; margin-inline-end: 40px }\n"
    "address { font-style: italic }\n"
    "listing, plaintext, pre, xmp { white-space: pre }\n"
    "code, kbd, listing, plaintext, pre, samp, tt, xmp { font-family: monospace }\n"
    "center { text-align: center }\n"
    "cite, dfn, em, i, var { font-style: italic }\n"
    "b, strong { font-weight: bolder }\n"
    "small { font-size: smaller }\n"
    "sub { vertical-align: sub; font-size: smaller; line-height: normal }\n"
    "sup { vertical-align: super; font-size: smaller; line-height: normal }\n"
    "big { font-size: larger }\n"
    "s, strike, del { text-decoration: line-through }\n"
    "u, ins { text-decoration: underline }\n"
    "mark { background-color: Mark; color: MarkText }\n"
    "nobr { white-space: nowrap }\n"
    ":link { color: LinkText; text-decoration: underline }\n"
    "article, aside, h1, h2, h3, h4, h5, h6, hgroup, nav, section { display: block }\n"
    "h1 { margin-block-start: 0.67em; margin-block-end: 0.67em; font-size: 2em }\n"
    "h2 { margin-block-start: 0.83em; margin-block-end: 0.83em; font-size: 1.5em }\n"
    "h3 { margin-block-start: 1em; margin-block-end: 1em; font-size: 1.17em }\n"
    "h4 { margin-block-start: 1.33em; margin-block-end: 1.33em; font-size: 1em }\n"
    "h5 { margin-block-start: 1.67em; margin-block-end: 1.67em; font-size: 0.83em }\n"
    "h6 { margin-block-start: 2.33em; margin-block-end: 2.33em; font-size: 0.67em }\n"
    "h1, h2, h3, h4, h5, h6 { font-weight: bold }\n"
    "dir, dd, dl, dt, menu, ol, ul { display: block }\n"
    "li { display: list-item }\n"
    "dir, dl, menu, ol, ul { margin-block-start: 1em; margin-block-end: 1em }\n"
    ":is(dir, dl, menu, ol, ul) :is(dir, dl, menu, ol, ul) { margin-block-start: 0; margin-block-end: 0 }\n"
    "dd { margin-inline-start: 40px }\n"
    "dir, menu, ol, ul { padding-inline-start: 40px }\n"
    "ol { list-style-type: decimal }\n"
    "dir, menu, ul { list-style-type: disc }\n"
    ":is(dir, menu, ol, ul) :is(dir, menu, ul) { list-style-type: circle }\n"
    ":is(dir, menu, ol, ul) :is(dir, menu, ol, ul) :is(dir, menu, ul) { list-style-type: square }\n"
    "table { display: table; border-collapse: separate; border-spacing: 2px; box-sizing: border-box; text-indent: initial }\n"
    "caption { display: table-caption; text-align: center }\n"
    "colgroup { display: table-column-group }\n"
    "col { display: table-column }\n"
    "thead { display: table-header-group }\n"
    "tbody { display: table-row-group }\n"
    "tfoot { display: table-footer-group }\n"
    "tr { display: table-row }\n"
    "td, th { display: table-cell; padding: 1px }\n"
    "thead, tbody, tfoot, table > tr { vertical-align: middle }\n"
    "tr, td, th { vertical-align: inherit }\n"
    "thead, tbody, tfoot, tr { border-color: inherit }\n"
    "th { font-weight: bold; text-align: center }\n"
    "hr { color: gray; border-style: inset; border-width: 1px; margin-block-start: 0.5em; margin-inline-end: auto; margin-block-end: 0.5em; "
    "margin-inline-start: auto; overflow: hidden }\n"
    "fieldset { display: block; margin-inline-start: 2px; margin-inline-end: 2px; padding-block-start: 0.35em; padding-inline-end: 0.75em; "
    "padding-block-end: 0.625em; padding-inline-start: 0.75em; border: 2px groove ThreeDFace; min-width: min-content }\n"
    "legend { padding-inline-start: 2px; padding-inline-end: 2px }\n"
    "details, summary { display: block }\n"
    /* a details element's summary: a list item with its disclosure triangle inside (HTML 15.5.17, Chromium's sheet) */
    "details > summary:first-of-type { display: list-item; counter-increment: list-item 0; list-style: disclosure-closed inside }\n"
    "details[open] > summary:first-of-type { list-style-type: disclosure-open }\n"
    /* a closed details element shows its first summary alone (HTML 15.5.17; its text
       directly inside is layout's to pass over); a dialog without open is not drawn, and
       an open one is Chromium's box: absolutely positioned, centred, its own border and
       canvas (HTML 15.3.3) */
    "details:not([open]) > :not(summary:first-of-type) { display: none }\n"
    "dialog:not([open]) { display: none }\n"
    "dialog { position: absolute; left: 0; right: 0; width: fit-content; height: fit-content; margin: auto; border: solid; padding: 1em; background-color: Canvas; color: CanvasText }\n"
    /* the form controls: -webkit-small-control's font (13.333px Arial on Linux), their own spacing and alignment,
       and each kind's box, as Chromium's sheet gives them */
    "iframe { border: 2px inset }\n"
    "button, input, select, textarea { display: inline-block; appearance: auto; margin: 0; font: 13.333333px Arial; letter-spacing: normal; "
    "word-spacing: normal; line-height: normal; text-transform: none; text-indent: 0; text-shadow: none; text-align: start }\n"
    "input, textarea, select { padding: 1px 2px; border: 2px inset light-dark(#767676, #858585); color: FieldText; background-color: Field }\n"
    "textarea { font-family: monospace; padding: 2px; border: 1px solid light-dark(#767676, #858585); white-space: pre-wrap; overflow-wrap: break-word }\n"
    "input[type=date i], input[type=datetime-local i], input[type=month i], input[type=time i], input[type=week i] { font-family: monospace; padding: 0 0 0 1px }\n"
    "button, input[type=button i], input[type=submit i], input[type=reset i] { padding: 1px 6px; border: 2px outset ButtonBorder; "
    "color: ButtonText; background-color: ButtonFace; text-align: center; box-sizing: border-box }\n"
    "select { padding: 0; border: 1px solid light-dark(#767676, #858585); background-color: ButtonFace; box-sizing: border-box }\n"
    "select[multiple], select[size] { background-color: Field }\n"
    "input[type=checkbox i] { margin: 3px 3px 3px 4px; padding: 0; border: 0; box-sizing: border-box; background-color: transparent }\n"
    "input[type=radio i] { margin: 3px 3px 0 5px; padding: 0; border: 0; box-sizing: border-box; background-color: transparent }\n"
    "input[type=range i] { margin: 2px; padding: 0; border: 0; color: #9d968e }\n"
    "input[type=color i] { width: 50px; height: 27px; padding: 1px 2px; border: 1px solid ButtonBorder; box-sizing: border-box; background-color: ButtonFace }\n"
    "input[type=file i], input[type=image i] { padding: 0; border: 0; background-color: transparent }\n"
    "input[type=file i] { color: inherit; white-space: pre }\n"
    "progress { display: inline-block; box-sizing: border-box; width: 10em; height: 1em; vertical-align: -0.2em; appearance: auto }\n"
    "meter { display: inline-block; box-sizing: border-box; width: 5em; height: 1em; vertical-align: -0.2em; appearance: auto }\n"
    /* a disabled control's colours, as Chromium's sheet gives them (measured in both schemes) */
    "input:disabled, textarea:disabled { color: light-dark(#545454, #aaaaaa); background-color: light-dark(rgba(239, 239, 239, 0.3), "
    "rgba(59, 59, 59, 0.3)); border-color: rgba(118, 118, 118, 0.3) }\n"
    "select:disabled { color: light-dark(#808080, #aaaaaa); border-color: rgba(118, 118, 118, 0.3); opacity: 0.7 }\n"
    "button:disabled, input[type=button i]:disabled, input[type=submit i]:disabled, input[type=reset i]:disabled, "
    "input[type=color i]:disabled { color: light-dark(rgba(16, 16, 16, 0.3), rgba(255, 255, 255, 0.3)); background-color: "
    "light-dark(rgba(239, 239, 239, 0.3), rgba(19, 1, 1, 0.3)); border-color: light-dark(rgba(118, 118, 118, 0.3), rgba(195, 195, 195, 0.3)) }\n"
    "input[type=checkbox i]:disabled, input[type=radio i]:disabled { background-color: transparent; border-color: currentcolor }\n"
    "input[type=range i]:disabled { color: #c5c5c5; background-color: transparent }\n"
    "input[type=file i]:disabled, input[type=image i]:disabled { background-color: transparent }\n"
    "q::before { content: open-quote }\n"
    "q::after { content: close-quote }\n"
    "input::placeholder, textarea::placeholder { color: #757575 }\n"
    "bdi, output { unicode-bidi: isolate }\n"
    "bdo { unicode-bidi: bidi-override }\n"
    /* a slot is no box of its own: its assigned nodes (or its fallback) are laid out in its place (HTML 15.3.1) */
    "slot { display: contents }\n";

/* the user agent's sheet's additions in quirks mode (HTML 15.3's quirks rules, as Chromium's
   quirks.css has them, measured): a floated image's margin, a table that resets the text's
   properties its ancestors give it (its colour the body's: -internal-quirk-inherit), a text
   field sized by its border box, a form's bottom margin */
static const char css_ua_quirks_sheet[] =
    "img[align=left i] { margin-right: 3px }\n"
    "img[align=right i] { margin-left: 3px }\n"
    "table { white-space: normal; line-height: normal; font-weight: normal; font-size: medium; font-style: normal; "
    "color: -internal-quirk-inherit; text-align: start }\n"
    "input:not([type=image i]), textarea { box-sizing: border-box }\n"
    "form { margin-bottom: 1em }\n";

/* ---- reading text ---- */

/* what a byte is to the scans of a text (each byte of a sheet is asked several times): a name's character, white space, what
   may begin a name, and what a scan stops at: a bracket, a quote or a backslash (a block's end); those that open one and a
   comma (a list's); what parts a selector's compounds or may hold it; what a comment may begin with or stand in; what ends a
   declaration or may hold its end */
enum { CSS_B_NAME = 1, CSS_B_WS = 2, CSS_B_START = 4, CSS_B_BLOCK = 8, CSS_B_LIST = 16, CSS_B_PART = 32, CSS_B_TEXT = 64, CSS_B_DECL = 128 };
static const uint8_t css_scan[256] = {
    ['a' ... 'z'] = CSS_B_NAME | CSS_B_START, ['A' ... 'Z'] = CSS_B_NAME | CSS_B_START, ['_'] = CSS_B_NAME | CSS_B_START,
    [128 ... 255] = CSS_B_NAME | CSS_B_START, ['0' ... '9'] = CSS_B_NAME, ['-'] = CSS_B_NAME,
    [' '] = CSS_B_WS | CSS_B_PART, ['\t'] = CSS_B_WS | CSS_B_PART, ['\n'] = CSS_B_WS | CSS_B_PART, ['\r'] = CSS_B_WS | CSS_B_PART,
    ['\f'] = CSS_B_WS | CSS_B_PART, ['>'] = CSS_B_PART, ['+'] = CSS_B_PART, ['~'] = CSS_B_PART, [','] = CSS_B_LIST, ['/'] = CSS_B_TEXT,
    ['"'] = CSS_B_BLOCK | CSS_B_LIST | CSS_B_TEXT | CSS_B_DECL, ['\''] = CSS_B_BLOCK | CSS_B_LIST | CSS_B_TEXT | CSS_B_DECL,
    ['\\'] = CSS_B_BLOCK | CSS_B_LIST | CSS_B_PART | CSS_B_DECL, ['('] = CSS_B_BLOCK | CSS_B_LIST | CSS_B_PART | CSS_B_TEXT | CSS_B_DECL,
    ['['] = CSS_B_BLOCK | CSS_B_LIST | CSS_B_PART | CSS_B_DECL, [')'] = CSS_B_BLOCK, [']'] = CSS_B_BLOCK, ['{'] = CSS_B_BLOCK | CSS_B_DECL,
    ['}'] = CSS_B_BLOCK, [';'] = CSS_B_DECL,
};
static int css_ws(char c) { return (css_scan[(unsigned char)c] & CSS_B_WS) != 0; }
static char css_lower(char c) { return c >= 'A' && c <= 'Z' ? (char)(c + 32) : c; }
static int css_namechar(char c) { return css_scan[(unsigned char)c] & CSS_B_NAME; }
static size_t css_skip_ws(const char *s, size_t n, size_t i) { while (i < n && css_ws(s[i])) i++; return i; }
/* a hex digit's value, or -1 */
static int css_hex(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    c = css_lower(c);
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}
/* past the escape whose backslash is at i (CSS Syntax 3, 4.3.7): a character, or up to six hex digits and a white space (a
   line's end of two characters one) */
static size_t css_escape_end(const char *s, size_t n, size_t i) {
    i++;
    if (i >= n) return n;
    if (css_hex(s[i]) < 0) return i + 1;
    for (int k = 0; k < 6 && i < n && css_hex(s[i]) >= 0; k++) i++;
    if (i + 1 < n && s[i] == '\r' && s[i + 1] == '\n') return i + 2;
    return i < n && css_ws(s[i]) ? i + 1 : i;
}
/* past the name at i: a name's characters, its escapes among them */
static size_t css_name_end(const char *s, size_t n, size_t i) {
    for (;;) {
        while (i < n && css_namechar(s[i])) i++;
        if (i >= n || s[i] != '\\') return i;
        i = css_escape_end(s, n, i);
    }
}
/* a name's (or a string's) text with its escapes read, in UTF-8, into out: its length, or cap when it holds no more */
static size_t css_unescape(const char *s, size_t n, char *out, size_t cap) {
    size_t k = 0;
    for (size_t i = 0; i < n;) {
        if (k + 4 >= cap) return cap;
        if (s[i] != '\\') { out[k++] = s[i++]; continue; }
        size_t e = css_escape_end(s, n, i);
        if (i + 1 < n && css_hex(s[i + 1]) >= 0) {
            uint32_t cp = 0;
            for (size_t q = i + 1; q < e && css_hex(s[q]) >= 0; q++) cp = cp * 16 + (uint32_t)css_hex(s[q]);
            if (cp == 0 || cp > 0x10ffff || (cp >= 0xd800 && cp < 0xe000)) cp = 0xfffd;
            if (cp < 0x80) out[k++] = (char)cp;
            else if (cp < 0x800) { out[k++] = (char)(0xc0 | cp >> 6); out[k++] = (char)(0x80 | (cp & 63)); }
            else if (cp < 0x10000) { out[k++] = (char)(0xe0 | cp >> 12); out[k++] = (char)(0x80 | (cp >> 6 & 63)); out[k++] = (char)(0x80 | (cp & 63)); }
            else { out[k++] = (char)(0xf0 | cp >> 18); out[k++] = (char)(0x80 | (cp >> 12 & 63)); out[k++] = (char)(0x80 | (cp >> 6 & 63)); out[k++] = (char)(0x80 | (cp & 63)); }
        } else if (i + 1 < n) out[k++] = s[i + 1];
        i = e;
    }
    return k;
}
static int css_eq_ci(const char *s, size_t n, const char *w) {
    size_t k = strlen(w);
    if (n != k) return 0;
    for (size_t i = 0; i < k; i++) if (css_lower(s[i]) != w[i]) return 0;
    return 1;
}
static int css_bytes_eq(const char *a, const char *b, size_t n, int ci) {
    for (size_t i = 0; i < n; i++) if (ci ? css_lower(a[i]) != css_lower(b[i]) : a[i] != b[i]) return 0;
    return 1;
}
/* the word w is one of the list l's words, which one space separates */
static int css_word_in(const char *w, const char *l) {
    size_t wn = strlen(w), n = strlen(l), i = 0;
    while (i < n) {
        size_t b = i;
        while (i < n && l[i] != ' ') i++;
        if (i - b == wn && memcmp(l + b, w, wn) == 0) return 1;
        i++;
    }
    return 0;
}
/* the closing quote of the string that begins at i, or the line's end that ends a bad one (CSS Syntax 3, 4.3.5); or n */
static size_t css_string_end(const char *s, size_t n, size_t i) {
    char q = s[i];
    for (i++; i < n; i++) {
        char c = s[i];
        if (!(css_scan[(unsigned char)c] & (CSS_B_BLOCK | CSS_B_WS))) continue;
        if (c == q || c == '\n' || c == '\r' || c == '\f') return i;
        if (c == '\\') i += i + 2 < n && s[i + 1] == '\r' && s[i + 2] == '\n' ? 2 : 1;
    }
    return n;
}
/* the ( at i opens an unquoted url(), whose text no quote, bracket or comment in it parts (CSS Syntax 3, 4.3.6) */
static int css_url_at(const char *s, size_t n, size_t i) {
    if (i < 3 || css_lower(s[i - 1]) != 'l' || css_lower(s[i - 2]) != 'r' || css_lower(s[i - 3]) != 'u' || (i > 3 && css_namechar(s[i - 4]))) return 0;
    i = css_skip_ws(s, n, i + 1);
    return i < n && s[i] != '"' && s[i] != '\'';
}
/* the ) that ends such a one, from i; or n */
static size_t css_url_end(const char *s, size_t n, size_t i) {
    while (i < n && s[i] != ')') i += s[i] == '\\' ? 2 : 1;
    return i < n ? i : n;
}
/* css_block_end of a block that stands in one of another kind, from its open at i. st: the blocks open around the innermost
   one's kind, each by what closes it and how many of its kind stand in each other */
static size_t css_block_in(const char *s, size_t n, size_t i) {
    char st[64], close = 0;
    uint32_t held[64], depth = 0;
    int k = 0;
    for (; i < n; i++) {
        char c = s[i], shut = 0;
        if (!(css_scan[(unsigned char)c] & CSS_B_BLOCK)) continue;
        if (c == '{') shut = '}';
        else if (c == '[') shut = ']';
        else if (c == '(' && !css_url_at(s, n, i)) shut = ')';
        else if (c == '(') { i = css_url_end(s, n, i); if (i >= n) return n; }
        else if (c == '"' || c == '\'') { i = css_string_end(s, n, i); if (i >= n) return n; }
        else if (c == '\\') i++;
        else if (c == close && --depth == 0) {
            if (k == 1) return i;
            k--;
            close = st[k];
            depth = held[k];
        }
        if (!shut) continue;
        if (shut == close) { depth++; continue; }
        if (k == 64) return n;
        st[k] = close;
        held[k] = depth;
        k++;
        close = shut;
        depth = 1;
    }
    return n;
}
/* the close that matches the open at i, past strings, url()s and the blocks in it; or n. A bracket within another's block
   ends only by its own close (CSS Syntax 3, 5.4.8): one left open holds all that follows, and a close alone is text */
static size_t css_block_end(const char *s, size_t n, size_t i, char open, char close) {
    uint32_t depth = 0;
    for (; i < n; i++) {
        char c = s[i];
        if (!(css_scan[(unsigned char)c] & CSS_B_BLOCK)) continue;
        if (c == close) { if (--depth == 0) return i; }
        else if (c == '(' && css_url_at(s, n, i)) {
            i = css_url_end(s, n, i);
            if (i >= n || depth == 0) return i;
        } else if (c == open) depth++;
        else if (c == '"' || c == '\'') { i = css_string_end(s, n, i); if (i >= n) return n; }
        else if (c == '\\') i++;
        else if (c == '(' || c == '[' || c == '{') { i = css_block_in(s, n, i); if (i >= n) return n; }
    }
    return n;
}
/* the next comma at the top level of s from i, or n */
static size_t css_comma(const char *s, size_t n, size_t i) {
    for (; i < n; i++) {
        char c = s[i];
        if (!(css_scan[(unsigned char)c] & CSS_B_LIST)) continue;
        if (c == ',') return i;
        if (c == '"' || c == '\'') i = css_string_end(s, n, i);
        else if (c == '(') i = css_block_end(s, n, i, '(', ')');
        else if (c == '[') i = css_block_end(s, n, i, '[', ']');
        else i++;
        if (i >= n) return n;
    }
    return n;
}
/* past the comment whose slash is at i, and those right after it; or n */
static size_t css_comment_end(const char *s, size_t n, size_t i) {
    while (i + 1 < n && s[i] == '/' && s[i + 1] == '*') {
        i += 2;
        while (i + 1 < n && !(s[i] == '*' && s[i + 1] == '/')) i++;
        i = i + 2 < n ? i + 2 : n;
    }
    return i;
}
/* where the statement that s[i] is in ends: the { of its block, the ; or the } past it, or n; its comments and strings, and
   what its parentheses and brackets hold, are none of these */
static size_t css_statement_end(const char *s, size_t n, size_t i) {
    char st[64];                            /* the brackets open, each by what closes it */
    int k = 0;
    for (; i < n; i++) {
        char c = s[i];
        if (c == '/' && i + 1 < n && s[i + 1] == '*') { i = css_comment_end(s, n, i) - 1; continue; }
        if (!(css_scan[(unsigned char)c] & (CSS_B_BLOCK | CSS_B_DECL))) continue;
        if (c == '\\') i++;
        else if (c == '"' || c == '\'') i = css_string_end(s, n, i);
        else if (c == '(' && css_url_at(s, n, i)) i = css_url_end(s, n, i);
        else if (c == '(' || c == '[') { if (k < 64) st[k] = c == '(' ? ')' : ']'; k++; }
        else if (k > 0 && (k > 64 ? c == ')' || c == ']' : c == st[k - 1])) k--;
        else if (c == '}' || (k == 0 && (c == '{' || c == ';'))) return i;
    }
    return n;
}
/* the statement that comments are being taken out of: where it ends, and what a comment is in it (CSS_CM_*) */
typedef struct css_cstmt { size_t end; int as; } css_cstmt;
/* what a comment between two tokens is written as: a space; nothing, where selectors stand and what is on its two sides stays
   two tokens; one of no text there, that a parser of tokens reads (a name and another, of which no selector has two) */
enum { CSS_CM_SPACE, CSS_CM_NONE, CSS_CM_EMPTY };
/* whether the statement the text out ends in has selectors where a comment is: before a block a style rule's, of an at-rule an
   @scope's and an @layer's names past its own */
static int css_statement_selects(const vector<char> *out, int block) {
    size_t n = len(*out), k = n;
    const char *o = data(*out);
    while (k > 0 && o[k - 1] != '{' && o[k - 1] != '}' && o[k - 1] != ';') k--;
    while (k < n && css_ws(o[k])) k++;
    if (k >= n || o[k] != '@') return block;
    size_t e = k + 1;
    while (e < n && css_namechar(o[e])) e++;
    return e < n && (css_eq_ci(o + k + 1, e - k - 1, "scope") || css_eq_ci(o + k + 1, e - k - 1, "layer"));
}
/* what the comment that ends before s[i], after the text out, is written as (CSS_CM_*). at: its statement, read once and kept for
   the comments after it there */
static int css_comment_as(const vector<char> *out, const char *s, size_t n, size_t i, css_cstmt *at) {
    size_t k = len(*out);
    if (k == 0 || i >= n) return CSS_CM_SPACE;
    char p = back(*out), c = s[i];
    int esc = k > 1 && at(*out, k - 2) == '\\', name = css_namechar(p) || esc, next = css_namechar(c) || c == '\\';
    /* by itself a sign that spaces may stand around, or white space */
    if (!name && p != ')' && p != ']' && p != '*' && p != '&' && p != ':' && p != '.' && p != '|') return CSS_CM_SPACE;
    if (!next && c != '.' && c != '#' && c != '[' && c != ':' && c != '&' && c != '*' && c != '|') return CSS_CM_SPACE;
    if (i >= at->end) {
        at->end = css_statement_end(s, n, i);
        at->as = css_statement_selects(out, at->end < n && s[at->end] == '{') ? CSS_CM_NONE : CSS_CM_SPACE;
    }
    return at->as == CSS_CM_NONE && name && next ? CSS_CM_EMPTY : at->as;
}
/* the text may have a comment in it: it has what begins one */
static int css_has_comment(const char *s, size_t n) {
    size_t i = 0;
    while (i + 1 < n) {
        const char *p = (const char *)memchr(s + i, '/', n - i - 1);
        if (!p) return 0;
        i = (size_t)(p - s) + 1;
        if (s[i] == '*') return 1;
    }
    return 0;
}
/* the text without its comments, each a space (within a compound selector less: css_comment_as); strings kept as they are */
static void css_strip_comments(const char *s, size_t n, vector<char> *out) {
    size_t i = 0;
    css_cstmt stmt = { 0, 0 };
    while (i < n) {
        size_t b = i;
        while (i < n && !(css_scan[(unsigned char)s[i]] & CSS_B_TEXT)) i++;
        if (i > b) append_range(out, s + b, i - b);
        if (i >= n) break;
        if (s[i] == '/' && i + 1 < n && s[i + 1] == '*') {
            i = css_comment_end(s, n, i);
            int as = css_comment_as(out, s, n, i, &stmt);
            if (as == CSS_CM_SPACE) push(out, ' ');
            else if (as == CSS_CM_EMPTY) append_range(out, "/**/", 4);
            continue;
        }
        if (s[i] == '"' || s[i] == '\'' || (s[i] == '(' && css_url_at(s, n, i))) {
            size_t e = s[i] == '(' ? css_url_end(s, n, i) : css_string_end(s, n, i);
            size_t stop = e < n ? e + 1 : n;
            append_range(out, s + i, stop - i);
            i = stop;
            continue;
        }
        push(out, s[i]);
        i++;
    }
}
/* a value's parts, which white space separates (a function's parentheses kept whole) */
static size_t css_parts(const char *s, size_t n, size_t *st, size_t *ln, size_t max) {
    size_t k = 0, i = 0;
    for (;;) {
        i = css_skip_ws(s, n, i);
        if (i >= n || k == max) break;
        size_t b = i;
        while (i < n && !css_ws(s[i])) {
            if (s[i] == '(') i = css_block_end(s, n, i, '(', ')');
            else if (s[i] == '"' || s[i] == '\'') i = css_string_end(s, n, i);
            if (i < n) i++;
        }
        st[k] = b;
        ln[k] = i - b;
        k++;
    }
    return k;
}

/* ---- values ---- */

/* a value as the module reads it. tx: in the store's pool, the text of a value kept as
   text (a list, a function, a calc() over percentages, a var()); ck: what a calc()
   reckons, CSS_CK_* */
typedef struct css_val { css_unit unit; double num, pct; uint32_t color, ck; amb_span tx; char word[32]; } css_val;

enum { CSS_CK_NUM = 1, CSS_CK_LEN = 2, CSS_CK_PCT = 4, CSS_CK_LIT = 8 };    /* the last: one length as it is written, no function */

static void css_word_val(css_val *v, const char *w) {
    memset(v, 0, sizeof *v);
    v->unit = CSS_UNIT_KEYWORD;
    snprintf(v->word, sizeof v->word, "%s", w);
}
static int css_is_word(const css_val *v, const char *w) { return v->unit == CSS_UNIT_KEYWORD && strcmp(v->word, w) == 0; }
static int css_is_global(const css_val *v) {
    char c = v->word[0];
    return v->unit == CSS_UNIT_KEYWORD && (c == 'i' || c == 'u' || c == 'r') && css_word_in(v->word, "inherit initial unset revert revert-layer");
}
static int css_is_alpha(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
static int css_is_digit(char c) { return c >= '0' && c <= '9'; }

/* a number: its bytes, 0 when there is none */
static size_t css_number(const char *s, size_t n, double *out) {
    size_t i = 0;
    int neg = 0, any = 0;
    double x = 0;
    if (i < n && (s[i] == '+' || s[i] == '-')) { neg = s[i] == '-'; i++; }
    while (i < n && css_is_digit(s[i])) { x = x * 10 + (s[i] - '0'); i++; any = 1; }
    if (i + 1 < n && s[i] == '.' && css_is_digit(s[i + 1])) {
        double f = 0.1;
        i++;
        while (i < n && css_is_digit(s[i])) { x += (s[i] - '0') * f; f /= 10; i++; any = 1; }
    }
    if (!any) return 0;
    /* an exponent: e, a sign, digits (not the e of em or ex) */
    if (i + 1 < n && (s[i] == 'e' || s[i] == 'E')) {
        size_t j = i + 1;
        int eneg = 0, ex = 0, ed = 0;
        if (j < n && (s[j] == '+' || s[j] == '-')) { eneg = s[j] == '-'; j++; }
        while (j < n && css_is_digit(s[j]) && ed < 4) { ex = ex * 10 + (s[j] - '0'); j++; ed++; }
        if (ed) {
            for (int k = 0; k < ex && k < 300; k++) x = eneg ? x / 10 : x * 10;
            i = j;
        }
    }
    *out = neg ? -x : x;
    return i;
}

/* the named colours of CSS Color 4 */
static const struct css_named { const char *name; uint32_t rgb; } css_colors[] = {
    { "aliceblue", 0xf0f8ff }, { "antiquewhite", 0xfaebd7 }, { "aqua", 0x00ffff }, { "aquamarine", 0x7fffd4 },
    { "azure", 0xf0ffff }, { "beige", 0xf5f5dc }, { "bisque", 0xffe4c4 }, { "black", 0x000000 },
    { "blanchedalmond", 0xffebcd }, { "blue", 0x0000ff }, { "blueviolet", 0x8a2be2 }, { "brown", 0xa52a2a },
    { "burlywood", 0xdeb887 }, { "cadetblue", 0x5f9ea0 }, { "chartreuse", 0x7fff00 }, { "chocolate", 0xd2691e },
    { "coral", 0xff7f50 }, { "cornflowerblue", 0x6495ed }, { "cornsilk", 0xfff8dc }, { "crimson", 0xdc143c },
    { "cyan", 0x00ffff }, { "darkblue", 0x00008b }, { "darkcyan", 0x008b8b }, { "darkgoldenrod", 0xb8860b },
    { "darkgray", 0xa9a9a9 }, { "darkgreen", 0x006400 }, { "darkgrey", 0xa9a9a9 }, { "darkkhaki", 0xbdb76b },
    { "darkmagenta", 0x8b008b }, { "darkolivegreen", 0x556b2f }, { "darkorange", 0xff8c00 }, { "darkorchid", 0x9932cc },
    { "darkred", 0x8b0000 }, { "darksalmon", 0xe9967a }, { "darkseagreen", 0x8fbc8f }, { "darkslateblue", 0x483d8b },
    { "darkslategray", 0x2f4f4f }, { "darkslategrey", 0x2f4f4f }, { "darkturquoise", 0x00ced1 }, { "darkviolet", 0x9400d3 },
    { "deeppink", 0xff1493 }, { "deepskyblue", 0x00bfff }, { "dimgray", 0x696969 }, { "dimgrey", 0x696969 },
    { "dodgerblue", 0x1e90ff }, { "firebrick", 0xb22222 }, { "floralwhite", 0xfffaf0 }, { "forestgreen", 0x228b22 },
    { "fuchsia", 0xff00ff }, { "gainsboro", 0xdcdcdc }, { "ghostwhite", 0xf8f8ff }, { "gold", 0xffd700 },
    { "goldenrod", 0xdaa520 }, { "gray", 0x808080 }, { "green", 0x008000 }, { "greenyellow", 0xadff2f },
    { "grey", 0x808080 }, { "honeydew", 0xf0fff0 }, { "hotpink", 0xff69b4 }, { "indianred", 0xcd5c5c },
    { "indigo", 0x4b0082 }, { "ivory", 0xfffff0 }, { "khaki", 0xf0e68c }, { "lavender", 0xe6e6fa },
    { "lavenderblush", 0xfff0f5 }, { "lawngreen", 0x7cfc00 }, { "lemonchiffon", 0xfffacd }, { "lightblue", 0xadd8e6 },
    { "lightcoral", 0xf08080 }, { "lightcyan", 0xe0ffff }, { "lightgoldenrodyellow", 0xfafad2 }, { "lightgray", 0xd3d3d3 },
    { "lightgreen", 0x90ee90 }, { "lightgrey", 0xd3d3d3 }, { "lightpink", 0xffb6c1 }, { "lightsalmon", 0xffa07a },
    { "lightseagreen", 0x20b2aa }, { "lightskyblue", 0x87cefa }, { "lightslategray", 0x778899 }, { "lightslategrey", 0x778899 },
    { "lightsteelblue", 0xb0c4de }, { "lightyellow", 0xffffe0 }, { "lime", 0x00ff00 }, { "limegreen", 0x32cd32 },
    { "linen", 0xfaf0e6 }, { "magenta", 0xff00ff }, { "maroon", 0x800000 }, { "mediumaquamarine", 0x66cdaa },
    { "mediumblue", 0x0000cd }, { "mediumorchid", 0xba55d3 }, { "mediumpurple", 0x9370db }, { "mediumseagreen", 0x3cb371 },
    { "mediumslateblue", 0x7b68ee }, { "mediumspringgreen", 0x00fa9a }, { "mediumturquoise", 0x48d1cc }, { "mediumvioletred", 0xc71585 },
    { "midnightblue", 0x191970 }, { "mintcream", 0xf5fffa }, { "mistyrose", 0xffe4e1 }, { "moccasin", 0xffe4b5 },
    { "navajowhite", 0xffdead }, { "navy", 0x000080 }, { "oldlace", 0xfdf5e6 }, { "olive", 0x808000 },
    { "olivedrab", 0x6b8e23 }, { "orange", 0xffa500 }, { "orangered", 0xff4500 }, { "orchid", 0xda70d6 },
    { "palegoldenrod", 0xeee8aa }, { "palegreen", 0x98fb98 }, { "paleturquoise", 0xafeeee }, { "palevioletred", 0xdb7093 },
    { "papayawhip", 0xffefd5 }, { "peachpuff", 0xffdab9 }, { "peru", 0xcd853f }, { "pink", 0xffc0cb },
    { "plum", 0xdda0dd }, { "powderblue", 0xb0e0e6 }, { "purple", 0x800080 }, { "rebeccapurple", 0x663399 },
    { "red", 0xff0000 }, { "rosybrown", 0xbc8f8f }, { "royalblue", 0x4169e1 }, { "saddlebrown", 0x8b4513 },
    { "salmon", 0xfa8072 }, { "sandybrown", 0xf4a460 }, { "seagreen", 0x2e8b57 }, { "seashell", 0xfff5ee },
    { "sienna", 0xa0522d }, { "silver", 0xc0c0c0 }, { "skyblue", 0x87ceeb }, { "slateblue", 0x6a5acd },
    { "slategray", 0x708090 }, { "slategrey", 0x708090 }, { "snow", 0xfffafa }, { "springgreen", 0x00ff7f },
    { "steelblue", 0x4682b4 }, { "tan", 0xd2b48c }, { "teal", 0x008080 }, { "thistle", 0xd8bfd8 },
    { "tomato", 0xff6347 }, { "turquoise", 0x40e0d0 }, { "violet", 0xee82ee }, { "wheat", 0xf5deb3 },
    { "white", 0xffffff }, { "whitesmoke", 0xf5f5f5 }, { "yellow", 0xffff00 }, { "yellowgreen", 0x9acd32 } };

static uint32_t css_byte(double x) { return x <= 0 ? 0 : x >= 255 ? 255 : (uint32_t)(x + 0.5); }
static double css_hue(double p, double q, double t) {
    if (t < 0) t += 1;
    if (t > 1) t -= 1;
    if (t < 1.0 / 6) return p + (q - p) * 6 * t;
    if (t < 0.5) return q;
    if (t < 2.0 / 3) return p + (q - p) * (2.0 / 3 - t) * 6;
    return p;
}
/* a colour function's arguments: up to four numbers, each with whether it is a percentage */
static int css_color_args(const char *s, size_t n, double *v, int *pct) {
    size_t i = 0;
    int k = 0;
    for (;;) {
        i = css_skip_ws(s, n, i);
        if (i >= n) break;
        if (k == 4) return 0;
        double x;
        size_t used = css_number(s + i, n - i, &x);
        if (!used) return 0;
        i += used;
        pct[k] = 0;
        if (i < n && s[i] == '%') { pct[k] = 1; i++; }
        else if (n - i >= 3 && css_eq_ci(s + i, 3, "deg")) i += 3;
        v[k++] = x;
        i = css_skip_ws(s, n, i);
        if (i < n && (s[i] == ',' || s[i] == '/')) i++;
    }
    return k;
}
/* a colour: #rgb, #rgba, #rrggbb, #rrggbbaa, a name, transparent, rgb(), rgba(), hsl(), hsla();
   RGBA in the u32, alpha in the low byte */
static int css_parse_color(const char *s, size_t n, uint32_t *out) {
    if (n > 1 && s[0] == '#') {
        size_t k = n - 1;
        int h[8];
        if (k != 3 && k != 4 && k != 6 && k != 8) return 0;
        for (size_t i = 0; i < k; i++) if ((h[i] = css_hex(s[i + 1])) < 0) return 0;
        uint32_t r, g, b, a = 255;
        if (k <= 4) {
            r = (uint32_t)(h[0] * 17); g = (uint32_t)(h[1] * 17); b = (uint32_t)(h[2] * 17);
            if (k == 4) a = (uint32_t)(h[3] * 17);
        } else {
            r = (uint32_t)(h[0] * 16 + h[1]); g = (uint32_t)(h[2] * 16 + h[3]); b = (uint32_t)(h[4] * 16 + h[5]);
            if (k == 8) a = (uint32_t)(h[6] * 16 + h[7]);
        }
        *out = r << 24 | g << 16 | b << 8 | a;
        return 1;
    }
    if (css_eq_ci(s, n, "transparent")) { *out = 0; return 1; }
    /* the named colours (lower case, in order in the table): found by halves */
    if (n >= 3 && n <= 20 && css_is_alpha(s[0])) {
        char w[24];
        for (size_t i = 0; i < n; i++) w[i] = css_lower(s[i]);
        w[n] = 0;
        size_t lo = 0, hi = sizeof css_colors / sizeof css_colors[0];
        while (lo < hi) {
            size_t mid = (lo + hi) / 2;
            int c = strcmp(css_colors[mid].name, w);
            if (c == 0) { *out = css_colors[mid].rgb << 8 | 0xff; return 1; }
            if (c < 0) lo = mid + 1; else hi = mid;
        }
    }
    size_t f = 0;
    while (f < n && css_namechar(s[f])) f++;
    if (f == 0 || f >= n || s[f] != '(' || s[n - 1] != ')') return 0;
    double v[4];
    int pct[4];
    int k = css_color_args(s + f + 1, n - f - 2, v, pct);
    if (k < 3) return 0;
    double alpha = k == 4 ? (pct[3] ? v[3] / 100 : v[3]) : 1;
    if (css_eq_ci(s, f, "rgb") || css_eq_ci(s, f, "rgba")) {
        uint32_t c[3];
        for (int i = 0; i < 3; i++) c[i] = css_byte(pct[i] ? v[i] * 255 / 100 : v[i]);
        *out = c[0] << 24 | c[1] << 16 | c[2] << 8 | css_byte(alpha * 255);
        return 1;
    }
    if (css_eq_ci(s, f, "hsl") || css_eq_ci(s, f, "hsla")) {
        double h = v[0] / 360, sat = v[1] / 100, l = v[2] / 100;
        h -= (double)(long)h;
        if (h < 0) h += 1;
        if (sat < 0) sat = 0;
        if (sat > 1) sat = 1;
        if (l < 0) l = 0;
        if (l > 1) l = 1;
        double q = l < 0.5 ? l * (1 + sat) : l + sat - l * sat, p = 2 * l - q;
        *out = css_byte(css_hue(p, q, h + 1.0 / 3) * 255) << 24 | css_byte(css_hue(p, q, h) * 255) << 16 |
               css_byte(css_hue(p, q, h - 1.0 / 3) * 255) << 8 | css_byte(alpha * 255);
        return 1;
    }
    return 0;
}

int css_color_parse(const char *s, size_t n, uint32_t *rgba) { return css_parse_color(s, n, rgba); }

/* ---- calc(), min(), max(), clamp() (CSS Values 4, 10) ----
   An expression is reckoned to px + pct% + num, of a kind (CSS_CK_*). em and rem are
   known in the cascade; before it (em < 0) they leave the length open. A percentage
   is of the basis when there is one (layout's), else kept. min(), max() and clamp()
   over percentages cannot be such a sum: nonlin, and the value is reckoned from its
   text where the basis is known. */

typedef struct css_lin { double px, pct, num; uint32_t kind; int open, nonlin; } css_lin;
typedef struct css_cenv { double em, rem, basis; } css_cenv;

/* ---- units of length (CSS Values 4, 6; CSS Conditional 5, 6.1.1) ----
   An absolute unit's px and most of a viewport's are known while a sheet is read. The rest stay open there, and are known
   while a style is made: a container's (the element's query containers' content box, the small viewport's where it has
   none), those of a viewport's or a container's axes (vi, vb and their kin, by the element's writing mode), a font's (ex,
   cap, ch, ic), a line's (lh) and the root's of both. The fonts' measures the module that has the fonts gives
   (src/css/measure.h): a value that reads one not asked yet is read against a guess, css_uf_ask asks, and the value is
   read again, so that a page with no such unit asks nothing. */
enum { CSS_UF_OWN, CSS_UF_PARENT, CSS_UF_ROOT, CSS_UF_N };
/* a font's measures, once asked (font), and its lines' height in px, once asked (line; -1: the font's, line-height: normal) */
typedef struct css_ufont { int font, line; double lh; css_measures m; } css_ufont;
static css_ufont css_uf[CSS_UF_N];
/* a style is being made (1; the root element's: 2), the property whose value is read, whether its writing mode is
   vertical (-1: not asked yet), and what was read before it was asked: 1 << a font, 8 << its lines, 64 the axes */
static int css_uf_on, css_uf_prop, css_uf_vert;
static uint32_t css_uf_want;
/* the container units' bases while a style is made, -1 while a sheet is read */
static double css_cqw = -1, css_cqh = -1;
/* the element whose style is made is a check box or a radio button, whose padding and border the theme draws none of */
static int css_checks;
static css_measure_fn css_uf_fn;
void css_set_measure(css_measure_fn fn) { css_uf_fn = fn; }

/* the measures of the initial font (Liberation Serif, Chromium's standard family) at a size, which stand for another font's
   that is not known */
static void css_uf_guess(double size, css_measures *m) {
    m->ex = size * 0.458984375;
    m->cap = size * 0.65478515625;
    m->ch = size / 2;
    m->ic = size;
    m->line = floor(size * 0.891 + 0.5) + floor(size * 0.216 + 0.5) + floor(size * 0.0425 + 0.5);
}
static int css_u_view(int u) {
    return (u >= CSS_U_VB && u <= CSS_U_VW) || (u >= CSS_U_SVB && u <= CSS_U_SVW) || (u >= CSS_U_LVB && u <= CSS_U_LVW) || (u >= CSS_U_DVB && u <= CSS_U_DVW);
}
static int css_u_box(int u) { return u >= CSS_U_CQB && u <= CSS_U_CQW; }
static int css_u_axis(int u) {
    return u == CSS_U_VI || u == CSS_U_VB || u == CSS_U_SVI || u == CSS_U_SVB || u == CSS_U_LVI || u == CSS_U_LVB || u == CSS_U_DVI || u == CSS_U_DVB ||
           u == CSS_U_CQI || u == CSS_U_CQB;
}
/* the px of one of a font's, a line's or the root's units u, em and rem the font sizes. font-size's are of the parent's
   font, and line-height's lh of its lines; the root element's own rem kin are of its own font, but in font-size (the initial
   font's), and its rlh is, as Chromium has it, the initial font's line in font-size and line-height, its own font's normal
   one in the rest (measured) */
static double css_uf_px(int u, double em, double rem) {
    int root = u >= CSS_U_RCAP && u <= CSS_U_RLH, line = u == CSS_U_LH || u == CSS_U_RLH, k = root ? CSS_UF_ROOT : CSS_UF_OWN;
    int up = css_uf_prop == CSS_PROP_FONT_SIZE || (line && css_uf_prop == CSS_PROP_LINE_HEIGHT);
    if (!root || css_uf_on == 2) k = up ? CSS_UF_PARENT : CSS_UF_OWN;
    css_measures m;
    css_uf_guess(root ? rem : em, &m);
    if (css_uf_on) {
        if (line && !(root && k == CSS_UF_OWN)) {
            if (!css_uf[k].line) { css_uf_want |= 8u << k; return m.line; }
            if (css_uf[k].lh >= 0) return css_uf[k].lh;
        }
        if (css_uf[k].font) m = css_uf[k].m;
        else css_uf_want |= 1u << k;
    }
    switch (u) {
    case CSS_U_EX: case CSS_U_REX: return m.ex;
    case CSS_U_CAP: case CSS_U_RCAP: return m.cap;
    case CSS_U_CH: case CSS_U_RCH: return m.ch;
    case CSS_U_IC: case CSS_U_RIC: return m.ic;
    default: return m.line;
    }
}
/* the unit u[0, un): 1 with the px of one in *px, 2 for one that stays open, 0 for no unit of length. em and rem are the
   font sizes, under 0 while a sheet is read */
static int css_unit_px(const char *u, size_t un, double em, double rem, double *px) {
    *px = 1;
    if (un == 2 && css_lower(u[0]) == 'p' && css_lower(u[1]) == 'x') return 1;
    int k = css_mu_of(u, un);
    if (k <= 0 || css_mu_kind(k) != CSS_K_LEN) return 0;
    double c = css_mu_scale(k);
    if (c > 0) { *px = c; return 1; }
    if (k == CSS_U_EM || k == CSS_U_REM) {
        *px = k == CSS_U_EM ? em : rem;
        return *px < 0 ? 2 : 1;
    }
    int box = css_u_box(k), view = css_u_view(k);
    if (css_u_axis(k)) {
        if (em < 0) return 2;
        if (css_uf_on && css_uf_vert < 0) css_uf_want |= 64;
    }
    if (box && (css_cqw < 0 || css_cqh < 0)) return 2;
    if (box || view) {
        *px = css_mu_view(k, box ? css_cqw : CSS_VIEWPORT_W, box ? css_cqh : CSS_VIEWPORT_H, css_uf_vert > 0);
        return 1;
    }
    if (em < 0) return 2;
    *px = css_uf_px(k, em, rem);
    return 1;
}

static int css_calc_sum(const char *s, size_t n, size_t *i, const css_cenv *e, int depth, css_lin *out);

static void css_lin_scale(css_lin *l, double k) { l->px *= k; l->pct *= k; l->num *= k; }

/* min() (which 0), max() (1) or clamp() (2) over the arguments s[a, close) */
static int css_calc_minmax(const char *s, size_t a, size_t close, const css_cenv *e, int depth, int which, css_lin *out) {
    css_lin args[16];
    int k = 0;
    size_t p = a;
    while (p < close) {
        size_t end = css_comma(s, close, p);
        if (k == 16) return 0;
        size_t q = p;
        if (!css_calc_sum(s, end, &q, e, depth, &args[k]) || css_skip_ws(s, end, q) != end) return 0;
        k++;
        p = end + 1;
    }
    if (k == 0 || (which == 2 && k != 3)) return 0;
    int num = args[0].kind == CSS_CK_NUM, pct = 0, open = 0, nonlin = 0;
    uint32_t kind = 0;
    for (int j = 0; j < k; j++) {
        if ((args[j].kind == CSS_CK_NUM) != num) return 0;
        if (args[j].pct != 0 || (args[j].kind & CSS_CK_PCT)) pct = 1;
        open |= args[j].open;
        nonlin |= args[j].nonlin;
        kind |= args[j].kind;
    }
    *out = args[0];
    out->kind = kind;
    if (pct || open || nonlin) { out->open = open; out->nonlin = pct || nonlin; return 1; }
    double v[16];
    for (int j = 0; j < k; j++) v[j] = num ? args[j].num : args[j].px;
    double r = v[0];
    if (which == 2) { r = v[1] < v[2] ? v[1] : v[2]; if (v[0] > r) r = v[0]; }
    else for (int j = 1; j < k; j++) if (which == 0 ? v[j] < r : v[j] > r) r = v[j];
    memset(out, 0, sizeof *out);
    out->kind = kind;
    if (num) out->num = r; else out->px = r;
    return 1;
}

/* a value of an expression: a number, a dimension, a percentage, a parenthesis, a function */
static int css_calc_value(const char *s, size_t n, size_t *i, const css_cenv *e, int depth, css_lin *out) {
    memset(out, 0, sizeof *out);
    size_t p = css_skip_ws(s, n, *i);
    if (p >= n || depth > 32) return 0;
    if (s[p] == '(') {
        size_t q = p + 1;
        if (!css_calc_sum(s, n, &q, e, depth + 1, out)) return 0;
        q = css_skip_ws(s, n, q);
        if (q >= n || s[q] != ')') return 0;
        *i = q + 1;
        return 1;
    }
    if (css_is_alpha(s[p])) {
        size_t q = p;
        while (q < n && css_namechar(s[q])) q++;
        if (q >= n || s[q] != '(') return 0;
        size_t close = css_block_end(s, n, q, '(', ')');
        if (close >= n) return 0;
        const char *f = s + p;
        size_t fn = q - p;
        int ok;
        if (css_eq_ci(f, fn, "calc")) {
            size_t r = q + 1;
            ok = css_calc_sum(s, close, &r, e, depth + 1, out) && css_skip_ws(s, close, r) == close;
        } else if (css_eq_ci(f, fn, "min")) ok = css_calc_minmax(s, q + 1, close, e, depth + 1, 0, out);
        else if (css_eq_ci(f, fn, "max")) ok = css_calc_minmax(s, q + 1, close, e, depth + 1, 1, out);
        else if (css_eq_ci(f, fn, "clamp")) ok = css_calc_minmax(s, q + 1, close, e, depth + 1, 2, out);
        else return 0;
        *i = close + 1;
        return ok;
    }
    double x;
    size_t used = css_number(s + p, n - p, &x);
    if (!used) return 0;
    p += used;
    if (p < n && s[p] == '%') {
        p++;
        if (e->basis >= 0) { out->px = x * e->basis / 100; out->kind = CSS_CK_LEN; }
        else { out->pct = x; out->kind = CSS_CK_PCT; }
        *i = p;
        return 1;
    }
    size_t ue = p;
    while (ue < n && css_is_alpha(s[ue])) ue++;
    if (ue == p) { out->num = x; out->kind = CSS_CK_NUM; *i = p; return 1; }
    out->kind = CSS_CK_LEN;
    double k;
    int got = css_unit_px(s + p, ue - p, e->em, e->rem, &k);
    if (!got) return 0;
    if (got == 2) out->open = 1;
    else out->px = x * k;
    *i = ue;
    return 1;
}

static int css_calc_product(const char *s, size_t n, size_t *i, const css_cenv *e, int depth, css_lin *out) {
    if (!css_calc_value(s, n, i, e, depth, out)) return 0;
    for (;;) {
        size_t p = css_skip_ws(s, n, *i);
        if (p >= n || (s[p] != '*' && s[p] != '/')) return 1;
        char op = s[p];
        p++;
        css_lin b;
        if (!css_calc_value(s, n, &p, e, depth, &b)) return 0;
        if (op == '*') {
            if (b.kind == CSS_CK_NUM && !b.nonlin) css_lin_scale(out, b.num);
            else if (out->kind == CSS_CK_NUM && !out->nonlin) { double k = out->num; *out = b; css_lin_scale(out, k); }
            else return 0;
        } else {
            if (b.kind != CSS_CK_NUM || b.nonlin || b.num == 0) return 0;
            css_lin_scale(out, 1 / b.num);
        }
        out->open |= b.open;
        *i = p;
    }
}

static int css_calc_sum(const char *s, size_t n, size_t *i, const css_cenv *e, int depth, css_lin *out) {
    if (!css_calc_product(s, n, i, e, depth, out)) return 0;
    for (;;) {
        size_t p = css_skip_ws(s, n, *i);
        if (p >= n || (s[p] != '+' && s[p] != '-')) return 1;
        double k = s[p] == '-' ? -1 : 1;
        p++;
        css_lin b;
        if (!css_calc_product(s, n, &p, e, depth, &b)) return 0;
        if ((out->kind == CSS_CK_NUM) != (b.kind == CSS_CK_NUM)) return 0;
        out->px += k * b.px;
        out->pct += k * b.pct;
        out->num += k * b.num;
        out->kind |= b.kind;
        out->open |= b.open;
        out->nonlin |= b.nonlin;
        *i = p;
    }
}

/* s is one calc(), min(), max() or clamp() */
static int css_calc_fn(const char *s, size_t n) {
    size_t f = 0;
    while (f < n && css_namechar(s[f])) f++;
    if (f >= n || s[f] != '(' || s[n - 1] != ')' || css_block_end(s, n, f, '(', ')') != n - 1) return 0;
    return css_eq_ci(s, f, "calc") || css_eq_ci(s, f, "min") || css_eq_ci(s, f, "max") || css_eq_ci(s, f, "clamp");
}

int css_calc_eval(const char *s, size_t n, double basis, double *out) {
    css_cenv e = { 16, 16, basis };
    css_lin l;
    size_t i = 0;
    if (!css_calc_value(s, n, &i, &e, 0, &l) || css_skip_ws(s, n, i) != n) return 0;
    *out = l.kind == CSS_CK_NUM ? l.num : l.px + l.pct * (basis > 0 ? basis : 0) / 100;
    return 1;
}

int css_length_eval(const char *s, size_t n, double basis, double *out) {
    css_cenv e = { 16, 16, basis };
    css_lin l;
    size_t i = 0;
    if (!css_calc_value(s, n, &i, &e, 0, &l) || css_skip_ws(s, n, i) != n) return 0;
    if (l.kind == CSS_CK_NUM) { if (l.num != 0) return 0; *out = 0; return 1; }
    *out = l.px + l.pct * (basis > 0 ? basis : 0) / 100;
    return 1;
}

int css_next_part(const char *s, size_t n, size_t *i, size_t *start, size_t *len) {
    size_t p = *i;
    while (p < n && (css_ws(s[p]) || s[p] == ',')) p++;
    if (p >= n) { *i = n; return 0; }
    size_t b = p;
    while (p < n && !css_ws(s[p]) && s[p] != ',') {
        if (s[p] == '(') p = css_block_end(s, n, p, '(', ')');
        else if (s[p] == '"' || s[p] == '\'') p = css_string_end(s, n, p);
        if (p < n) p++;
    }
    *start = b;
    *len = p - b;
    *i = p;
    return 1;
}

/* a value: a length (absolute and viewport units made px; em; rem; one of a unit that stays open its number, a calc()
   of its kind, its text reckoned in the cascade), a percentage, a number, auto, a colour, a calc(), or a keyword */
static int css_parse_val(const char *s, size_t n, css_val *v) {
    memset(v, 0, sizeof *v);
    if (n == 0) return 0;
    if (css_eq_ci(s, n, "auto")) { v->unit = CSS_UNIT_AUTO; return 1; }
    if (css_calc_fn(s, n)) {
        /* reckoned now when nothing in it waits on the font or the basis; else its text,
           the declaration's, is reckoned in the cascade */
        css_cenv e = { -1, -1, -1 };
        css_lin l;
        size_t i = 0;
        if (!css_calc_value(s, n, &i, &e, 0, &l) || css_skip_ws(s, n, i) != n) return 0;
        v->ck = l.kind;
        if (l.kind == CSS_CK_NUM && !l.nonlin) { v->unit = CSS_UNIT_NUMBER; v->num = l.num; return 1; }
        if (!l.open && !l.nonlin && !(l.kind & CSS_CK_PCT)) { v->unit = CSS_UNIT_PX; v->num = l.px; return 1; }
        if (!l.open && !l.nonlin && l.kind == CSS_CK_PCT) { v->unit = CSS_UNIT_PERCENT; v->num = l.pct; return 1; }
        v->unit = CSS_UNIT_CALC;
        return 1;
    }
    double x;
    size_t used = css_number(s, n, &x);
    if (used) {
        const char *u = s + used;
        size_t un = n - used;
        v->num = x;
        if (un == 0) { v->unit = CSS_UNIT_NUMBER; return 1; }
        if (un == 1 && u[0] == '%') { v->unit = CSS_UNIT_PERCENT; return 1; }
        double k;
        int got = css_unit_px(u, un, -1, -1, &k);
        if (!got) return 0;
        if (got == 1) { v->unit = CSS_UNIT_PX; v->num = x * k; }
        else if (css_eq_ci(u, un, "em")) v->unit = CSS_UNIT_EM;
        else if (css_eq_ci(u, un, "rem")) v->unit = CSS_UNIT_REM;
        else { v->unit = CSS_UNIT_CALC; v->ck = CSS_CK_LEN | CSS_CK_LIT; }
        return 1;
    }
    if (css_parse_color(s, n, &v->color)) { v->unit = CSS_UNIT_COLOR; return 1; }
    if (n >= sizeof v->word) return 0;
    for (size_t i = 0; i < n; i++) {
        if (!css_namechar(s[i])) return 0;
        v->word[i] = css_lower(s[i]);
    }
    v->word[n] = 0;
    v->unit = CSS_UNIT_KEYWORD;
    return 1;
}

/* ---- the properties (contracts/css.pl's enum(prop), in its order) ----
   Each with its name, whether it is inherited, its grammar, and its initial value as
   CSS writes it. A grammar's words are the keywords it takes; G_TEXT values are kept as
   their text, each property's reader checking it (css_text_valid). */

enum { G_KW, G_LEN, G_COLOR, G_NUM, G_TEXT, G_FAMILY, G_RADIUS };
#define F_NEG 1         /* a negative length or number */
#define F_PCT 2         /* a percentage */
#define F_INT 4         /* an integer only */
#define F_NUM 8         /* G_LEN: a number besides (line-height) */
typedef struct css_pdef { const char *name; uint8_t inh, gram, flags; const char *words; const char *init; } css_pdef;

#define CSS_W_BSTYLE "none hidden dotted dashed solid double groove ridge inset outset"
#define CSS_W_SIZE "auto min-content max-content fit-content"
/* the alignment keywords' places (Box Alignment 3): flow-start and flow-end are flex-start's and flex-end's computed names
   (Chromium 159's) */
#define CSS_W_PLACE "start end center flex-start flex-end flow-start flow-end"
#define CSS_W_SELF CSS_W_PLACE " self-start self-end"
/* the counter styles Chromium predefines (css_cs_ua), which list-style-type and counter() name without ASCII case */
#define CSS_W_COUNTERS "decimal decimal-leading-zero arabic-indic armenian upper-armenian lower-armenian bengali cambodian khmer " \
    "cjk-decimal devanagari georgian gujarati gurmukhi hebrew kannada lao malayalam mongolian myanmar oriya persian lower-roman " \
    "upper-roman tamil telugu thai tibetan lower-alpha lower-latin upper-alpha upper-latin lower-greek hiragana hiragana-iroha " \
    "katakana katakana-iroha disc circle square disclosure-open disclosure-closed cjk-earthly-branch cjk-heavenly-stem " \
    "japanese-informal japanese-formal korean-hangul-formal korean-hanja-informal korean-hanja-formal simp-chinese-informal " \
    "simp-chinese-formal trad-chinese-informal trad-chinese-formal cjk-ideographic ethiopic-numeric ethiopic-halehame " \
    "ethiopic-halehame-am ethiopic-halehame-ti-er ethiopic-halehame-ti-et hangul hangul-consonant urdu"
static const css_pdef css_pdefs[CSS_NPROPS] = {
    { "display", 0, G_KW, 0, "inline block list-item inline-block none flex inline-flex grid inline-grid flow-root contents table "
      "inline-table table-row table-cell table-row-group table-header-group table-footer-group table-caption table-column "
      "table-column-group -webkit-box -webkit-inline-box", "inline" },
    { "color", 1, G_COLOR, 0, 0, "black" },
    { "background-color", 0, G_COLOR, 0, 0, "transparent" },
    { "font-size", 1, G_LEN, F_PCT, "xx-small x-small small medium large x-large xx-large xxx-large smaller larger", "16px" },
    { "font-weight", 1, G_NUM, 0, "normal bold bolder lighter", "400" },
    { "font-style", 1, G_KW, 0, "normal italic oblique", "normal" },
    { "text-align", 1, G_KW, 0, "left right center justify start end", "start" },
    { "line-height", 1, G_LEN, F_PCT | F_NUM, "normal", "normal" },
    { "text-decoration-line", 0, G_KW, 0, "none underline overline line-through", "none" },
    { "white-space", 1, G_KW, 0, "normal pre nowrap pre-wrap pre-line break-spaces", "normal" },
    { "margin-top", 0, G_LEN, F_NEG | F_PCT, "auto", "0px" },
    { "margin-right", 0, G_LEN, F_NEG | F_PCT, "auto", "0px" },
    { "margin-bottom", 0, G_LEN, F_NEG | F_PCT, "auto", "0px" },
    { "margin-left", 0, G_LEN, F_NEG | F_PCT, "auto", "0px" },
    { "padding-top", 0, G_LEN, F_PCT, 0, "0px" },
    { "padding-right", 0, G_LEN, F_PCT, 0, "0px" },
    { "padding-bottom", 0, G_LEN, F_PCT, 0, "0px" },
    { "padding-left", 0, G_LEN, F_PCT, 0, "0px" },
    { "border-top-width", 0, G_LEN, 0, "thin medium thick", "medium" },
    { "border-right-width", 0, G_LEN, 0, "thin medium thick", "medium" },
    { "border-bottom-width", 0, G_LEN, 0, "thin medium thick", "medium" },
    { "border-left-width", 0, G_LEN, 0, "thin medium thick", "medium" },
    { "border-top-style", 0, G_KW, 0, CSS_W_BSTYLE, "none" },
    { "border-right-style", 0, G_KW, 0, CSS_W_BSTYLE, "none" },
    { "border-bottom-style", 0, G_KW, 0, CSS_W_BSTYLE, "none" },
    { "border-left-style", 0, G_KW, 0, CSS_W_BSTYLE, "none" },
    { "border-top-color", 0, G_COLOR, 0, 0, "currentcolor" },
    { "border-right-color", 0, G_COLOR, 0, 0, "currentcolor" },
    { "border-bottom-color", 0, G_COLOR, 0, 0, "currentcolor" },
    { "border-left-color", 0, G_COLOR, 0, 0, "currentcolor" },
    { "border-top-left-radius", 0, G_RADIUS, F_PCT, 0, "0px" },
    { "border-top-right-radius", 0, G_RADIUS, F_PCT, 0, "0px" },
    { "border-bottom-right-radius", 0, G_RADIUS, F_PCT, 0, "0px" },
    { "border-bottom-left-radius", 0, G_RADIUS, F_PCT, 0, "0px" },
    { "width", 0, G_LEN, F_PCT, CSS_W_SIZE, "auto" },
    { "height", 0, G_LEN, F_PCT, CSS_W_SIZE, "auto" },
    { "min-width", 0, G_LEN, F_PCT, CSS_W_SIZE, "auto" },
    { "min-height", 0, G_LEN, F_PCT, CSS_W_SIZE, "auto" },
    { "max-width", 0, G_LEN, F_PCT, "none min-content max-content fit-content", "none" },
    { "max-height", 0, G_LEN, F_PCT, "none min-content max-content fit-content", "none" },
    /* a predefined counter style's name (a keyword), another counter style's (an @counter-style's, kept as text as
       written: its name has case) or a string (kept as text) */
    { "list-style-type", 1, G_TEXT, 0, "none " CSS_W_COUNTERS, "disc" },
    { "list-style-position", 1, G_KW, 0, "outside inside", "outside" },
    { "font-family", 1, G_FAMILY, 0, 0, "serif" },
    { "box-sizing", 0, G_KW, 0, "content-box border-box", "content-box" },
    { "position", 0, G_KW, 0, "static relative absolute fixed sticky", "static" },
    { "top", 0, G_LEN, F_NEG | F_PCT, "auto", "auto" },
    { "right", 0, G_LEN, F_NEG | F_PCT, "auto", "auto" },
    { "bottom", 0, G_LEN, F_NEG | F_PCT, "auto", "auto" },
    { "left", 0, G_LEN, F_NEG | F_PCT, "auto", "auto" },
    { "float", 0, G_KW, 0, "none left right inline-start inline-end", "none" },
    { "clear", 0, G_KW, 0, "none left right both inline-start inline-end", "none" },
    { "z-index", 0, G_NUM, F_INT | F_NEG, "auto", "auto" },
    { "overflow-x", 0, G_KW, 0, "visible hidden clip scroll auto", "visible" },
    { "overflow-y", 0, G_KW, 0, "visible hidden clip scroll auto", "visible" },
    { "vertical-align", 0, G_LEN, F_NEG | F_PCT, "baseline sub super text-top text-bottom middle top bottom -webkit-baseline-middle", "baseline" },
    { "opacity", 0, G_NUM, F_PCT | F_NEG, 0, "1" },
    { "visibility", 1, G_KW, 0, "visible hidden collapse", "visible" },
    { "flex-direction", 0, G_KW, 0, "row row-reverse column column-reverse", "row" },
    { "flex-wrap", 0, G_KW, 0, "nowrap wrap wrap-reverse", "nowrap" },
    { "flex-grow", 0, G_NUM, 0, 0, "0" },
    { "flex-shrink", 0, G_NUM, 0, 0, "1" },
    { "flex-basis", 0, G_LEN, F_PCT, "auto content min-content max-content fit-content", "auto" },
    { "order", 0, G_NUM, F_INT | F_NEG, 0, "0" },
    { "justify-content", 0, G_KW, 0, "normal " CSS_W_PLACE " left right space-between space-around space-evenly stretch", "normal" },
    { "justify-items", 0, G_KW, 0, "legacy normal stretch " CSS_W_SELF " left right baseline", "normal" },
    { "justify-self", 0, G_KW, 0, "auto normal stretch " CSS_W_SELF " left right baseline", "auto" },
    { "align-items", 0, G_KW, 0, "normal stretch " CSS_W_SELF " baseline", "normal" },
    { "align-self", 0, G_KW, 0, "auto normal stretch " CSS_W_SELF " baseline", "auto" },
    { "align-content", 0, G_KW, 0, "normal stretch " CSS_W_PLACE " space-between space-around space-evenly baseline", "normal" },
    { "row-gap", 0, G_LEN, F_PCT, "normal", "normal" },
    { "column-gap", 0, G_LEN, F_PCT, "normal", "normal" },
    { "grid-template-columns", 0, G_TEXT, 0, "none", "none" },
    { "grid-template-rows", 0, G_TEXT, 0, "none", "none" },
    { "grid-auto-columns", 0, G_TEXT, 0, 0, "auto" },
    { "grid-auto-rows", 0, G_TEXT, 0, 0, "auto" },
    { "grid-auto-flow", 0, G_TEXT, 0, 0, "row" },
    { "grid-column-start", 0, G_TEXT, 0, 0, "auto" },
    { "grid-column-end", 0, G_TEXT, 0, 0, "auto" },
    { "grid-row-start", 0, G_TEXT, 0, 0, "auto" },
    { "grid-row-end", 0, G_TEXT, 0, 0, "auto" },
    { "background-image", 0, G_TEXT, 0, "none", "none" },
    { "background-position", 0, G_TEXT, 0, 0, "0% 0%" },
    { "background-size", 0, G_TEXT, 0, 0, "auto" },
    { "background-repeat", 0, G_TEXT, 0, 0, "repeat" },
    { "box-shadow", 0, G_TEXT, 0, "none", "none" },
    { "text-shadow", 1, G_TEXT, 0, "none", "none" },
    { "transform", 0, G_TEXT, 0, "none", "none" },
    { "transform-origin", 0, G_TEXT, 0, 0, "50% 50%" },
    { "outline-width", 0, G_LEN, 0, "thin medium thick", "medium" },
    { "outline-style", 0, G_KW, 0, "none auto dotted dashed solid double groove ridge inset outset", "none" },
    { "outline-color", 0, G_COLOR, 0, 0, "currentcolor" },
    { "outline-offset", 0, G_LEN, F_NEG, 0, "0px" },
    { "letter-spacing", 1, G_LEN, F_NEG, "normal", "normal" },
    { "word-spacing", 1, G_LEN, F_NEG | F_PCT, "normal", "normal" },
    { "text-indent", 1, G_LEN, F_NEG | F_PCT, 0, "0px" },
    { "text-transform", 1, G_KW, 0, "none capitalize uppercase lowercase math-auto", "none" },   /* Chromium's: no full-width */
    { "direction", 1, G_KW, 0, "ltr rtl", "ltr" },
    { "unicode-bidi", 0, G_KW, 0, "normal embed isolate bidi-override isolate-override plaintext", "normal" },
    /* writing-mode, and SVG 1.1's values Chromium takes (computed: tb and tb-rl vertical-rl, the others horizontal-tb) */
    { "writing-mode", 1, G_KW, 0, "horizontal-tb vertical-rl vertical-lr sideways-rl sideways-lr lr lr-tb rl rl-tb tb tb-rl", "horizontal-tb" },
    { "hyphens", 1, G_KW, 0, "none manual auto", "manual" },
    { "content", 0, G_TEXT, 0, "normal none", "normal" },
    { "counter-reset", 0, G_TEXT, 0, "none", "none" },
    { "counter-increment", 0, G_TEXT, 0, "none", "none" },
    { "quotes", 1, G_TEXT, 0, "auto none", "auto" },
    { "color-scheme", 1, G_TEXT, 0, "normal", "normal" },
    { "background-clip", 0, G_TEXT, 0, 0, "border-box" },
    { "background-origin", 0, G_TEXT, 0, 0, "padding-box" },
    { "filter", 0, G_TEXT, 0, "none", "none" },
    { "backdrop-filter", 0, G_TEXT, 0, "none", "none" },
    { "perspective", 0, G_TEXT, 0, "none", "none" },
    { "perspective-origin", 0, G_TEXT, 0, 0, "50% 50%" },
    { "transform-style", 0, G_KW, 0, "flat preserve-3d", "flat" },
    { "backface-visibility", 0, G_KW, 0, "visible hidden", "visible" },
    { "translate", 0, G_TEXT, 0, "none", "none" },
    { "rotate", 0, G_TEXT, 0, "none", "none" },
    { "scale", 0, G_TEXT, 0, "none", "none" },
    { "animation-name", 0, G_TEXT, 0, "none", "none" },
    { "animation-duration", 0, G_TEXT, 0, 0, "0s" },
    { "animation-timing-function", 0, G_TEXT, 0, 0, "ease" },
    { "animation-delay", 0, G_TEXT, 0, 0, "0s" },
    { "animation-iteration-count", 0, G_TEXT, 0, 0, "1" },
    { "animation-direction", 0, G_TEXT, 0, 0, "normal" },
    { "animation-fill-mode", 0, G_TEXT, 0, 0, "none" },
    { "animation-play-state", 0, G_TEXT, 0, 0, "running" },
    { "transition-property", 0, G_TEXT, 0, 0, "all" },
    { "transition-duration", 0, G_TEXT, 0, 0, "0s" },
    { "transition-timing-function", 0, G_TEXT, 0, 0, "ease" },
    { "transition-delay", 0, G_TEXT, 0, 0, "0s" },
    { "transition-behavior", 0, G_TEXT, 0, 0, "normal" },
    { "grid-template-areas", 0, G_TEXT, 0, "none", "none" },
    { "-webkit-text-fill-color", 1, G_COLOR, 0, 0, "currentcolor" },
    { "text-overflow", 0, G_KW, 0, "clip ellipsis", "clip" },
    { "-webkit-line-clamp", 0, G_NUM, F_INT, "none", "none" },
    { "-webkit-box-orient", 0, G_KW, 0, "horizontal vertical inline-axis block-axis", "horizontal" },
    /* SVG's (SVG 2, 13; CSS Masking 1): a length a number may be (a user unit, px) */
    { "fill", 1, G_TEXT, 0, "none currentcolor", "black" },
    { "fill-opacity", 1, G_NUM, F_PCT | F_NEG, 0, "1" },
    { "fill-rule", 1, G_KW, 0, "nonzero evenodd", "nonzero" },
    { "stroke", 1, G_TEXT, 0, "none currentcolor", "none" },
    { "stroke-width", 1, G_LEN, F_PCT | F_NUM, 0, "1px" },
    { "stroke-linecap", 1, G_KW, 0, "butt round square", "butt" },
    { "stroke-linejoin", 1, G_KW, 0, "miter round bevel miter-clip arcs", "miter" },
    { "stroke-miterlimit", 1, G_NUM, 0, 0, "4" },
    { "stroke-dasharray", 1, G_TEXT, 0, "none", "none" },
    { "stroke-dashoffset", 1, G_LEN, F_NEG | F_PCT | F_NUM, 0, "0px" },
    { "stroke-opacity", 1, G_NUM, F_PCT | F_NEG, 0, "1" },
    { "stop-color", 0, G_COLOR, 0, 0, "black" },
    { "stop-opacity", 0, G_NUM, F_PCT | F_NEG, 0, "1" },
    { "clip-path", 0, G_TEXT, 0, "none", "none" },
    { "clip-rule", 1, G_KW, 0, "nonzero evenodd", "nonzero" },
    { "text-anchor", 1, G_KW, 0, "start middle end", "start" },
    /* SVG's markers, paint order, masks, vector effects, baselines, filters' floods and colour space, and its geometry
       properties (SVG 2, 9.2-9.6, 11.10, 13.7-13.9; CSS Masking 1, 7; Filter Effects 1, 9.2, 15) */
    { "marker-start", 1, G_TEXT, 0, "none", "none" },
    { "marker-mid", 1, G_TEXT, 0, "none", "none" },
    { "marker-end", 1, G_TEXT, 0, "none", "none" },
    { "paint-order", 1, G_TEXT, 0, "normal", "normal" },
    { "mask-image", 0, G_TEXT, 0, "none", "none" },
    { "mask-type", 0, G_KW, 0, "luminance alpha", "luminance" },
    /* vector-effect's values as Chromium takes them: none and non-scaling-stroke (SVG 2's others refused: measured) */
    { "vector-effect", 0, G_KW, 0, "none non-scaling-stroke", "none" },
    { "dominant-baseline", 1, G_KW, 0, "auto alphabetic ideographic middle central mathematical hanging text-before-edge "
      "text-after-edge use-script no-change reset-size", "auto" },
    { "flood-color", 0, G_COLOR, 0, 0, "black" },
    { "flood-opacity", 0, G_NUM, F_PCT | F_NEG, 0, "1" },
    { "color-interpolation-filters", 1, G_KW, 0, "auto srgb linearrgb", "linearrgb" },
    { "lighting-color", 0, G_COLOR, 0, 0, "white" },
    { "color-interpolation", 1, G_KW, 0, "auto srgb linearrgb", "srgb" },
    { "cx", 0, G_LEN, F_NEG | F_PCT | F_NUM, 0, "0px" },
    { "cy", 0, G_LEN, F_NEG | F_PCT | F_NUM, 0, "0px" },
    { "r", 0, G_LEN, F_PCT | F_NUM, 0, "0px" },
    { "rx", 0, G_LEN, F_PCT | F_NUM, "auto", "auto" },
    { "ry", 0, G_LEN, F_PCT | F_NUM, "auto", "auto" },
    { "x", 0, G_LEN, F_NEG | F_PCT | F_NUM, 0, "0px" },
    { "y", 0, G_LEN, F_NEG | F_PCT | F_NUM, 0, "0px" },
    { "d", 0, G_TEXT, 0, "none", "none" },
    { "appearance",0, G_KW, 0, "none auto menulist-button textfield button checkbox radio listbox menulist meter progress-bar "
      "push-button searchfield slider-horizontal square-button textarea", "none" },
    { "object-fit", 0, G_KW, 0, "fill contain cover none scale-down", "fill" },
    { "object-position", 0, G_TEXT, 0, 0, "50% 50%" },
    /* query containers (CSS Conditional 5, 6.1): one keyword, or a size's with scroll-state (kept as text); the names
       a container answers to, kept as text (they have case) */
    { "container-type", 0, G_TEXT, 0, "normal size inline-size scroll-state", "normal" },
    { "container-name", 0, G_TEXT, 0, "none", "none" },
    /* image-rendering (CSS Images 3, 7.5) as Chromium takes it: smooth and high-quality refused (measured) */
    { "image-rendering", 1, G_KW, 0, "auto pixelated crisp-edges -webkit-optimize-contrast", "auto" },
    /* CSS Fragmentation 3, 5.4: an inline box broken over lines as one strip, or each fragment wrapped in its own edges */
    { "box-decoration-break", 0, G_KW, 0, "slice clone", "slice" },
    /* CSS Masking 1, 7: each of a mask's layers' mode, repeat, position, size, boxes and compositing, lists of text */
    { "mask-mode", 0, G_TEXT, 0, 0, "match-source" },
    { "mask-repeat", 0, G_TEXT, 0, 0, "repeat" },
    { "mask-position", 0, G_TEXT, 0, 0, "0% 0%" },
    { "mask-size", 0, G_TEXT, 0, 0, "auto" },
    { "mask-origin", 0, G_TEXT, 0, 0, "border-box" },
    { "mask-clip", 0, G_TEXT, 0, 0, "border-box" },
    { "mask-composite", 0, G_TEXT, 0, 0, "add" },
    /* CSS 2.1, 11.1.2: an absolutely positioned box's clip, auto or rect() (css_clip_rect) */
    { "clip", 0, G_TEXT, 0, "auto", "auto" },
    /* CSS Writing Modes 4, 5.1 and 9.1: sideways-right computed sideways and vertical-right mixed, as Chromium has them */
    { "text-orientation", 1, G_KW, 0, "mixed upright sideways sideways-right vertical-right", "mixed" },
    { "text-combine-upright", 1, G_KW, 0, "none all", "none" },
    /* CSS 2.1, 17: a table's borders separated or collapsed, the spacing between its cells (border-spacing's horizontal
       and vertical lengths, Chromium's longhands: no percentage, none negative), an empty cell's borders and
       background, the fixed layout, a caption's side (top and bottom alone, as Chromium reads it: measured) */
    { "border-collapse", 1, G_KW, 0, "separate collapse", "separate" },
    { "-webkit-border-horizontal-spacing", 1, G_LEN, 0, 0, "0px" },
    { "-webkit-border-vertical-spacing", 1, G_LEN, 0, 0, "0px" },
    { "empty-cells", 1, G_KW, 0, "show hide", "show" },
    { "table-layout", 0, G_KW, 0, "auto fixed", "auto" },
    { "caption-side", 1, G_KW, 0, "top bottom", "top" },
    /* CSS Text 3, 5.2 to 5.5: line breaking's keywords, each inherited (line-break's after-white-space -webkit-line-break's
       alone: css_expand) */
    { "word-break", 1, G_KW, 0, "normal break-all keep-all break-word auto-phrase", "normal" },
    { "line-break", 1, G_KW, 0, "auto loose normal strict anywhere after-white-space", "auto" },
    { "overflow-wrap", 1, G_KW, 0, "normal break-word anywhere", "normal" },
    /* CSS Sizing 4, 4.1: auto, a ratio, or both (css_ratio_read); CSS Text 3, 6.3 and 4.2: a last line's alignment, a
       preserved tab's stops (a number of spaces, or a length: no percentage, none negative) */
    { "aspect-ratio", 0, G_TEXT, 0, "auto", "auto" },
    { "text-align-last", 1, G_KW, 0, "auto start end left right center justify", "auto" },
    { "tab-size", 1, G_LEN, F_NUM, 0, "8" },
};

/* ---- the flow-relative properties (CSS Logical 1), after custom in enum(prop): each read by the grammar of the
   physical property it stands for in a horizontal, left-to-right box (rep), its group's first physical property (the
   top side's, the top-left corner's, width's) and what it is in its group: a side (0 block-start, 1 block-end, 2
   inline-start, 3 inline-end), a corner (4 start-start, 5 start-end, 6 end-start, 7 end-end) or a size (8 inline, 9 block) */
#define CSS_LFIRST CSS_PROP_MARGIN_BLOCK_START
#define CSS_NLOGICAL (CSS_PROP_BORDER_END_END_RADIUS - CSS_PROP_MARGIN_BLOCK_START + 1)
typedef struct css_ldef { const char *name; uint8_t rep, base, kind; } css_ldef;
static const css_ldef css_ldefs[CSS_NLOGICAL] = {
    { "margin-block-start", CSS_PROP_MARGIN_TOP, CSS_PROP_MARGIN_TOP, 0 },
    { "margin-block-end", CSS_PROP_MARGIN_BOTTOM, CSS_PROP_MARGIN_TOP, 1 },
    { "margin-inline-start", CSS_PROP_MARGIN_LEFT, CSS_PROP_MARGIN_TOP, 2 },
    { "margin-inline-end", CSS_PROP_MARGIN_RIGHT, CSS_PROP_MARGIN_TOP, 3 },
    { "padding-block-start", CSS_PROP_PADDING_TOP, CSS_PROP_PADDING_TOP, 0 },
    { "padding-block-end", CSS_PROP_PADDING_BOTTOM, CSS_PROP_PADDING_TOP, 1 },
    { "padding-inline-start", CSS_PROP_PADDING_LEFT, CSS_PROP_PADDING_TOP, 2 },
    { "padding-inline-end", CSS_PROP_PADDING_RIGHT, CSS_PROP_PADDING_TOP, 3 },
    { "border-block-start-width", CSS_PROP_BORDER_TOP_WIDTH, CSS_PROP_BORDER_TOP_WIDTH, 0 },
    { "border-block-end-width", CSS_PROP_BORDER_BOTTOM_WIDTH, CSS_PROP_BORDER_TOP_WIDTH, 1 },
    { "border-inline-start-width", CSS_PROP_BORDER_LEFT_WIDTH, CSS_PROP_BORDER_TOP_WIDTH, 2 },
    { "border-inline-end-width", CSS_PROP_BORDER_RIGHT_WIDTH, CSS_PROP_BORDER_TOP_WIDTH, 3 },
    { "border-block-start-style", CSS_PROP_BORDER_TOP_STYLE, CSS_PROP_BORDER_TOP_STYLE, 0 },
    { "border-block-end-style", CSS_PROP_BORDER_BOTTOM_STYLE, CSS_PROP_BORDER_TOP_STYLE, 1 },
    { "border-inline-start-style", CSS_PROP_BORDER_LEFT_STYLE, CSS_PROP_BORDER_TOP_STYLE, 2 },
    { "border-inline-end-style", CSS_PROP_BORDER_RIGHT_STYLE, CSS_PROP_BORDER_TOP_STYLE, 3 },
    { "border-block-start-color", CSS_PROP_BORDER_TOP_COLOR, CSS_PROP_BORDER_TOP_COLOR, 0 },
    { "border-block-end-color", CSS_PROP_BORDER_BOTTOM_COLOR, CSS_PROP_BORDER_TOP_COLOR, 1 },
    { "border-inline-start-color", CSS_PROP_BORDER_LEFT_COLOR, CSS_PROP_BORDER_TOP_COLOR, 2 },
    { "border-inline-end-color", CSS_PROP_BORDER_RIGHT_COLOR, CSS_PROP_BORDER_TOP_COLOR, 3 },
    { "inset-block-start", CSS_PROP_TOP, CSS_PROP_TOP, 0 },
    { "inset-block-end", CSS_PROP_BOTTOM, CSS_PROP_TOP, 1 },
    { "inset-inline-start", CSS_PROP_LEFT, CSS_PROP_TOP, 2 },
    { "inset-inline-end", CSS_PROP_RIGHT, CSS_PROP_TOP, 3 },
    { "inline-size", CSS_PROP_WIDTH, CSS_PROP_WIDTH, 8 },
    { "block-size", CSS_PROP_HEIGHT, CSS_PROP_WIDTH, 9 },
    { "min-inline-size", CSS_PROP_MIN_WIDTH, CSS_PROP_MIN_WIDTH, 8 },
    { "min-block-size", CSS_PROP_MIN_HEIGHT, CSS_PROP_MIN_WIDTH, 9 },
    { "max-inline-size", CSS_PROP_MAX_WIDTH, CSS_PROP_MAX_WIDTH, 8 },
    { "max-block-size", CSS_PROP_MAX_HEIGHT, CSS_PROP_MAX_WIDTH, 9 },
    { "border-start-start-radius", CSS_PROP_BORDER_TOP_LEFT_RADIUS, CSS_PROP_BORDER_TOP_LEFT_RADIUS, 4 },
    { "border-start-end-radius", CSS_PROP_BORDER_TOP_RIGHT_RADIUS, CSS_PROP_BORDER_TOP_LEFT_RADIUS, 5 },
    { "border-end-start-radius", CSS_PROP_BORDER_BOTTOM_LEFT_RADIUS, CSS_PROP_BORDER_TOP_LEFT_RADIUS, 6 },
    { "border-end-end-radius", CSS_PROP_BORDER_BOTTOM_RIGHT_RADIUS, CSS_PROP_BORDER_TOP_LEFT_RADIUS, 7 },
};
/* a property's name, a flow-relative one's too */
static const char *css_pname(int p) {
    if (p >= 0 && p < CSS_NPROPS) return css_pdefs[p].name;
    if (p >= CSS_LFIRST && p < CSS_LFIRST + CSS_NLOGICAL) return css_ldefs[p - CSS_LFIRST].name;
    return "";
}
/* the physical property whose grammar reads p: a flow-relative one's rep, any other p */
static css_prop css_grammar_of(css_prop p) {
    return p >= CSS_LFIRST && p < CSS_LFIRST + CSS_NLOGICAL ? (css_prop)css_ldefs[p - CSS_LFIRST].rep : p;
}
/* the physical side (0 top, 1 right, 2 bottom, 3 left) of a box's block-start (k 0), block-end (1), inline-start (2) or
   inline-end (3) side, for its writing mode and direction (CSS Writing Modes 4, 6.2: a vertical box's line-left its top,
   sideways-lr's its bottom) */
static int css_flow_side(int k, int wm, int rtl) {
    int bs = wm == CSS_WM_HTB ? 0 : wm == CSS_WM_VRL || wm == CSS_WM_SRL ? 1 : 3;
    int is = wm == CSS_WM_HTB ? (rtl ? 1 : 3) : wm == CSS_WM_SLR ? (rtl ? 0 : 2) : (rtl ? 2 : 0);
    return k == 0 ? bs : k == 1 ? (bs + 2) % 4 : k == 2 ? is : (is + 2) % 4;
}
int css_logical_physical(int p, int wm, int rtl) {
    if (p < CSS_LFIRST || p >= CSS_LFIRST + CSS_NLOGICAL) return p;
    css_ldef l = css_ldefs[p - CSS_LFIRST];
    if (l.kind < 4) return l.base + css_flow_side(l.kind, wm, rtl);
    if (l.kind >= 8) return l.base + ((l.kind == 8) == (wm == CSS_WM_HTB) ? 0 : 1);
    /* a corner: its block side's and its inline side's, the corners top-left, top-right, bottom-right, bottom-left */
    int a = css_flow_side(l.kind == 4 || l.kind == 5 ? 0 : 1, wm, rtl), b = css_flow_side(l.kind == 4 || l.kind == 6 ? 2 : 3, wm, rtl);
    int top = a == 0 || b == 0, left = a == 3 || b == 3;
    return l.base + (top ? (left ? 0 : 1) : (left ? 3 : 2));
}

static int css_inherited(css_prop p) { return p < CSS_NPROPS && css_pdefs[p].inh; }
/* a colour whose initial value is currentcolor: the element's colour */
static int css_init_cc(css_prop p) { return css_pdefs[p].gram == G_COLOR && strcmp(css_pdefs[p].init, "currentcolor") == 0; }

/* ---- the tables the module reads names through, made once a process ----
   The property names (longhands, shorthands, other names) by their hash, and each
   property's keywords as hashes: a declaration's name and a keyword are each found in a
   few steps, not by a walk of every name */
#define CSS_NAME_SLOTS 512
#define CSS_MAXKW 40
static int css_ready;
static uint32_t css_name_hash[CSS_NAME_SLOTS];
static int16_t css_name_code[CSS_NAME_SLOTS];        /* 0 empty; p + 1 the longhand p; -(i + 1) the shorthand i */
static uint32_t css_kwh[CSS_NPROPS][CSS_MAXKW];
static uint16_t css_kwo[CSS_NPROPS][CSS_MAXKW];     /* each keyword's place in the property's words, and its length */
static uint8_t css_kwl[CSS_NPROPS][CSS_MAXKW];
static uint8_t css_kwn[CSS_NPROPS];                 /* its keywords' count; CSS_MAXKW + 1: more, read as text */

static uint32_t css_hash_ci(const char *s, size_t n) {
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < n; i++) { h ^= (uint8_t)css_lower(s[i]); h *= 16777619u; }
    return h;
}
static void css_name_put(const char *name, int code) {
    uint32_t h = css_hash_ci(name, strlen(name));
    for (uint32_t i = h & (CSS_NAME_SLOTS - 1);; i = (i + 1) & (CSS_NAME_SLOTS - 1))
        if (!css_name_code[i]) { css_name_hash[i] = h; css_name_code[i] = (int16_t)code; return; }
}
static const char *css_short_name(int i);
/* the properties whose -webkit- prefixed names Chromium keeps as aliases of theirs (of
   those this module has) */
static const char css_webkit_aliases[] =
    "align-content align-items align-self appearance animation animation-delay animation-direction animation-duration animation-fill-mode "
    "animation-iteration-count animation-name animation-play-state animation-timing-function backface-visibility background-clip "
    "background-origin background-size border-bottom-left-radius border-bottom-right-radius border-radius border-top-left-radius "
    "border-top-right-radius box-decoration-break box-shadow box-sizing filter flex flex-basis flex-direction flex-flow flex-grow flex-shrink flex-wrap "
    "justify-content mask mask-clip mask-image mask-origin mask-position mask-repeat mask-size order perspective perspective-origin transform "
    "transform-origin transform-style transition transition-delay "
    "transition-duration transition-property transition-timing-function writing-mode";

/* the code of a name (as css_name_code holds it), or 0; a -webkit- alias, its property's */
static int css_name_find(const char *name, size_t nn) {
    if (nn == 0 || nn > 40) return 0;
    uint32_t h = css_hash_ci(name, nn);
    for (uint32_t i = h & (CSS_NAME_SLOTS - 1); css_name_code[i]; i = (i + 1) & (CSS_NAME_SLOTS - 1)) {
        if (css_name_hash[i] != h) continue;
        int c = css_name_code[i];
        if (css_eq_ci(name, nn, c > 0 ? css_pname(c - 1) : css_short_name(-c - 1))) return c;
    }
    if (nn > 8 && css_eq_ci(name, 8, "-webkit-")) {
        char un[48];
        size_t k = 0;
        for (; k < nn - 8 && k + 1 < sizeof un; k++) un[k] = css_lower(name[8 + k]);
        un[k] = 0;
        if (k == nn - 8 && css_word_in(un, css_webkit_aliases)) return css_name_find(name + 8, nn - 8);
        /* the old flow-relative names Chromium keeps: -webkit-margin-start (inline-start), -before (block-start), ...,
           -webkit-logical-width (inline-size), -webkit-min-logical-height (min-block-size), ... */
        static const char *const old[] = {
            "margin-start", "margin-inline-start", "margin-end", "margin-inline-end", "margin-before", "margin-block-start",
            "margin-after", "margin-block-end", "padding-start", "padding-inline-start", "padding-end", "padding-inline-end",
            "padding-before", "padding-block-start", "padding-after", "padding-block-end", "border-start", "border-inline-start",
            "border-end", "border-inline-end", "border-before", "border-block-start", "border-after", "border-block-end",
            "border-start-width", "border-inline-start-width", "border-end-width", "border-inline-end-width",
            "border-before-width", "border-block-start-width", "border-after-width", "border-block-end-width",
            "border-start-style", "border-inline-start-style", "border-end-style", "border-inline-end-style",
            "border-before-style", "border-block-start-style", "border-after-style", "border-block-end-style",
            "border-start-color", "border-inline-start-color", "border-end-color", "border-inline-end-color",
            "border-before-color", "border-block-start-color", "border-after-color", "border-block-end-color",
            "logical-width", "inline-size", "logical-height", "block-size", "min-logical-width", "min-inline-size",
            "min-logical-height", "min-block-size", "max-logical-width", "max-inline-size", "max-logical-height", "max-block-size" };
        if (k == nn - 8)
            for (size_t q = 0; q < sizeof old / sizeof old[0]; q += 2)
                if (strcmp(un, old[q]) == 0) return css_name_find(old[q + 1], strlen(old[q + 1]));
    }
    return 0;
}
static void css_order_make(void);

/* the property a longhand's name names, or -1 */
static int css_prop_of(const char *name, size_t nn) {
    if (!css_ready) css_order_make();
    int c = css_name_find(name, nn);
    return c > 0 ? c - 1 : -1;
}

/* the keyword w is one of the property p's */
static int css_kw_of(css_prop p, const char *w) {
    if (!css_ready) css_order_make();
    if (css_kwn[p] > CSS_MAXKW) return css_pdefs[p].words && css_word_in(w, css_pdefs[p].words);
    size_t wn = strlen(w);
    uint32_t h = css_hash_ci(w, wn);
    for (int i = 0; i < css_kwn[p]; i++)
        if (css_kwh[p][i] == h && css_kwl[p][i] == wn && memcmp(css_pdefs[p].words + css_kwo[p][i], w, wn) == 0) return 1;
    return 0;
}

static int css_system_color(const char *w, size_t n, int dark, uint32_t *rgba);
/* the values a property takes, read as a single value (every property takes the global
   keywords); auto, for a property whose keywords hold it, is kept as that keyword */
static int css_valid(css_prop p, css_val *v) {
    if (css_is_global(v)) return 1;
    const css_pdef *d = &css_pdefs[p];
    css_unit u = v->unit;
    int g = d->gram, f = d->flags;
    if (u == CSS_UNIT_AUTO && g != G_LEN && d->words && css_word_in("auto", d->words)) { css_word_val(v, "auto"); return 1; }
    if (u == CSS_UNIT_KEYWORD) {
        if (g == G_COLOR) {
            uint32_t c;
            if (p == CSS_PROP_COLOR && css_quirk_ua && strcmp(v->word, "-internal-quirk-inherit") == 0) return 1;
            return strcmp(v->word, "currentcolor") == 0 || css_system_color(v->word, strlen(v->word), 0, &c);
        }
        return d->words && css_kw_of(p, v->word);
    }
    if (g == G_COLOR) return u == CSS_UNIT_COLOR;
    if ((v->ck & CSS_CK_LIT) && v->num < 0 && !(f & F_NEG)) return 0;
    /* a calc() of a property of integers is rounded to one, and one below what the property takes held at 0 (a weight's
       within 1 and 1000), no error (CSS Values 4, 10.12) */
    if (v->ck && g == G_NUM && u == CSS_UNIT_NUMBER) {
        if (f & F_INT) v->num = floor(v->num + 0.5);
        if (p == CSS_PROP_FONT_WEIGHT) v->num = v->num < 1 ? 1 : v->num > 1000 ? 1000 : v->num;
        if (p == CSS_PROP_WEBKIT_LINE_CLAMP && v->num < 1) v->num = 1;
    }
    if (v->num < 0 && v->ck && (g == G_LEN || g == G_NUM) && !(f & F_NEG)) v->num = 0;
    int neg = v->num < 0;
    if (g == G_LEN) {
        if (u == CSS_UNIT_AUTO) return d->words && css_word_in("auto", d->words);
        if (u == CSS_UNIT_PX || u == CSS_UNIT_EM || u == CSS_UNIT_REM) return !neg || (f & F_NEG);
        if (u == CSS_UNIT_PERCENT) return (f & F_PCT) && (!neg || (f & F_NEG));
        if (u == CSS_UNIT_NUMBER) return v->num == 0 || ((f & F_NUM) && !neg);
        if (u == CSS_UNIT_CALC) return (v->ck & (CSS_CK_LEN | CSS_CK_PCT)) ? (!(v->ck & CSS_CK_PCT) || (f & F_PCT)) : (f & F_NUM) != 0;
        return 0;
    }
    if (g == G_NUM) {
        if (u == CSS_UNIT_NUMBER) {
            if ((f & F_INT) && v->num != (double)(long)v->num) return 0;
            if (p == CSS_PROP_FONT_WEIGHT) return v->num >= 1 && v->num <= 1000;
            if (p == CSS_PROP_WEBKIT_LINE_CLAMP) return v->num >= 1;
            return !neg || (f & F_NEG);
        }
        if (u == CSS_UNIT_PERCENT) return (f & F_PCT) && (!neg || (f & F_NEG));
        if (u == CSS_UNIT_CALC) return v->ck == CSS_CK_NUM;
        if (u == CSS_UNIT_AUTO) return d->words && css_word_in("auto", d->words);
        return 0;
    }
    return 0;
}

/* ---- the values kept as text: each property's reader ---- */

static int css_is_length(const char *s, size_t n, int pct, int neg) {
    css_val v;
    if (!css_parse_val(s, n, &v)) return 0;
    if ((v.ck & CSS_CK_LIT) && v.num < 0 && !neg) return 0;
    if (v.unit == CSS_UNIT_CALC) return (v.ck & CSS_CK_LEN) || (pct && (v.ck & CSS_CK_PCT));
    if (v.unit == CSS_UNIT_NUMBER) return v.num == 0;
    if (v.unit == CSS_UNIT_PX || v.unit == CSS_UNIT_EM || v.unit == CSS_UNIT_REM) return neg || v.num >= 0;
    if (v.unit == CSS_UNIT_PERCENT) return pct && (neg || v.num >= 0);
    return 0;
}
static int css_is_fn(const char *s, size_t n, const char *name) {
    size_t k = strlen(name);
    return n > k + 1 && css_bytes_eq(s, name, k, 1) && s[k] == '(' && s[n - 1] == ')';
}
static int css_is_string(const char *s, size_t n) { return n >= 2 && (s[0] == '"' || s[0] == '\'') && s[n - 1] == s[0]; }
static int css_is_ident(const char *s, size_t n) {
    if (n == 0 || css_is_digit(s[0]) || (s[0] == '-' && n > 1 && css_is_digit(s[1]))) return 0;
    for (size_t i = 0; i < n; i++) if (!css_namechar(s[i])) return 0;
    return 1;
}
static int css_is_int(const char *s, size_t n, int *out) {
    double x;
    size_t used = css_number(s, n, &x);
    if (!used || used != n || x != (double)(long)x) return 0;
    *out = (int)x;
    return 1;
}
/* ---- the colours that hang on the color scheme (CSS Color 4, 6.2; Color 5, 4) ---- */

/* the Canvas of each scheme: what a color-scheme value's colour holds (contracts/css.pl) */
#define CSS_CANVAS_LIGHT 0xffffffffu
#define CSS_CANVAS_DARK 0x121212ffu

/* the system colours in the light scheme and the dark, as Chromium has them (its
   deprecated names mapped as CSS Color 4, 6.3 maps them) */
typedef struct css_syscolor { const char *name; uint32_t light, dark; } css_syscolor;
static const css_syscolor css_syscolors[] = {
    { "accentcolor", 0x0075ffff, 0x0075ffff }, { "accentcolortext", 0xffffffff, 0xffffffff },
    { "activeborder", 0x000000ff, 0xffffffff }, { "activecaption", 0xffffffff, 0x121212ff },
    { "activetext", 0xff0000ff, 0xff0000ff }, { "appworkspace", 0xffffffff, 0x121212ff },
    { "background", 0xffffffff, 0x121212ff }, { "buttonborder", 0x000000ff, 0xffffffff },
    { "buttonface", 0xefefefff, 0x6b6b6bff }, { "buttonhighlight", 0xefefefff, 0x6b6b6bff },
    { "buttonshadow", 0xefefefff, 0x6b6b6bff }, { "buttontext", 0x000000ff, 0xffffffff },
    { "canvas", 0xffffffff, 0x121212ff }, { "canvastext", 0x000000ff, 0xffffffff },
    { "captiontext", 0x000000ff, 0xffffffff }, { "field", 0xffffffff, 0x3b3b3bff },
    { "fieldtext", 0x000000ff, 0xffffffff }, { "graytext", 0x808080ff, 0x808080ff },
    { "highlight", 0x0041c6cc, 0x0041c6cc }, { "highlighttext", 0xffffffff, 0xffffffff },
    { "inactiveborder", 0x000000ff, 0xffffffff }, { "inactivecaption", 0xffffffff, 0x121212ff },
    { "inactivecaptiontext", 0x808080ff, 0x808080ff }, { "infobackground", 0xffffffff, 0x121212ff },
    { "infotext", 0x000000ff, 0xffffffff }, { "linktext", 0x0000eeff, 0x9e9effff },
    { "mark", 0xffff00ff, 0xffff00ff }, { "marktext", 0x000000ff, 0x000000ff },
    { "menu", 0xffffffff, 0x121212ff }, { "menutext", 0x000000ff, 0xffffffff },
    { "scrollbar", 0xffffffff, 0x121212ff }, { "selecteditem", 0x1967d2ff, 0x99c8ffff },
    { "selecteditemtext", 0xffffffff, 0x3b3b3bff }, { "threeddarkshadow", 0x000000ff, 0xffffffff },
    { "threedface", 0xefefefff, 0x6b6b6bff }, { "threedhighlight", 0x000000ff, 0xffffffff },
    { "threedlightshadow", 0x000000ff, 0xffffffff }, { "threedshadow", 0x000000ff, 0xffffffff },
    { "visitedtext", 0x551a8bff, 0xd0adf0ff }, { "window", 0xffffffff, 0x121212ff },
    { "windowframe", 0x000000ff, 0xffffffff }, { "windowtext", 0x000000ff, 0xffffffff } };

/* the system colour w names (any case) in the dark scheme or the light: 1, or 0 for none */
static int css_system_color(const char *w, size_t n, int dark, uint32_t *rgba) {
    for (size_t k = 0; k < sizeof css_syscolors / sizeof css_syscolors[0]; k++)
        if (css_eq_ci(w, n, css_syscolors[k].name)) { *rgba = dark ? css_syscolors[k].dark : css_syscolors[k].light; return 1; }
    return 0;
}

/* a colour that hangs on the scheme -- a system colour, or light-dark(a, b): a in the
   light scheme, b in the dark, each a colour of any kind -- in the scheme dark says: 1,
   or 0 when s is none (currentcolor in light-dark() is not read) */
static int css_scheme_color(const char *s, size_t n, int dark, uint32_t *rgba) {
    while (n && css_ws(*s)) { s++; n--; }
    while (n && css_ws(s[n - 1])) n--;
    if (css_system_color(s, n, dark, rgba)) return 1;
    if (n < 13 || !css_bytes_eq(s, "light-dark(", 11, 1) || s[n - 1] != ')') return 0;
    size_t comma = css_comma(s, n - 1, 11);
    if (comma >= n - 1 || css_comma(s, n - 1, comma + 1) < n - 1) return 0;
    uint32_t c[2];
    size_t a[2] = { 11, comma + 1 }, e[2] = { comma, n - 1 };
    for (int k = 0; k < 2; k++) {
        const char *q = s + a[k];
        size_t qn = e[k] - a[k];
        while (qn && css_ws(*q)) { q++; qn--; }
        while (qn && css_ws(q[qn - 1])) qn--;
        if (!css_parse_color(q, qn, &c[k]) && !css_scheme_color(q, qn, dark, &c[k])) return 0;
    }
    *rgba = c[dark ? 1 : 0];
    return 1;
}

static int css_is_color(const char *s, size_t n) {
    uint32_t c;
    return css_eq_ci(s, n, "currentcolor") || css_parse_color(s, n, &c) || css_scheme_color(s, n, 0, &c);
}

/* the scheme a color-scheme value is used in (CSS Color Adjust 1, 2.1): of the schemes it
   lists, the one the reader prefers, else the first of light and dark; normal, the page's
   (page_dark: its meta name=color-scheme's), else light. 1 for dark */
static int css_scheme_of(const char *t, size_t n, int page_dark) {
    size_t i = 0, st, ln;
    int light = 0, dark = 0, first = -1;
    if (css_eq_ci(t, n, "normal")) return page_dark;
    while (css_next_part(t, n, &i, &st, &ln)) {
        if (css_eq_ci(t + st, ln, "light")) { light = 1; if (first < 0) first = 0; }
        else if (css_eq_ci(t + st, ln, "dark")) { dark = 1; if (first < 0) first = 1; }
    }
    if (css_pref_dark ? dark : light) return css_pref_dark;
    return first > 0;
}

/* an image: url(), or a gradient (its arguments read by paint) */
static int css_is_image(const char *s, size_t n) {
    return css_is_fn(s, n, "url") || css_is_fn(s, n, "linear-gradient") || css_is_fn(s, n, "radial-gradient") ||
           css_is_fn(s, n, "repeating-linear-gradient") || css_is_fn(s, n, "repeating-radial-gradient");
}

/* a track size of a grid template: a length or percentage, fr, a sizing keyword,
   minmax(), fit-content() */
static int css_is_track(const char *s, size_t n) {
    double x;
    size_t used = css_number(s, n, &x);
    if (used && used + 2 == n && css_eq_ci(s + used, 2, "fr")) return x >= 0;
    if (css_eq_ci(s, n, "auto") || css_eq_ci(s, n, "min-content") || css_eq_ci(s, n, "max-content")) return 1;
    if (css_is_fn(s, n, "minmax")) {
        size_t a = 7, c = css_comma(s, n - 1, a);
        if (c >= n - 1) return 0;
        size_t a0 = css_skip_ws(s, c, a), a1 = c, b0 = css_skip_ws(s, n - 1, c + 1), b1 = n - 1;
        while (a1 > a0 && css_ws(s[a1 - 1])) a1--;
        while (b1 > b0 && css_ws(s[b1 - 1])) b1--;
        return css_is_track(s + a0, a1 - a0) && css_is_track(s + b0, b1 - b0);
    }
    if (css_is_fn(s, n, "fit-content")) return css_is_length(s + 12, n - 13, 1, 0);
    return css_is_length(s, n, 1, 0);
}
/* a track list: track sizes, repeat(), [line names] */
static int css_is_tracks(const char *s, size_t n, int depth) {
    size_t i = 0, st, ln;
    int any = 0;
    while (css_next_part(s, n, &i, &st, &ln)) {
        const char *p = s + st;
        if (p[0] == '[') {
            size_t e = css_block_end(s, n, st, '[', ']');
            if (e >= n) return 0;
            i = e + 1;
            continue;
        }
        if (css_is_fn(p, ln, "repeat")) {
            if (depth > 0) return 0;
            size_t c = css_comma(p, ln - 1, 7);
            if (c >= ln - 1) return 0;
            size_t a0 = css_skip_ws(p, c, 7), a1 = c;
            while (a1 > a0 && css_ws(p[a1 - 1])) a1--;
            int k;
            if (!css_is_int(p + a0, a1 - a0, &k) && !css_eq_ci(p + a0, a1 - a0, "auto-fill") && !css_eq_ci(p + a0, a1 - a0, "auto-fit")) return 0;
            if (!css_is_tracks(p + c + 1, ln - 2 - c, depth + 1)) return 0;
            any = 1;
            continue;
        }
        if (!css_is_track(p, ln)) return 0;
        any = 1;
    }
    return any;
}

/* each item of a comma list holds, by kind: 1 shadow (box), 2 shadow (text), 3 background
   position, 4 background size, 5 background repeat, 6 image; 7 and 8 a background's origin
   and clip; a mask's 9 origin, 10 clip, 11 mode, 12 image or none, 13 compositing operator */
static int css_is_list_item(int kind, const char *s, size_t n) {
    size_t i = 0, st, ln;
    int lengths = 0, colors = 0, insets = 0, parts = 0;
    while (css_next_part(s, n, &i, &st, &ln)) {
        const char *p = s + st;
        parts++;
        if (kind == 6) { if (parts > 1 || !css_is_image(p, ln)) return 0; continue; }
        if (kind == 12) { if (parts > 1 || !(css_is_image(p, ln) || css_eq_ci(p, ln, "none"))) return 0; continue; }
        if (kind == 9 || kind == 10) {
            if (!(css_eq_ci(p, ln, "border-box") || css_eq_ci(p, ln, "padding-box") || css_eq_ci(p, ln, "content-box") ||
                  css_eq_ci(p, ln, "fill-box") || css_eq_ci(p, ln, "stroke-box") || css_eq_ci(p, ln, "view-box") ||
                  (kind == 10 && css_eq_ci(p, ln, "no-clip")))) return 0;
            continue;
        }
        if (kind == 11) { if (!(css_eq_ci(p, ln, "match-source") || css_eq_ci(p, ln, "alpha") || css_eq_ci(p, ln, "luminance"))) return 0; continue; }
        if (kind == 13) {
            if (!(css_eq_ci(p, ln, "add") || css_eq_ci(p, ln, "subtract") || css_eq_ci(p, ln, "intersect") || css_eq_ci(p, ln, "exclude"))) return 0;
            continue;
        }
        if (kind == 1 || kind == 2) {
            if (kind == 1 && css_eq_ci(p, ln, "inset")) { if (insets++) return 0; continue; }
            if (css_is_color(p, ln)) { if (colors++) return 0; continue; }
            if (!css_is_length(p, ln, 0, 1)) return 0;
            lengths++;
            continue;
        }
        if (kind == 3) {
            if (!(css_eq_ci(p, ln, "left") || css_eq_ci(p, ln, "right") || css_eq_ci(p, ln, "top") ||
                  css_eq_ci(p, ln, "bottom") || css_eq_ci(p, ln, "center") || css_is_length(p, ln, 1, 1))) return 0;
            continue;
        }
        if (kind == 4) {
            if ((css_eq_ci(p, ln, "cover") || css_eq_ci(p, ln, "contain")) && parts == 1) continue;
            if (!(css_eq_ci(p, ln, "auto") || css_is_length(p, ln, 1, 0))) return 0;
            continue;
        }
        if (kind == 7 || kind == 8) {
            /* a box: background-origin's (7), background-clip's (8, text besides) */
            if (!(css_eq_ci(p, ln, "border-box") || css_eq_ci(p, ln, "padding-box") || css_eq_ci(p, ln, "content-box") ||
                  (kind == 8 && css_eq_ci(p, ln, "text")))) return 0;
            continue;
        }
        if (kind == 5) {
            if ((css_eq_ci(p, ln, "repeat-x") || css_eq_ci(p, ln, "repeat-y")) && parts == 1) continue;
            if (!(css_eq_ci(p, ln, "repeat") || css_eq_ci(p, ln, "no-repeat") || css_eq_ci(p, ln, "space") || css_eq_ci(p, ln, "round"))) return 0;
            continue;
        }
    }
    if (kind == 1) return lengths >= 2 && lengths <= 4;
    if (kind == 2) return lengths >= 2 && lengths <= 3;
    if (kind == 3) return parts >= 1 && parts <= 4;
    if (kind == 4 || kind == 5) return parts >= 1 && parts <= 2;
    return parts == 1;
}
static int css_is_list(int kind, const char *s, size_t n) {
    size_t a = 0;
    while (a <= n) {
        size_t b = css_comma(s, n, a);
        if (!css_is_list_item(kind, s + a, b - a)) return 0;
        a = b + 1;
    }
    return 1;
}

/* transform's functions, 2D and 3D */
static int css_is_transform(const char *s, size_t n) {
    static const char *const fns = "translate translatex translatey translatez translate3d scale scalex scaley scalez scale3d rotate rotatex "
                                   "rotatey rotatez rotate3d skew skewx skewy matrix matrix3d perspective";
    size_t i = 0, st, ln;
    int any = 0;
    while (css_next_part(s, n, &i, &st, &ln)) {
        const char *p = s + st;
        size_t f = 0;
        while (f < ln && css_namechar(p[f])) f++;
        if (f == 0 || f >= ln || p[f] != '(' || p[ln - 1] != ')' || f >= 16) return 0;
        char w[16];
        for (size_t k = 0; k < f; k++) w[k] = css_lower(p[k]);
        w[f] = 0;
        if (!css_word_in(w, fns)) return 0;
        any = 1;
    }
    return any;
}

/* an angle: a number with deg, grad, rad or turn, or zero */
static int css_is_angle(const char *s, size_t n) {
    double x;
    size_t used = css_number(s, n, &x);
    if (!used) return 0;
    if (used == n) return x == 0;
    const char *u = s + used;
    size_t un = n - used;
    return css_eq_ci(u, un, "deg") || css_eq_ci(u, un, "grad") || css_eq_ci(u, un, "rad") || css_eq_ci(u, un, "turn");
}

/* filter's and backdrop-filter's functions (Filter Effects 1, 5.1), one or more in turn:
   blur() a length not negative; brightness(), contrast(), grayscale(), invert(),
   opacity(), saturate() and sepia() a number or a percentage not negative; hue-rotate()
   an angle; each of them empty for its default; drop-shadow() two or three lengths (its
   blur, the third, not negative) and a colour before or after them; url() an SVG
   filter's. Their arguments are not separated by commas */
static int css_is_filter(const char *s, size_t n) {
    static const char *const amounts = "brightness contrast grayscale invert opacity saturate sepia";
    size_t i = 0, st, ln;
    int any = 0;
    while (css_next_part(s, n, &i, &st, &ln)) {
        const char *p = s + st;
        size_t f = 0;
        while (f < ln && css_namechar(p[f])) f++;
        if (f == 0 || f >= ln || p[f] != '(' || p[ln - 1] != ')' || f >= 16) return 0;
        char w[16];
        for (size_t k = 0; k < f; k++) w[k] = css_lower(p[k]);
        w[f] = 0;
        any = 1;
        if (strcmp(w, "url") == 0) continue;
        const char *a = p + f + 1;
        size_t an = ln - f - 2;
        if (css_comma(a, an, 0) < an) return 0;
        if (strcmp(w, "drop-shadow") == 0) {
            if (!css_is_list_item(2, a, an)) return 0;
            /* its blur: the third length */
            size_t j = 0, xs, xl;
            int lengths = 0;
            while (css_next_part(a, an, &j, &xs, &xl)) {
                if (css_is_color(a + xs, xl)) continue;
                if (++lengths == 3 && !css_is_length(a + xs, xl, 0, 0)) return 0;
            }
            continue;
        }
        size_t j = 0, xs, xl;
        if (!css_next_part(a, an, &j, &xs, &xl)) {
            if (css_word_in(w, amounts) || strcmp(w, "blur") == 0 || strcmp(w, "hue-rotate") == 0) continue;
            return 0;
        }
        const char *x = a + xs;
        size_t j2 = j, ys, yl;
        if (css_next_part(a, an, &j2, &ys, &yl)) return 0;
        if (strcmp(w, "blur") == 0) { if (!css_is_length(x, xl, 0, 0)) return 0; continue; }
        if (strcmp(w, "hue-rotate") == 0) { if (!css_is_angle(x, xl)) return 0; continue; }
        if (!css_word_in(w, amounts)) return 0;
        double v;
        size_t used = css_number(x, xl, &v);
        if (!used || v < 0 || !(used == xl || (used + 1 == xl && x[used] == '%'))) return 0;
    }
    return any;
}

/* the individual transforms (CSS Transforms 2, 5): translate's one to three lengths (the
   third not a percentage); rotate's angle, about an axis named (x, y or z) or given by
   three numbers; scale's one to three numbers or percentages */
static int css_is_indiv(css_prop p, const char *s, size_t n) {
    size_t i = 0, st, ln;
    int parts = 0, nums = 0, angles = 0, axis = 0;
    while (css_next_part(s, n, &i, &st, &ln)) {
        const char *q = s + st;
        parts++;
        if (p == CSS_PROP_TRANSLATE) {
            if (parts > 3 || !css_is_length(q, ln, parts < 3, 1)) return 0;
            continue;
        }
        double x;
        size_t used = css_number(q, ln, &x);
        if (p == CSS_PROP_SCALE) {
            if (parts > 3 || !used || !(used == ln || (used + 1 == ln && q[used] == '%'))) return 0;
            continue;
        }
        if (css_eq_ci(q, ln, "x") || css_eq_ci(q, ln, "y") || css_eq_ci(q, ln, "z")) { if (axis++ || nums) return 0; continue; }
        if (used == ln) { if (axis || ++nums > 3) return 0; continue; }
        if (!css_is_angle(q, ln) || angles++) return 0;
    }
    if (p == CSS_PROP_ROTATE) return angles == 1 && (nums == 0 || nums == 3);
    return parts >= 1;
}

/* a time (CSS Values 4, 7.3): a number with s or ms, into *ms */
static int css_time_ms(const char *s, size_t n, double *ms) {
    double x;
    size_t used = css_number(s, n, &x);
    if (!used || used == n) return 0;
    if (css_eq_ci(s + used, n - used, "s")) { *ms = x * 1000; return 1; }
    if (css_eq_ci(s + used, n - used, "ms")) { *ms = x; return 1; }
    return 0;
}

/* an easing function (CSS Easing 2): linear, ease and its kinds, step-start, step-end,
   cubic-bezier() with its x values from 0 to 1, steps() with a count (two or more for
   jump-none) and its position, linear() with its stops */
static int css_is_easing(const char *s, size_t n) {
    static const char *const words = "linear ease ease-in ease-out ease-in-out step-start step-end";
    char w[16];
    if (n < sizeof w && css_is_ident(s, n)) {
        for (size_t k = 0; k < n; k++) w[k] = css_lower(s[k]);
        w[n] = 0;
        return css_word_in(w, words);
    }
    size_t open = 0;
    while (open < n && s[open] != '(') open++;
    if (open >= n || s[n - 1] != ')') return 0;
    const char *a = s + open + 1;
    size_t an = n - open - 2, j = 0, xs, xl;
    double v[4];
    int nv = 0;
    if (css_eq_ci(s, open, "cubic-bezier")) {
        while (css_next_part(a, an, &j, &xs, &xl)) {
            if (nv == 4 || css_number(a + xs, xl, &v[nv]) != xl) return 0;
            nv++;
        }
        return nv == 4 && v[0] >= 0 && v[0] <= 1 && v[2] >= 0 && v[2] <= 1;
    }
    if (css_eq_ci(s, open, "steps")) {
        int count = 0, pos = 0, jn = 0;
        while (css_next_part(a, an, &j, &xs, &xl)) {
            const char *q = a + xs;
            if (!count) {
                double c;
                if (css_number(q, xl, &c) != xl || c != (double)(long)c || c < 1) return 0;
                count = (int)c;
                continue;
            }
            if (pos++) return 0;
            if (css_eq_ci(q, xl, "jump-none")) jn = 1;
            else if (!(css_eq_ci(q, xl, "jump-start") || css_eq_ci(q, xl, "jump-end") || css_eq_ci(q, xl, "jump-both") ||
                       css_eq_ci(q, xl, "start") || css_eq_ci(q, xl, "end"))) return 0;
        }
        return count >= 1 + jn;
    }
    if (css_eq_ci(s, open, "linear")) {
        /* its stops: a number, with up to two percentages each */
        size_t b = 0;
        int stops = 0;
        while (b <= an) {
            size_t e = css_comma(a, an, b);
            size_t k = 0, ps, pl;
            int nums = 0, pcts = 0;
            while (css_next_part(a + b, e - b, &k, &ps, &pl)) {
                double x;
                size_t used = css_number(a + b + ps, pl, &x);
                if (used == pl && !nums && !pcts) nums++;
                else if (used && used + 1 == pl && a[b + ps + used] == '%' && nums && pcts < 2) pcts++;
                else return 0;
            }
            if (!nums) return 0;
            stops++;
            if (e >= an) break;
            b = e + 1;
        }
        return stops >= 2;
    }
    return 0;
}

/* an item of an animation's or a transition's list (kind: the property's), valid */
static int css_anim_item(css_prop p, const char *s, size_t n) {
    double x;
    switch (p) {
    case CSS_PROP_ANIMATION_NAME: return css_is_ident(s, n) || css_is_string(s, n);
    case CSS_PROP_ANIMATION_DURATION:
    case CSS_PROP_TRANSITION_DURATION: return (css_time_ms(s, n, &x) && x >= 0) || (p == CSS_PROP_ANIMATION_DURATION && css_eq_ci(s, n, "auto"));
    case CSS_PROP_ANIMATION_DELAY:
    case CSS_PROP_TRANSITION_DELAY: return css_time_ms(s, n, &x);
    case CSS_PROP_ANIMATION_TIMING_FUNCTION:
    case CSS_PROP_TRANSITION_TIMING_FUNCTION: return css_is_easing(s, n);
    case CSS_PROP_ANIMATION_ITERATION_COUNT: return css_eq_ci(s, n, "infinite") || (css_number(s, n, &x) == n && x >= 0);
    case CSS_PROP_ANIMATION_DIRECTION:
        return css_eq_ci(s, n, "normal") || css_eq_ci(s, n, "reverse") || css_eq_ci(s, n, "alternate") || css_eq_ci(s, n, "alternate-reverse");
    case CSS_PROP_ANIMATION_FILL_MODE:
        return css_eq_ci(s, n, "none") || css_eq_ci(s, n, "forwards") || css_eq_ci(s, n, "backwards") || css_eq_ci(s, n, "both");
    case CSS_PROP_ANIMATION_PLAY_STATE: return css_eq_ci(s, n, "running") || css_eq_ci(s, n, "paused");
    case CSS_PROP_TRANSITION_PROPERTY: return css_is_ident(s, n);
    case CSS_PROP_TRANSITION_BEHAVIOR: return css_eq_ci(s, n, "normal") || css_eq_ci(s, n, "allow-discrete");
    default: return 0;
    }
}

/* an animation's or a transition's longhand: its items, a comma between each; none and
   all alone (transition-property's none in a list of one) */
static int css_is_anim_list(css_prop p, const char *s, size_t n) {
    size_t a = 0;
    int items = 0;
    while (a <= n) {
        size_t b = css_comma(s, n, a);
        size_t sa = css_skip_ws(s, b, a), sb = b;
        while (sb > sa && css_ws(s[sb - 1])) sb--;
        if (sb == sa) return 0;
        size_t k = 0, ps, pl;
        css_next_part(s + sa, sb - sa, &k, &ps, &pl);
        if (ps + pl != sb - sa && !(p == CSS_PROP_ANIMATION_TIMING_FUNCTION || p == CSS_PROP_TRANSITION_TIMING_FUNCTION)) return 0;
        if (!css_anim_item(p, s + sa, sb - sa)) return 0;
        if (p == CSS_PROP_TRANSITION_PROPERTY && css_eq_ci(s + sa, sb - sa, "none") && (items || b < n)) return 0;
        items++;
        if (b >= n) break;
        a = b + 1;
    }
    return items > 0;
}

/* content: strings, attr(), counter(), counters(), the quotes' keywords, url() */
/* content's list (Content 3, 2): strings, attr(), counters, images, quotes; then, after a
   solidus, its alternative text for a reader: strings, attr(), counters */
static int css_is_content(const char *s, size_t n) {
    size_t i = 0, st, ln;
    int any = 0, alt = -1;
    while (css_next_part(s, n, &i, &st, &ln)) {
        const char *p = s + st;
        if (ln == 1 && p[0] == '/') { if (alt >= 0 || !any) return 0; alt = 0; continue; }
        if (alt >= 0) {
            if (css_is_string(p, ln) || css_is_fn(p, ln, "attr") || css_is_fn(p, ln, "counter") || css_is_fn(p, ln, "counters")) { alt = 1; continue; }
            return 0;
        }
        if (css_is_string(p, ln) || css_is_fn(p, ln, "attr") || css_is_fn(p, ln, "counter") || css_is_fn(p, ln, "counters") ||
            css_is_fn(p, ln, "url") || css_eq_ci(p, ln, "open-quote") || css_eq_ci(p, ln, "close-quote") ||
            css_eq_ci(p, ln, "no-open-quote") || css_eq_ci(p, ln, "no-close-quote")) { any = 1; continue; }
        return 0;
    }
    return any && alt != 0;
}

/* a grid line: auto, an integer, span and an integer or a name, a name */
static int css_is_grid_line(const char *s, size_t n) {
    size_t i = 0, st, ln;
    int parts = 0, span = 0, num = 0, name = 0, k;
    while (css_next_part(s, n, &i, &st, &ln)) {
        const char *p = s + st;
        parts++;
        if (css_eq_ci(p, ln, "auto")) { if (n != ln + st) return 0; return parts == 1; }
        if (css_eq_ci(p, ln, "span")) { if (span++) return 0; continue; }
        if (css_is_int(p, ln, &k)) { if (num++ || k == 0 || (span && k < 0)) return 0; continue; }
        if (css_is_ident(p, ln)) { if (name++) return 0; continue; }
        return 0;
    }
    return parts > 0 && (num || name);
}

/* grid-template-areas (Grid 1, 7.3): strings, a row each, of as many cells each -- a cell
   a name, or a run of full stops (a null cell) -- every name's cells a rectangle: as many
   as the box its first and last rows and columns make. At most 128 names */
static int css_is_areas(const char *s, size_t n) {
    size_t i = 0, st, ln;
    int rows = 0, cols = -1, nn = 0;
    size_t nmo[128], nml[128];
    int r0[128], r1[128], c0[128], c1[128], cnt[128];
    while (css_next_part(s, n, &i, &st, &ln)) {
        const char *q = s + st;
        if (!css_is_string(q, ln)) return 0;
        int c = 0;
        size_t k = 1;
        while (k + 1 < ln) {
            if (css_ws(q[k])) { k++; continue; }
            size_t b = k;
            if (q[k] == '.') { while (k + 1 < ln && q[k] == '.') k++; c++; continue; }
            while (k + 1 < ln && css_namechar(q[k])) k++;
            if (k == b) return 0;            /* a trash token */
            int a = 0;
            while (a < nn && !(nml[a] == k - b && memcmp(s + nmo[a], q + b, k - b) == 0)) a++;
            if (a == nn) {
                if (nn == 128) return 0;
                nmo[a] = st + b; nml[a] = k - b; r0[a] = r1[a] = rows; c0[a] = c1[a] = c; cnt[a] = 0; nn++;
            }
            if (rows < r0[a]) r0[a] = rows;
            if (rows > r1[a]) r1[a] = rows;
            if (c < c0[a]) c0[a] = c;
            if (c > c1[a]) c1[a] = c;
            cnt[a]++;
            c++;
        }
        if (c == 0 || (cols >= 0 && c != cols)) return 0;
        cols = c;
        rows++;
    }
    for (int a = 0; a < nn; a++) if (cnt[a] != (r1[a] - r0[a] + 1) * (c1[a] - c0[a] + 1)) return 0;
    return rows > 0;
}

/* a colour as an SVG paint or its fallback writes one: one CSS writes, a system colour,
   light-dark(), currentcolor */
static int css_is_colour(const char *s, size_t n) {
    uint32_t c;
    return css_parse_color(s, n, &c) || css_system_color(s, n, 0, &c) || css_scheme_color(s, n, 0, &c) || css_eq_ci(s, n, "currentcolor");
}
/* an SVG paint (SVG 2, 13.2), beside its keywords none and currentcolor: a colour, or
   url() and perhaps a fallback, none or a colour */
static int css_is_paint(const char *s, size_t n) {
    size_t st[3], ln[3];
    size_t k = css_parts(s, n, st, ln, 3);
    if (k == 1) return css_is_fn(s + st[0], ln[0], "url") || css_is_colour(s + st[0], ln[0]);
    if (k != 2 || !css_is_fn(s + st[0], ln[0], "url")) return 0;
    return css_eq_ci(s + st[1], ln[1], "none") || css_is_colour(s + st[1], ln[1]);
}
/* stroke-dasharray's list (SVG 2, 13.5.6): lengths, percentages or numbers, none negative,
   a comma or a space between */
static int css_is_dashes(const char *s, size_t n) {
    size_t i = 0, st, ln;
    int parts = 0;
    while (css_next_part(s, n, &i, &st, &ln)) {
        css_val v;
        if (!css_parse_val(s + st, ln, &v)) return 0;
        int ok = v.unit == CSS_UNIT_NUMBER || v.unit == CSS_UNIT_PX || v.unit == CSS_UNIT_EM || v.unit == CSS_UNIT_REM ||
                 v.unit == CSS_UNIT_PERCENT;
        if (!ok || v.num < 0) return 0;
        parts++;
    }
    return parts > 0;
}

/* one part of a <position> (CSS Values 4, 9.1): a keyword (1 left, 2 center, 3 right, 4 top, 5 bottom) or a
   <length-percentage> (0, its sum in l); -1 when it is neither */
static int css_pos_part(const char *s, size_t n, const css_cenv *e, css_lin *l) {
    memset(l, 0, sizeof *l);
    if (css_eq_ci(s, n, "left")) return 1;
    if (css_eq_ci(s, n, "center")) return 2;
    if (css_eq_ci(s, n, "right")) return 3;
    if (css_eq_ci(s, n, "top")) return 4;
    if (css_eq_ci(s, n, "bottom")) return 5;
    size_t i = 0;
    if (!css_calc_value(s, n, &i, e, 0, l) || css_skip_ws(s, n, i) != n || l->nonlin || l->open) return -1;
    if (l->kind == CSS_CK_NUM) {
        if (l->num != 0) return -1;
        l->kind = CSS_CK_LEN;
        l->num = 0;
    }
    return 0;
}
/* an axis of a position: a keyword's percentage, or a <length-percentage> measured from the far edge when from_end
   (right, bottom: 100% less it) */
static void css_pos_axis(int kw, const css_lin *l, int from_end, css_lin *out) {
    memset(out, 0, sizeof *out);
    if (kw) {
        out->pct = kw == 1 || kw == 4 ? 0 : kw == 2 ? 50 : 100;
        out->kind = CSS_CK_PCT;
        return;
    }
    *out = *l;
    if (from_end) {
        out->pct = 100 - l->pct;
        out->px = -l->px;
        out->kind |= CSS_CK_PCT;
    }
}
/* a <position> of one, two or four parts (object-position's), each axis made a sum of px and a percentage: 1, or 0
   when it is none (three parts, two keywords of one axis, an offset with no side) */
static int css_position_axes(const char *s, size_t n, const css_cenv *e, css_lin *x, css_lin *y) {
    size_t st[5], ln[5], i = 0, k = 0, a, b;
    if (memchr(s, ',', n)) return 0;
    while (k < 5 && css_next_part(s, n, &i, &a, &b)) { st[k] = a; ln[k] = b; k++; }
    if (k == 0 || k == 3 || k > 4) return 0;
    css_lin l[4];
    int kw[4];
    for (size_t j = 0; j < k; j++)
        if ((kw[j] = css_pos_part(s + st[j], ln[j], e, &l[j])) < 0) return 0;
    if (k == 1) {
        if (kw[0] == 4 || kw[0] == 5) { css_pos_axis(2, &l[0], 0, x); css_pos_axis(kw[0], &l[0], 0, y); }
        else { css_pos_axis(kw[0], &l[0], 0, x); css_pos_axis(2, &l[0], 0, y); }
        return 1;
    }
    if (k == 2) {
        int h = kw[0], v = kw[1];
        if (h == 4 || h == 5 || v == 1 || v == 3) {
            /* two keywords, the vertical first or the horizontal second: swapped */
            if (!((h == 4 || h == 5 || h == 2) && (v == 1 || v == 3 || v == 2))) return 0;
            css_pos_axis(v, &l[1], 0, x);
            css_pos_axis(h, &l[0], 0, y);
            return 1;
        }
        if (!(h <= 3) || !(v == 0 || v == 2 || v == 4 || v == 5)) return 0;
        css_pos_axis(h, &l[0], 0, x);
        css_pos_axis(v, &l[1], 0, y);
        return 1;
    }
    /* four: a side and its offset for each axis, in either order */
    if (kw[1] != 0 || kw[3] != 0 || kw[0] == 0 || kw[2] == 0 || kw[0] == 2 || kw[2] == 2) return 0;
    int hi = kw[0] == 1 || kw[0] == 3 ? 0 : 2, vi = 2 - hi;
    if (!(kw[hi] == 1 || kw[hi] == 3) || !(kw[vi] == 4 || kw[vi] == 5)) return 0;
    css_pos_axis(0, &l[hi + 1], kw[hi] == 3, x);
    css_pos_axis(0, &l[vi + 1], kw[vi] == 5, y);
    return 1;
}
/* a layer of background-position (CSS Backgrounds 3's <bg-position>, as Chromium reads it), s[0, n): one, two or four
   parts as object-position's, or three -- two keywords of the two axes, one of them (not center) with its offset after
   it; quirky (a quirks-mode author declaration's, the Quirks Mode Standard's unitless length), a number a length of px.
   Its axes into x and y: 1, or 0 when it is none */
static int css_bg_position_axes(const char *s, size_t n, const css_cenv *e, int quirky, css_lin *x, css_lin *y) {
    size_t st[5], ln[5], i = 0, k = 0, a, b;
    if (memchr(s, ',', n)) return 0;
    while (k < 5 && css_next_part(s, n, &i, &a, &b)) { st[k] = a; ln[k] = b; k++; }
    if (k == 0 || k > 4) return 0;
    vector<char> t;
    for (size_t j = 0; j < k; j++) {
        double q;
        if (j) push(t, ' ');
        append_range(t, s + st[j], ln[j]);
        if (quirky && css_number(s + st[j], ln[j], &q) == ln[j]) append_range(t, "px", 2);
    }
    if (k != 3) return css_position_axes(data(t), len(t), e, x, y);
    i = 0;
    k = 0;
    while (k < 3 && css_next_part(data(t), len(t), &i, &a, &b)) { st[k] = a; ln[k] = b; k++; }
    css_lin l[3];
    int kw[3];
    for (size_t j = 0; j < 3; j++)
        if ((kw[j] = css_pos_part(data(t) + st[j], ln[j], e, &l[j])) < 0) return 0;
    size_t off;
    if (kw[1] == 0 && kw[0] != 0 && kw[0] != 2 && kw[2] != 0) off = 1;
    else if (kw[2] == 0 && kw[1] != 0 && kw[1] != 2 && kw[0] != 0) off = 2;
    else return 0;
    size_t ib = off == 1 ? 2 : 0;
    int ka = kw[off - 1], kb = kw[ib];
    if (ka == 1 || ka == 3) {
        if (kb == 1 || kb == 3) return 0;
        css_pos_axis(0, &l[off], ka == 3, x);
        css_pos_axis(kb, &l[ib], 0, y);
    } else {
        if (kb == 4 || kb == 5) return 0;
        css_pos_axis(0, &l[off], ka == 5, y);
        css_pos_axis(kb, &l[ib], 0, x);
    }
    return 1;
}
/* an axis of a position as Chromium serializes its computed value: a percentage, px, or a calc() of both, the
   percentage first */
static void css_pos_text(const css_lin *l, vector<char> *out) {
    char buf[96];
    double px = l->px == 0 ? 0 : l->px;
    int pct = (l->kind & CSS_CK_PCT) != 0, n;
    if (pct && px != 0) n = snprintf(buf, sizeof buf, "calc(%g%% %c %gpx)", l->pct, px < 0 ? '-' : '+', px < 0 ? -px : px);
    else if (pct) n = snprintf(buf, sizeof buf, "%g%%", l->pct == 0 ? 0 : l->pct);
    else n = snprintf(buf, sizeof buf, "%gpx", px);
    append_range(*out, buf, (size_t)n);
}

/* ---- clip-path's basic shapes and geometry boxes (CSS Shapes 1, 3; CSS Masking 1, 5.1): their computed text as
   Chromium serializes it ---- */

/* a <length-percentage> of a shape, its px with em resolved: 0 when s[0, n) is none, or a plain negative one where neg
   does not let it be (a calc() may be: where it is used it is held at 0) */
static int css_shape_lp(const char *s, size_t n, const css_cenv *e, int neg, css_lin *l) {
    size_t i = 0;
    memset(l, 0, sizeof *l);
    if (!n || !css_calc_value(s, n, &i, e, 0, l) || css_skip_ws(s, n, i) != n || l->nonlin || l->open) return 0;
    if (l->kind == CSS_CK_NUM) {
        if (l->num != 0) return 0;
        l->kind = CSS_CK_LEN;
        l->num = 0;
    }
    if (!neg && !css_is_alpha(s[0]) && (l->px < 0 || l->pct < 0)) return 0;
    return 1;
}
/* a circle's or an ellipse's radius: closest-side (1), farthest-side (2), or a <length-percentage> not below 0 (0, in
   l); -1 when it is none */
static int css_shape_radius(const char *s, size_t n, const css_cenv *e, css_lin *l) {
    memset(l, 0, sizeof *l);
    if (css_eq_ci(s, n, "closest-side")) return 1;
    if (css_eq_ci(s, n, "farthest-side")) return 2;
    return css_shape_lp(s, n, e, 0, l) ? 0 : -1;
}
static void css_radius_text(int k, const css_lin *l, vector<char> *out) {
    if (k == 1) append_range(*out, "closest-side", 12);
    else if (k == 2) append_range(*out, "farthest-side", 13);
    else css_pos_text(l, out);
}
/* circle() or ellipse()'s arguments: its radius (two for an ellipse; or none) then at and a position. Serialized
   with closest-side (both, for an ellipse) left out, the position only when one is given */
static int css_shape_round(const char *s, size_t n, const css_cenv *e, int ellipse, vector<char> *out) {
    size_t st[8], ln[8];
    size_t k = css_parts(s, n, st, ln, 8);
    if (k == 8) return 0;
    size_t at_i = k;
    for (size_t j = 0; j < k; j++)
        if (css_eq_ci(s + st[j], ln[j], "at")) { at_i = j; break; }
    if (at_i != 0 && at_i != (size_t)(ellipse ? 2 : 1)) return 0;
    css_lin r0, r1;
    int k0 = 1, k1 = 1;
    memset(&r0, 0, sizeof r0);
    memset(&r1, 0, sizeof r1);
    if (at_i >= 1 && (k0 = css_shape_radius(s + st[0], ln[0], e, &r0)) < 0) return 0;
    if (at_i >= 2 && (k1 = css_shape_radius(s + st[1], ln[1], e, &r1)) < 0) return 0;
    css_lin px, py;
    int has_pos = at_i < k;
    if (has_pos) {
        if (at_i + 1 >= k) return 0;
        size_t a = st[at_i + 1], b = st[k - 1] + ln[k - 1];
        if (!css_position_axes(s + a, b - a, e, &px, &py)) return 0;
    }
    if (ellipse) append_range(*out, "ellipse(", 8);
    else append_range(*out, "circle(", 7);
    int any = 0;
    if (ellipse ? !(k0 == 1 && k1 == 1) : k0 != 1) {
        css_radius_text(k0, &r0, out);
        if (ellipse) {
            push(*out, ' ');
            css_radius_text(k1, &r1, out);
        }
        any = 1;
    }
    if (has_pos) {
        if (any) push(*out, ' ');
        append_range(*out, "at ", 3);
        css_pos_text(&px, out);
        push(*out, ' ');
        css_pos_text(&py, out);
    }
    push(*out, ')');
    return 1;
}
/* a shape's round: border-radius's syntax, up to four <length-percentage>s not below 0, then a slash and up to four
   more; each list made the four corners' (from the top left) */
static int css_shape_radii(const char *s, size_t n, const css_cenv *e, css_lin *h, css_lin *v) {
    size_t slash = n;
    for (size_t i = 0; i < n; i++) {
        if (s[i] == '(') { i = css_block_end(s, n, i, '(', ')'); continue; }
        if (s[i] == '/') { slash = i; break; }
    }
    for (int w = 0; w < 2; w++) {
        if (w == 1 && slash == n) {
            for (int k = 0; k < 4; k++) v[k] = h[k];
            break;
        }
        const char *q = w == 0 ? s : s + slash + 1;
        size_t qn = w == 0 ? slash : n - slash - 1;
        css_lin *x = w == 0 ? h : v;
        size_t st[5], ln[5];
        size_t k = css_parts(q, qn, st, ln, 5);
        if (k == 0 || k > 4) return 0;
        for (size_t j = 0; j < k; j++)
            if (!css_shape_lp(q + st[j], ln[j], e, 0, &x[j])) return 0;
        if (k == 1) x[1] = x[0];
        if (k <= 2) x[2] = x[0];
        if (k <= 3) x[3] = x[1];
    }
    return 1;
}
static int css_vsame(const vector<char> *x, const vector<char> *y) {
    return len(*x) == len(*y) && (len(*x) == 0 || memcmp(data(*x), data(*y), len(*x)) == 0);
}
/* four values (top, right, bottom, left; or the corners from the top left) as their shortest list, as margin's: the
   last left out while it repeats the one it would be */
static void css_four_text(const css_lin *x, vector<char> *out) {
    vector<char> a, b, c, d;
    css_pos_text(&x[0], &a);
    css_pos_text(&x[1], &b);
    css_pos_text(&x[2], &c);
    css_pos_text(&x[3], &d);
    int k = 4;
    if (css_vsame(&d, &b)) {
        k = 3;
        if (css_vsame(&c, &a)) {
            k = 2;
            if (css_vsame(&b, &a)) k = 1;
        }
    }
    append_range(*out, data(a), len(a));
    if (k >= 2) { push(*out, ' '); append_range(*out, data(b), len(b)); }
    if (k >= 3) { push(*out, ' '); append_range(*out, data(c), len(c)); }
    if (k >= 4) { push(*out, ' '); append_range(*out, data(d), len(d)); }
}
/* inset()'s text: its offsets, then round and its radii unless they are all 0 (the vertical ones after a slash when
   they differ from the horizontal) */
static void css_inset_text(const css_lin *o, int round, const css_lin *rh, const css_lin *rv, vector<char> *out) {
    append_range(*out, "inset(", 6);
    css_four_text(o, out);
    int zero = 1;
    for (int k = 0; round && k < 4; k++)
        if (rh[k].px != 0 || rh[k].pct != 0 || rv[k].px != 0 || rv[k].pct != 0) zero = 0;
    if (round && !zero) {
        vector<char> h, v;
        css_four_text(rh, &h);
        css_four_text(rv, &v);
        append_range(*out, " round ", 7);
        append_range(*out, data(h), len(h));
        if (!css_vsame(&h, &v)) {
            append_range(*out, " / ", 3);
            append_range(*out, data(v), len(v));
        }
    }
    push(*out, ')');
}
/* inset()'s arguments: one to four offsets (below 0 they may be), then round and the radii */
static int css_shape_inset(const char *s, size_t n, const css_cenv *e, css_lin *o, css_lin *rh, css_lin *rv, int *round) {
    size_t st[16], ln[16];
    size_t k = css_parts(s, n, st, ln, 16);
    if (k == 0 || k == 16) return 0;
    size_t r = k;
    for (size_t j = 0; j < k; j++)
        if (css_eq_ci(s + st[j], ln[j], "round")) { r = j; break; }
    if (r == 0 || r > 4) return 0;
    for (size_t j = 0; j < r; j++)
        if (!css_shape_lp(s + st[j], ln[j], e, 1, &o[j])) return 0;
    if (r == 1) o[1] = o[0];
    if (r <= 2) o[2] = o[0];
    if (r <= 3) o[3] = o[1];
    *round = r < k;
    if (*round) {
        if (r + 1 >= k) return 0;
        if (!css_shape_radii(s + st[r + 1], n - st[r + 1], e, rh, rv)) return 0;
    }
    return 1;
}
/* 100% less a sum (an offset from the far side) */
static void css_lin_from_end(const css_lin *a, css_lin *out) {
    *out = *a;
    out->pct = 100 - a->pct;
    out->px = -a->px;
    out->kind |= CSS_CK_PCT;
}
/* xywh() and rect() as the inset() they are (CSS Shapes 1, 3.1): xywh's x and y the left and top offsets, 100% less
   x plus the width and y plus the height the right and bottom; rect's sides from the top left, its right and bottom
   100% less them, auto the box's own edge */
static int css_shape_box(const char *s, size_t n, const css_cenv *e, int xywh, css_lin *o, css_lin *rh, css_lin *rv, int *round) {
    size_t st[16], ln[16];
    size_t k = css_parts(s, n, st, ln, 16);
    if (k < 4 || k == 16) return 0;
    if (k > 4 && !css_eq_ci(s + st[4], ln[4], "round")) return 0;
    css_lin v[4];
    for (int j = 0; j < 4; j++) {
        if (!xywh && css_eq_ci(s + st[j], ln[j], "auto")) {
            memset(&v[j], 0, sizeof v[j]);
            v[j].kind = CSS_CK_PCT;
            v[j].pct = j == 1 || j == 2 ? 100 : 0;
            continue;
        }
        if (!css_shape_lp(s + st[j], ln[j], e, !xywh || j < 2, &v[j])) return 0;
    }
    if (xywh) {
        css_lin sx = v[0], sy = v[1];
        sx.px += v[2].px; sx.pct += v[2].pct; sx.kind |= v[2].kind;
        sy.px += v[3].px; sy.pct += v[3].pct; sy.kind |= v[3].kind;
        o[0] = v[1];
        o[3] = v[0];
        css_lin_from_end(&sx, &o[1]);
        css_lin_from_end(&sy, &o[2]);
    } else {
        o[0] = v[0];
        o[3] = v[3];
        css_lin_from_end(&v[1], &o[1]);
        css_lin_from_end(&v[2], &o[2]);
    }
    *round = k > 4;
    if (*round) {
        if (k == 5) return 0;
        if (!css_shape_radii(s + st[5], n - st[5], e, rh, rv)) return 0;
    }
    return 1;
}
/* polygon()'s arguments: a fill rule and a comma, then points, a comma between each two, each two
   <length-percentage>s. Serialized with nonzero left out, each point's x and y a space apart */
static int css_shape_polygon(const char *s, size_t n, const css_cenv *e, vector<char> *out) {
    append_range(*out, "polygon(", 8);
    size_t a = 0;
    int first = 1, points = 0;
    for (;;) {
        size_t b = css_comma(s, n, a);
        size_t st[3], ln[3];
        size_t k = css_parts(s + a, b - a, st, ln, 3);
        if (first && k == 1 && (css_eq_ci(s + a + st[0], ln[0], "nonzero") || css_eq_ci(s + a + st[0], ln[0], "evenodd"))) {
            if (css_eq_ci(s + a + st[0], ln[0], "evenodd")) append_range(*out, "evenodd, ", 9);
        } else {
            if (k != 2) return 0;
            css_lin x, y;
            if (!css_shape_lp(s + a + st[0], ln[0], e, 1, &x) || !css_shape_lp(s + a + st[1], ln[1], e, 1, &y)) return 0;
            if (points++) append_range(*out, ", ", 2);
            css_pos_text(&x, out);
            push(*out, ' ');
            css_pos_text(&y, out);
        }
        first = 0;
        if (b >= n) break;
        a = b + 1;
    }
    if (!points) return 0;
    push(*out, ')');
    return 1;
}
static int css_path_wsp(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f'; }
static void css_path_num(double x, vector<char> *out) {
    char buf[40];
    int k = snprintf(buf, sizeof buf, " %g", x == 0 ? 0 : x);
    append_range(*out, buf, (size_t)k);
}
/* path data (SVG 2, 9.3) as Chromium serializes a path()'s: each command made absolute, its letter and its numbers a
   space apart, a move's later pairs lines; 0 when it has an error anywhere or does not begin with a move */
static int css_path_norm(const char *s, size_t n, vector<char> *out) {
    double cx = 0, cy = 0, sx = 0, sy = 0;
    size_t i = 0;
    char cmd = 0;
    int first = 1;
    for (;;) {
        while (i < n && css_path_wsp(s[i])) i++;
        if (i >= n) break;
        char c = s[i];
        int letter = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
        if (letter && c != 'e' && c != 'E') {
            cmd = c;
            i++;
        } else {
            /* the command again (a move's pairs after its first lines); a comma may come between */
            if (!cmd || cmd == 'Z' || cmd == 'z') return 0;
            if (c == ',') {
                if (first) return 0;
                i++;
                while (i < n && css_path_wsp(s[i])) i++;
            }
            if (cmd == 'M') cmd = 'L';
            else if (cmd == 'm') cmd = 'l';
        }
        if (first && cmd != 'M' && cmd != 'm') return 0;
        first = 0;
        int rel = cmd >= 'a';
        char up = rel ? (char)(cmd - 32) : cmd;
        int count = up == 'Z' ? 0 : up == 'H' || up == 'V' ? 1 : up == 'M' || up == 'L' || up == 'T' ? 2 : up == 'S' || up == 'Q' ? 4 :
                    up == 'C' ? 6 : up == 'A' ? 7 : -1;
        if (count < 0) return 0;
        double a[7];
        for (int k = 0; k < count; k++) {
            while (i < n && css_path_wsp(s[i])) i++;
            if (k > 0 && i < n && s[i] == ',') {
                i++;
                while (i < n && css_path_wsp(s[i])) i++;
            }
            if (i >= n) return 0;
            if (up == 'A' && (k == 3 || k == 4)) {
                if (s[i] != '0' && s[i] != '1') return 0;
                a[k] = s[i] - '0';
                i++;
                continue;
            }
            size_t used = css_number(s + i, n - i, &a[k]);
            if (!used) return 0;
            i += used;
        }
        if (len(*out)) push(*out, ' ');
        push(*out, up);
        if (up == 'Z') {
            cx = sx;
            cy = sy;
            continue;
        }
        if (up == 'H') { if (rel) a[0] += cx; cx = a[0]; css_path_num(a[0], out); continue; }
        if (up == 'V') { if (rel) a[0] += cy; cy = a[0]; css_path_num(a[0], out); continue; }
        if (up == 'A') {
            if (rel) { a[5] += cx; a[6] += cy; }
            for (int k = 0; k < 7; k++) css_path_num(a[k], out);
            cx = a[5];
            cy = a[6];
            continue;
        }
        /* M L T: one point; S Q: two; C: three */
        for (int k = 0; k < count; k += 2) {
            if (rel) { a[k] += cx; a[k + 1] += cy; }
            css_path_num(a[k], out);
            css_path_num(a[k + 1], out);
        }
        cx = a[count - 2];
        cy = a[count - 1];
        if (up == 'M') { sx = cx; sy = cy; }
    }
    return len(*out) > 0;
}
/* path()'s arguments: a fill rule and a comma, then a string of path data */
static int css_shape_path(const char *s, size_t n, vector<char> *out) {
    size_t b = css_comma(s, n, 0), a = 0;
    int evenodd = 0;
    if (b < n) {
        size_t i = css_skip_ws(s, b, 0), e = b;
        while (e > i && css_ws(s[e - 1])) e--;
        if (css_eq_ci(s + i, e - i, "evenodd")) evenodd = 1;
        else if (!css_eq_ci(s + i, e - i, "nonzero")) return 0;
        a = b + 1;
    }
    size_t i = css_skip_ws(s, n, a), e = n;
    while (e > i && css_ws(s[e - 1])) e--;
    if (!css_is_string(s + i, e - i)) return 0;
    vector<char> d;
    if (!css_path_norm(s + i + 1, e - i - 2, &d)) return 0;
    append_range(*out, "path(", 5);
    if (evenodd) append_range(*out, "evenodd, ", 9);
    push(*out, '"');
    append_range(*out, data(d), len(d));
    append_range(*out, "\")", 2);
    return 1;
}
/* clip-path's value other than none and url(): a basic shape, a geometry box, or both in either order; serialized
   the shape first and a border-box after it left out. 0 when it is none */
static int css_clip_text(const char *s, size_t n, const css_cenv *e, vector<char> *out) {
    static const char *const boxes[7] = { "border-box", "padding-box", "content-box", "margin-box", "fill-box", "stroke-box", "view-box" };
    size_t st[3], ln[3];
    size_t k = css_parts(s, n, st, ln, 3);
    if (k == 0 || k > 2) return 0;
    vector<char> shape;
    int got_shape = 0, box = -1;
    for (size_t j = 0; j < k; j++) {
        const char *q = s + st[j];
        size_t qn = ln[j];
        int bx = -1;
        for (int m = 0; m < 7; m++)
            if (css_eq_ci(q, qn, boxes[m])) bx = m;
        if (bx >= 0) {
            if (box >= 0) return 0;
            box = bx;
            continue;
        }
        if (got_shape) return 0;
        size_t p = 0;
        while (p < qn && q[p] != '(') p++;
        if (p >= qn || q[qn - 1] != ')' || css_block_end(q, qn, p, '(', ')') != qn - 1) return 0;
        const char *a = q + p + 1;
        size_t an = qn - p - 2;
        css_lin o[4], rh[4], rv[4];
        int round = 0;
        if (css_eq_ci(q, p, "circle")) { if (!css_shape_round(a, an, e, 0, &shape)) return 0; }
        else if (css_eq_ci(q, p, "ellipse")) { if (!css_shape_round(a, an, e, 1, &shape)) return 0; }
        else if (css_eq_ci(q, p, "polygon")) { if (!css_shape_polygon(a, an, e, &shape)) return 0; }
        else if (css_eq_ci(q, p, "path")) { if (!css_shape_path(a, an, &shape)) return 0; }
        else if (css_eq_ci(q, p, "inset")) {
            if (!css_shape_inset(a, an, e, o, rh, rv, &round)) return 0;
            css_inset_text(o, round, rh, rv, &shape);
        } else if (css_eq_ci(q, p, "xywh") || css_eq_ci(q, p, "rect")) {
            if (!css_shape_box(a, an, e, css_eq_ci(q, p, "xywh"), o, rh, rv, &round)) return 0;
            css_inset_text(o, round, rh, rv, &shape);
        } else return 0;
        got_shape = 1;
    }
    clear(*out);
    if (got_shape) append_range(*out, data(shape), len(shape));
    if (box >= 0 && !(got_shape && box == 0)) {
        if (got_shape) push(*out, ' ');
        append_range(*out, boxes[box], strlen(boxes[box]));
    }
    return 1;
}

/* clip's rect() (CSS 2.1, 11.1.2; CSS Masking 1, 11), s[0, n) the value: four lengths or autos, all a comma apart or
   all white space apart, as Chromium reads them -- no percentage, a calc() of lengths, a negative one; a number a
   length of px where quirky (a quirks-mode author declaration's, the Quirks Mode Standard's unitless length; once
   read, no other value holds one). Into v (px, its em resolved by e) and au (1 for an auto) */
static int css_clip_rect(const char *s, size_t n, const css_cenv *e, int quirky, double *v, int *au) {
    size_t i = css_skip_ws(s, n, 0), j = n;
    while (j > i && css_ws(s[j - 1])) j--;
    if (j - i < 6 || !css_eq_ci(s + i, 5, "rect(") || s[j - 1] != ')') return 0;
    const char *a = s + i + 5;
    size_t an = j - i - 6, st[5], ln[5], k = 0;
    if (memchr(a, ',', an)) {
        size_t p = 0;
        for (;;) {
            size_t c = css_comma(a, an, p);
            size_t b0 = css_skip_ws(a, c, p), e0 = c, pst[2], pln[2];
            while (e0 > b0 && css_ws(a[e0 - 1])) e0--;
            if (k == 4 || e0 == b0 || css_parts(a + b0, e0 - b0, pst, pln, 2) != 1) return 0;
            st[k] = b0;
            ln[k] = e0 - b0;
            k++;
            if (c >= an) break;
            p = c + 1;
        }
    } else k = css_parts(a, an, st, ln, 5);
    if (k != 4) return 0;
    for (int q = 0; q < 4; q++) {
        const char *t = a + st[q];
        double x;
        v[q] = 0;
        au[q] = css_eq_ci(t, ln[q], "auto");
        if (au[q]) continue;
        if (quirky && css_number(t, ln[q], &x) == ln[q]) { v[q] = x; continue; }
        css_lin l;
        if (!css_shape_lp(t, ln[q], e, 1, &l) || (l.kind & CSS_CK_PCT) || l.pct != 0) return 0;
        v[q] = l.px;
    }
    return 1;
}

/* aspect-ratio's value (CSS Sizing 4, 4.1), s[0, n) not auto alone: a number not below 0, or two with a / between them
   (each may be a calc(), held at 0), and auto before or after them. Its numbers into r (the second 1 where there is
   none): 1, 2 with auto, or 0 when it is none */
static int css_ratio_auto(const char *s, size_t n, size_t *i) {
    size_t a = *i;
    if (a + 4 > n || !css_eq_ci(s + a, 4, "auto") || (a + 4 < n && !css_ws(s[a + 4]))) return 0;
    *i = css_skip_ws(s, n, a + 4);
    return 1;
}
static int css_ratio_num(const char *s, size_t n, size_t *i, double *x) {
    css_cenv e = { 16, 16, -1 };
    css_lin l;
    size_t a = *i;
    if (a >= n || s[a] == '(' || !css_calc_value(s, n, i, &e, 0, &l) || l.kind != CSS_CK_NUM || l.nonlin || l.open) return 0;
    if ((l.num < 0 && !css_is_alpha(s[a])) || (*i < n && !css_ws(s[*i]) && s[*i] != '/')) return 0;
    *x = l.num > 0 ? l.num : 0;
    *i = css_skip_ws(s, n, *i);
    return 1;
}
static int css_ratio_read(const char *s, size_t n, double *r) {
    size_t i = css_skip_ws(s, n, 0);
    int with = css_ratio_auto(s, n, &i);
    r[1] = 1;
    if (!css_ratio_num(s, n, &i, &r[0])) return 0;
    if (i < n && s[i] == '/') {
        i = css_skip_ws(s, n, i + 1);
        if (!css_ratio_num(s, n, &i, &r[1])) return 0;
    }
    if (!with) with = css_ratio_auto(s, n, &i);
    return i < n ? 0 : 1 + with;
}

static int css_text_valid(css_prop p, const char *s, size_t n) {
    size_t i = 0, st, ln;
    int parts = 0, k;
    switch (p) {
    case CSS_PROP_ASPECT_RATIO: {
        double r[2];
        return css_ratio_read(s, n, r) != 0;
    }
    case CSS_PROP_CLIP: {
        css_cenv e = { 16, 16, -1 };
        double v[4];
        int au[4];
        return css_clip_rect(s, n, &e, css_quirk_now, v, au);
    }
    case CSS_PROP_OBJECT_POSITION: {
        css_cenv e = { 16, 16, -1 };
        css_lin x, y;
        return css_position_axes(s, n, &e, &x, &y);
    }
    case CSS_PROP_FILL: case CSS_PROP_STROKE: return css_is_paint(s, n);
    case CSS_PROP_STROKE_DASHARRAY: return css_is_dashes(s, n);
    case CSS_PROP_MASK_IMAGE: return css_is_list(12, s, n);
    case CSS_PROP_MASK_POSITION: return css_is_list(3, s, n);
    case CSS_PROP_MASK_SIZE: return css_is_list(4, s, n);
    case CSS_PROP_MASK_REPEAT: return css_is_list(5, s, n);
    case CSS_PROP_MASK_ORIGIN: return css_is_list(9, s, n);
    case CSS_PROP_MASK_CLIP: return css_is_list(10, s, n);
    case CSS_PROP_MASK_MODE: return css_is_list(11, s, n);
    case CSS_PROP_MASK_COMPOSITE: return css_is_list(13, s, n);
    case CSS_PROP_MARKER_START: case CSS_PROP_MARKER_MID: case CSS_PROP_MARKER_END: {
        /* none (its keyword) or a url() alone */
        size_t cs[2], cl[2];
        return css_parts(s, n, cs, cl, 2) == 1 && css_is_fn(s + cs[0], cl[0], "url");
    }
    case CSS_PROP_PAINT_ORDER: {
        /* normal (its keyword), or fill, stroke and markers each at most once: the first painted first */
        int seen = 0;
        if (memchr(s, ',', n)) return 0;
        while (css_next_part(s, n, &i, &st, &ln)) {
            const char *q = s + st;
            int b = css_eq_ci(q, ln, "fill") ? 1 : css_eq_ci(q, ln, "stroke") ? 2 : css_eq_ci(q, ln, "markers") ? 4 : 0;
            if (!b || (seen & b)) return 0;
            seen |= b;
        }
        return seen != 0;
    }
    case CSS_PROP_D: {
        /* none (its keyword) or path() of a string of path data that reads whole */
        if (!css_is_fn(s, n, "path")) return 0;
        size_t a = css_skip_ws(s, n - 1, 5), e = n - 1;
        while (e > a && css_ws(s[e - 1])) e--;
        if (!css_is_string(s + a, e - a)) return 0;
        vector<char> norm;
        return css_path_norm(s + a + 1, e - a - 2, &norm);
    }
    case CSS_PROP_CLIP_PATH: {
        size_t cs[2], cl[2];
        if (css_parts(s, n, cs, cl, 2) == 1 && css_is_fn(s + cs[0], cl[0], "url")) return 1;
        /* a basic shape, a geometry box, or both */
        css_cenv e = { 16, 16, -1 };
        vector<char> tmp;
        return css_clip_text(s, n, &e, &tmp);
    }
    case CSS_PROP_COLOR_SCHEME: {
        /* [light | dark | <custom-ident>]+ && only? (CSS Color Adjust 1, 2.1): names a space
           apart, no comma among them */
        int only = 0;
        if (memchr(s, ',', n)) return 0;
        while (css_next_part(s, n, &i, &st, &ln)) {
            const char *q = s + st;
            if (!css_is_ident(q, ln) || css_eq_ci(q, ln, "normal") || css_eq_ci(q, ln, "default") || css_eq_ci(q, ln, "none")) return 0;
            if (css_eq_ci(q, ln, "only")) { if (only++) return 0; continue; }
            css_val g;
            if (css_parse_val(q, ln, &g) && css_is_global(&g)) return 0;
            parts++;
        }
        return parts > 0;
    }
    case CSS_PROP_GRID_TEMPLATE_COLUMNS: case CSS_PROP_GRID_TEMPLATE_ROWS: return css_is_tracks(s, n, 0);
    case CSS_PROP_GRID_AUTO_COLUMNS: case CSS_PROP_GRID_AUTO_ROWS:
        while (css_next_part(s, n, &i, &st, &ln)) { parts++; if (!css_is_track(s + st, ln)) return 0; }
        return parts > 0;
    case CSS_PROP_GRID_AUTO_FLOW: {
        int dir = 0, dense = 0;
        while (css_next_part(s, n, &i, &st, &ln)) {
            if (css_eq_ci(s + st, ln, "row") || css_eq_ci(s + st, ln, "column")) { if (dir++) return 0; }
            else if (css_eq_ci(s + st, ln, "dense")) { if (dense++) return 0; }
            else return 0;
        }
        return dir || dense;
    }
    case CSS_PROP_GRID_COLUMN_START: case CSS_PROP_GRID_COLUMN_END: case CSS_PROP_GRID_ROW_START: case CSS_PROP_GRID_ROW_END:
        return css_is_grid_line(s, n);
    case CSS_PROP_GRID_TEMPLATE_AREAS: return css_is_areas(s, n);
    case CSS_PROP_BACKGROUND_IMAGE: return css_is_list(12, s, n);     /* each layer an image or none (CSS Backgrounds 3, 3.3) */
    case CSS_PROP_BACKGROUND_POSITION: {
        /* a list of <bg-position>s, a comma between each two */
        css_cenv e = { 16, 16, -1 };
        size_t a = 0;
        while (a <= n) {
            size_t b = css_comma(s, n, a), i0 = css_skip_ws(s, b, a), i1 = b;
            while (i1 > i0 && css_ws(s[i1 - 1])) i1--;
            css_lin x, y;
            if (!css_bg_position_axes(s + i0, i1 - i0, &e, css_quirk_now, &x, &y)) return 0;
            a = b + 1;
        }
        return 1;
    }
    case CSS_PROP_BACKGROUND_SIZE: return css_is_list(4, s, n);
    case CSS_PROP_BACKGROUND_REPEAT: return css_is_list(5, s, n);
    case CSS_PROP_BACKGROUND_ORIGIN: return css_is_list(7, s, n);
    case CSS_PROP_BACKGROUND_CLIP: return css_is_list(8, s, n);
    case CSS_PROP_FILTER:
    case CSS_PROP_BACKDROP_FILTER: return css_is_filter(s, n);
    case CSS_PROP_PERSPECTIVE: return css_is_length(s, n, 0, 0);
    case CSS_PROP_TRANSLATE:
    case CSS_PROP_ROTATE:
    case CSS_PROP_SCALE: return css_is_indiv(p, s, n);
    case CSS_PROP_ANIMATION_NAME: case CSS_PROP_ANIMATION_DURATION: case CSS_PROP_ANIMATION_TIMING_FUNCTION:
    case CSS_PROP_ANIMATION_DELAY: case CSS_PROP_ANIMATION_ITERATION_COUNT: case CSS_PROP_ANIMATION_DIRECTION:
    case CSS_PROP_ANIMATION_FILL_MODE: case CSS_PROP_ANIMATION_PLAY_STATE: case CSS_PROP_TRANSITION_PROPERTY:
    case CSS_PROP_TRANSITION_DURATION: case CSS_PROP_TRANSITION_TIMING_FUNCTION: case CSS_PROP_TRANSITION_DELAY:
    case CSS_PROP_TRANSITION_BEHAVIOR: return css_is_anim_list(p, s, n);
    case CSS_PROP_BOX_SHADOW: return css_is_list(1, s, n);
    case CSS_PROP_TEXT_SHADOW: return css_is_list(2, s, n);
    case CSS_PROP_TRANSFORM: return css_is_transform(s, n);
    case CSS_PROP_TRANSFORM_ORIGIN:
    case CSS_PROP_PERSPECTIVE_ORIGIN:
        if (p == CSS_PROP_PERSPECTIVE_ORIGIN && css_next_part(s, n, &i, &st, &ln) && css_next_part(s, n, &i, &st, &ln) &&
            css_next_part(s, n, &i, &st, &ln)) return 0;
        i = 0;
        while (css_next_part(s, n, &i, &st, &ln)) {
            parts++;
            const char *q = s + st;
            if (!(css_eq_ci(q, ln, "left") || css_eq_ci(q, ln, "right") || css_eq_ci(q, ln, "top") || css_eq_ci(q, ln, "bottom") ||
                  css_eq_ci(q, ln, "center") || css_is_length(q, ln, 1, 1))) return 0;
        }
        return parts >= 1 && parts <= 3;
    case CSS_PROP_CONTENT: return css_is_content(s, n);
    case CSS_PROP_COUNTER_RESET: case CSS_PROP_COUNTER_INCREMENT: {
        int names = 0, last_name = 0;
        while (css_next_part(s, n, &i, &st, &ln)) {
            if (css_is_int(s + st, ln, &k)) { if (!last_name) return 0; last_name = 0; continue; }
            if (!css_is_ident(s + st, ln) || css_eq_ci(s + st, ln, "none")) return 0;
            names++;
            last_name = 1;
        }
        return names > 0;
    }
    case CSS_PROP_QUOTES:
        while (css_next_part(s, n, &i, &st, &ln)) { parts++; if (!css_is_string(s + st, ln)) return 0; }
        return parts > 0 && parts % 2 == 0;
    case CSS_PROP_LIST_STYLE_TYPE: {
        /* a counter style's name (an identifier) or one string; the predefined names are keywords */
        if (css_is_string(s, n)) return css_string_end(s, n, 0) == n - 1;
        css_val g;
        return css_is_ident(s, n) && !(css_parse_val(s, n, &g) && css_is_global(&g)) && !css_eq_ci(s, n, "default");
    }
    case CSS_PROP_CONTAINER_TYPE: {
        /* size or inline-size, and scroll-state, in either order (one keyword alone is a keyword) */
        int sz = 0, sc = 0;
        if (memchr(s, ',', n)) return 0;
        while (css_next_part(s, n, &i, &st, &ln)) {
            if (css_eq_ci(s + st, ln, "size") || css_eq_ci(s + st, ln, "inline-size")) { if (sz++) return 0; }
            else if (css_eq_ci(s + st, ln, "scroll-state")) { if (sc++) return 0; }
            else return 0;
        }
        return sz == 1 && sc == 1;
    }
    case CSS_PROP_CONTAINER_NAME:
        /* names, each an identifier that is none of none, and, or, not and the CSS-wide keywords */
        if (memchr(s, ',', n)) return 0;
        while (css_next_part(s, n, &i, &st, &ln)) {
            const char *q = s + st;
            css_val g;
            if (!css_is_ident(q, ln) || css_eq_ci(q, ln, "none") || css_eq_ci(q, ln, "and") || css_eq_ci(q, ln, "or") || css_eq_ci(q, ln, "not") ||
                css_eq_ci(q, ln, "default") || (css_parse_val(q, ln, &g) && css_is_global(&g))) return 0;
            parts++;
        }
        return parts > 0;
    default: return 0;
    }
}

/* ---- font-family ---- */

/* font-family's list made the family the module draws with: the first of the list that
   is a web font the page declared, a generic family, or a name of one of the built-in
   faces (src/paint/font.h) -- a name it has no face under is passed over (CSS Fonts 4,
   5), as Chromium passes over a font its machine has not. The word: the web font's name
   (lower case, no spaces), or what names the built-in face Chromium draws the family
   with on a Linux machine whose fonts are these (fontconfig's metric aliases taken):
   serif for serif, cursive, fantasy, Times New Roman and Times (Liberation Serif, the
   default too); sans-serif for sans-serif, Arial, Helvetica and system-ui (Chromium's is
   the desktop's face; Liberation Sans stands in); couriernew for Courier New and Courier
   (Liberation Mono); monospace for the generic family when it is the whole list (the
   list font-size's defaults read), dejavusansmono for it in a longer one and by name
   (DejaVu Sans Mono); dejavusans and dejavuserif by name. A quoted name is no generic
   family. */
static int css_family_of(const char *s, size_t n, const char *faces, css_val *v) {
    static const char *const serif = "timesnewroman times";
    static const char *const sans = "arial helvetica";
    static const char *const courier = "couriernew courier";
    static const char *const named = "dejavusans dejavuserif dejavusansmono";
    int alone = css_comma(s, n, 0) >= n;
    size_t a = 0;
    while (a < n) {
        size_t b = css_comma(s, n, a);
        size_t i = css_skip_ws(s, b, a), e = b;
        while (e > i && css_ws(s[e - 1])) e--;
        int quoted = e > i && (s[i] == '"' || s[i] == '\'');
        if (quoted) { i++; if (e > i && (s[e - 1] == '"' || s[e - 1] == '\'')) e--; }
        char w[48];
        size_t k = 0;
        for (size_t j = i; j < e && k + 1 < sizeof w; j++) if (!css_ws(s[j])) w[k++] = css_lower(s[j]);
        w[k] = 0;
        a = b + 1;
        if (!k) continue;
        if (faces && faces[0] && css_word_in(w, faces) && k < sizeof v->word) { css_word_val(v, w); return 1; }
        if (!quoted) {
            if (strcmp(w, "serif") == 0 || strcmp(w, "cursive") == 0 || strcmp(w, "fantasy") == 0) { css_word_val(v, "serif"); return 1; }
            if (strcmp(w, "sans-serif") == 0 || strcmp(w, "system-ui") == 0) { css_word_val(v, "sans-serif"); return 1; }
            if (strcmp(w, "monospace") == 0) { css_word_val(v, alone ? "monospace" : "dejavusansmono"); return 1; }
        }
        if (css_word_in(w, serif)) { css_word_val(v, "serif"); return 1; }
        if (css_word_in(w, sans)) { css_word_val(v, "sans-serif"); return 1; }
        if (css_word_in(w, courier)) { css_word_val(v, "couriernew"); return 1; }
        if (css_word_in(w, named)) { css_word_val(v, w); return 1; }
    }
    return 0;
}


/* font-family's list as Chromium serializes it, its computed value's text (CSS Fonts 4, 5.1, and Blink's
   SerializeFontFamily): a generic family's keyword in lower case; a family name that is one identifier as it is, any
   other in double quotes (an unquoted name's words joined by one space; a quoted generic family's name kept quoted);
   each after ", " */
static amb_span css_family_text(css_style *s, const char *src, size_t n) {
    static const char *const generic = "serif sans-serif cursive fantasy monospace system-ui math emoji fangsong ui-serif ui-sans-serif "
                                       "ui-monospace ui-rounded";
    vector<char> out;
    size_t a = 0;
    while (a < n) {
        size_t b = css_comma(src, n, a);
        size_t i = css_skip_ws(src, b, a), e = b;
        while (e > i && css_ws(src[e - 1])) e--;
        a = b + 1;
        if (e <= i) continue;
        int quoted = src[i] == '"' || src[i] == '\'';
        vector<char> name;
        if (quoted) {
            char q = src[i];
            for (size_t j = i + 1; j < e && src[j] != q; j++) {
                if (src[j] == '\\' && j + 1 < e) j++;
                push(name, src[j]);
            }
        } else {
            int sp = 0;
            for (size_t j = i; j < e; j++) {
                if (css_ws(src[j])) { sp = 1; continue; }
                if (sp && len(name)) push(name, ' ');
                sp = 0;
                push(name, src[j]);
            }
        }
        if (!len(name)) continue;
        char low[48];
        size_t k = 0;
        for (size_t j = 0; j < len(name) && k + 1 < sizeof low; j++) low[k++] = css_lower(at(name, j));
        low[k] = 0;
        int is_generic = k == len(name) && css_word_in(low, generic);
        if (len(out)) { push(out, ','); push(out, ' '); }
        if (!quoted && is_generic) { append_range(out, low, k); continue; }
        /* one identifier: no space, a letter, an underscore, a hyphen or a non-ASCII byte first (a hyphen's not
           followed by a digit), letters, digits, underscores and hyphens after */
        int ident = 1;
        for (size_t j = 0; j < len(name) && ident; j++) {
            unsigned char c = (unsigned char)at(name, j);
            int ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || c == '-' || c >= 0x80 || (j > 0 && c >= '0' && c <= '9');
            if (!ok) ident = 0;
        }
        if (len(name) > 1 && at(name, 0) == '-' && at(name, 1) >= '0' && at(name, 1) <= '9') ident = 0;
        if (quoted && (is_generic || (k == len(name) && css_word_in(low, "inherit initial unset default revert revert-layer")))) ident = 0;
        if (ident) { append_range(out, data(name), len(name)); continue; }
        push(out, '"');
        for (size_t j = 0; j < len(name); j++) {
            if (at(name, j) == '"' || at(name, j) == '\\') push(out, '\\');
            push(out, at(name, j));
        }
        push(out, '"');
    }
    return text_add(s, data(out), len(out));
}

/* ---- declarations: a name and a value made longhands ---- */

/* a longhand a declaration sets: its value, and its text -- a part of the value (ts, tn),
   the whole value for one a shorthand reset, or text the reader made (mine: in buf) */
typedef struct css_item { css_prop prop; css_val v; uint32_t ts, tn, mine; } css_item;
#define CSS_MAXITEMS 40
typedef struct css_items { int n; uint32_t vn, bn; css_item it[CSS_MAXITEMS]; char buf[2048]; } css_items;

static void css_item_add(css_items *it, css_prop p, const css_val *v, size_t ts, size_t tn) {
    if (it->n == CSS_MAXITEMS) return;
    css_item *x = &it->it[it->n];
    x->prop = p;
    x->v = *v;
    x->ts = (uint32_t)ts;
    x->tn = (uint32_t)tn;
    x->mine = 0;
    it->n++;
}
/* an item whose text the reader made */
static void css_item_made(css_items *it, css_prop p, const css_val *v, const char *t, size_t tn) {
    if (it->n == CSS_MAXITEMS || it->bn + tn > sizeof it->buf) return;
    memcpy(it->buf + it->bn, t, tn);
    css_item_add(it, p, v, it->bn, tn);
    it->it[it->n - 1].mine = 1;
    it->bn += (uint32_t)tn;
}
/* the longhand p reset to its initial value by a shorthand */
static void css_item_reset(css_items *it, css_prop p) {
    css_val v;
    css_word_val(&v, "initial");
    css_item_add(it, p, &v, 0, it->vn);
}

/* a font-family list: names (strings, or identifiers a space apart), a comma between each */
static int css_is_family(const char *s, size_t n) {
    size_t a = 0;
    while (a <= n) {
        size_t b = css_comma(s, n, a), i = css_skip_ws(s, b, a), e = b;
        while (e > i && css_ws(s[e - 1])) e--;
        if (e == i) return 0;
        if (!css_is_string(s + i, e - i))
            for (size_t j = i; j < e; j++) if (!css_namechar(s[j]) && !css_ws(s[j])) return 0;
        a = b + 1;
    }
    return 1;
}

/* ---- quirky values (the Quirks Mode Standard 3.1 and 3.2: CSS Color 4, B; CSS Values 4, C) ----
   A quirks-mode document's author sheets and style attributes may give some properties a colour
   without its # and a length without its unit, as Chromium reads them: the colours color,
   background-color and the border colours (and border-color), the lengths of the margins, the
   paddings and the border widths (and their shorthands margin, padding, border-width), width,
   height and their minimums and maximums, the offsets, font-size, letter-spacing, word-spacing,
   text-indent and vertical-align -- by the property's own name, never through another shorthand
   (border, background, font, inset) or inside a function -- but clip's rect(), whose lengths may be numbers
   (css_clip_rect). css_quirk_now (above): the declaration being read may (css_expand sets it) */

static int css_is_hex(char c) { return css_is_digit(c) || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'); }
static int css_quirky_color_prop(css_prop p) {
    return p == CSS_PROP_COLOR || p == CSS_PROP_BACKGROUND_COLOR || p == CSS_PROP_BORDER_TOP_COLOR || p == CSS_PROP_BORDER_RIGHT_COLOR ||
           p == CSS_PROP_BORDER_BOTTOM_COLOR || p == CSS_PROP_BORDER_LEFT_COLOR;
}
static int css_quirky_length_prop(css_prop p) {
    if (p >= CSS_PROP_MARGIN_TOP && p <= CSS_PROP_BORDER_LEFT_WIDTH) return 1;     /* the margins, paddings, border widths */
    if (p >= CSS_PROP_WIDTH && p <= CSS_PROP_MAX_HEIGHT) return 1;
    if (p >= CSS_PROP_TOP && p <= CSS_PROP_LEFT) return 1;
    return p == CSS_PROP_FONT_SIZE || p == CSS_PROP_LETTER_SPACING || p == CSS_PROP_WORD_SPACING || p == CSS_PROP_TEXT_INDENT ||
           p == CSS_PROP_VERTICAL_ALIGN || p == CSS_PROP_WEBKIT_BORDER_HORIZONTAL_SPACING || p == CSS_PROP_WEBKIT_BORDER_VERTICAL_SPACING;
}
/* a hashless colour: an identifier of 3 or 6 hex digits; or a number token whose integer flag is
   set (no fraction, no exponent), alone or with a unit after it, the integer's digits (its + dropped,
   its leading zeros too; a - makes it none) and the unit, zeros before them to 6 characters, all
   hex digits. 1 and the colour in *out */
static int css_quirky_color(const char *s, size_t n, uint32_t *out) {
    char hex[8];
    size_t k = 0;
    if (n == 0) return 0;
    if (css_is_alpha(s[0]) || s[0] == '_' || s[0] == '-') {
        if (n != 3 && n != 6) return 0;
        for (size_t i = 0; i < n; i++) { if (!css_is_hex(s[i])) return 0; hex[k++] = s[i]; }
    } else {
        size_t i = 0;
        if (s[0] == '+' || s[0] == '-') { if (s[0] == '-') return 0; i++; }
        size_t d0 = i;
        while (i < n && css_is_digit(s[i])) i++;
        if (i == d0 || (i < n && s[i] == '.')) return 0;
        if (i < n && (s[i] == 'e' || s[i] == 'E')) {
            size_t j = i + 1;
            if (j < n && (s[j] == '+' || s[j] == '-')) j++;
            if (j < n && css_is_digit(s[j])) return 0;           /* an exponent: no integer */
        }
        size_t z = d0;
        while (z + 1 < i && s[z] == '0') z++;
        if (i - z + (n - i) > 6) return 0;
        for (size_t q = 0; q < 6 - (i - z) - (n - i); q++) hex[k++] = '0';
        for (size_t q = z; q < n; q++) { if (!css_is_hex(s[q])) return 0; hex[k++] = s[q]; }
    }
    char h[9];
    h[0] = '#';
    memcpy(h + 1, hex, k);
    return css_parse_color(h, k + 1, out);
}
/* the quirky value of the longhand p from s, into v: 1 when p takes one and s is one */
static int css_quirky(css_prop p, const char *s, size_t n, css_val *v) {
    if (css_quirky_color_prop(p)) {
        uint32_t c;
        if (!css_quirky_color(s, n, &c)) return 0;
        memset(v, 0, sizeof *v);
        v->unit = CSS_UNIT_COLOR;
        v->color = c;
        return 1;
    }
    if (!css_quirky_length_prop(p)) return 0;
    double x;
    if (css_number(s, n, &x) != n) return 0;
    memset(v, 0, sizeof *v);
    v->unit = CSS_UNIT_PX;
    v->num = x;
    return css_valid(p, v);
}

/* the alignment properties (Box Alignment 3): justify- and align-content, -items and -self */
static int css_is_align(css_prop p) {
    return p == CSS_PROP_ALIGN_ITEMS || p == CSS_PROP_ALIGN_SELF || p == CSS_PROP_ALIGN_CONTENT || p == CSS_PROP_JUSTIFY_ITEMS ||
           p == CSS_PROP_JUSTIFY_SELF || p == CSS_PROP_JUSTIFY_CONTENT;
}
/* whether s[0, n) begins an alignment's value of two words: a baseline's position or an overflow position */
static int css_align_two(const char *s, size_t n) {
    return css_eq_ci(s, n, "safe") || css_eq_ci(s, n, "unsafe") || css_eq_ci(s, n, "first") || css_eq_ci(s, n, "last");
}
/* an alignment property p's value s[0, n), a keyword: a place or a distribution; first baseline, baseline's other name, and
   last baseline; safe or unsafe before a place, a keyword of both words. flex-start's and flex-end's names are flow-start and
   flow-end, justify-items: legacy's normal (Chromium 159's) */
static int css_align_val(css_prop p, const char *s, size_t n, css_val *v) {
    size_t st[3], ln[3], k = css_parts(s, n, st, ln, 3);
    if (k < 1 || k > 2) return 0;
    const char *pre = "", *a = s + st[0], *b = s + st[k - 1];
    size_t an = ln[0], bn = ln[k - 1];
    if (k == 2) {
        if (!css_align_two(a, an)) return 0;
        if (css_eq_ci(a, an, "first") || css_eq_ci(a, an, "last")) {
            int last = css_eq_ci(a, an, "last");
            if (!css_eq_ci(b, bn, "baseline") || p == CSS_PROP_JUSTIFY_CONTENT || (last && p == CSS_PROP_ALIGN_CONTENT)) return 0;
            css_word_val(v, last ? "last baseline" : "baseline");
            return 1;
        }
        pre = css_eq_ci(a, an, "safe") ? "safe " : "unsafe ";
    }
    if (!css_parse_val(b, bn, v) || !css_valid(p, v)) return 0;
    if (k == 2 && !css_word_in(v->word, CSS_W_SELF " left right")) return 0;
    if (css_is_word(v, "legacy")) css_word_val(v, "normal");
    int flex = css_is_word(v, "flex-start") || css_is_word(v, "flex-end");
    if (!flex && k == 1) return 1;
    char w[48];
    snprintf(w, sizeof w, "%s%s%s", pre, flex ? "flow" : v->word, flex ? v->word + 4 : "");
    css_word_val(v, w);
    return 1;
}
/* text-indent's value with a keyword in it (CSS Text 3, 8.1), s[0, n): a length or a percentage, and hanging, each-line or
   both, in any order. Its keywords, 1 hanging and 2 each-line, and its length in v, its text's place in *a and *an; 0 when it
   is none */
static int css_indent_read(const char *s, size_t n, css_val *v, size_t *a, size_t *an) {
    size_t st[4], ln[4], k = css_parts(s, n, st, ln, 4);
    int words = 0, got = 0;
    if (k < 2 || k > 3) return 0;
    for (size_t q = 0; q < k; q++) {
        int w = css_eq_ci(s + st[q], ln[q], "hanging") ? 1 : css_eq_ci(s + st[q], ln[q], "each-line") ? 2 : 0;
        if (w & words) return 0;
        words |= w;
        if (w) continue;
        if (got || !css_parse_val(s + st[q], ln[q], v) || css_is_global(v) || !css_valid(CSS_PROP_TEXT_INDENT, v)) return 0;
        got = 1;
        *a = st[q];
        *an = ln[q];
    }
    return got ? words : 0;
}
/* a value read for the longhand p: a single value, or the text p keeps; 0 when p does not take it */
static int css_longhand(css_prop p, const char *s, size_t n, css_val *v) {
    p = css_grammar_of(p);
    int g = css_pdefs[p].gram;
    if (g == G_TEXT || g == G_FAMILY) {
        if (css_parse_val(s, n, v)) {
            if (v->unit == CSS_UNIT_AUTO && css_pdefs[p].words && css_word_in("auto", css_pdefs[p].words)) css_word_val(v, "auto");
            if (css_is_global(v) || (v->unit == CSS_UNIT_KEYWORD && css_pdefs[p].words && css_word_in(v->word, css_pdefs[p].words))) return 1;
        }
        if (g == G_FAMILY ? !css_is_family(s, n) : !css_text_valid(p, s, n)) return 0;
        memset(v, 0, sizeof *v);
        v->unit = CSS_UNIT_TEXT;
        return 1;
    }
    if (g == G_RADIUS) {
        /* one length, or two (horizontal, vertical) kept as text */
        size_t st[3], ln[3];
        size_t k = css_parts(s, n, st, ln, 3);
        if (k == 1) return css_parse_val(s, n, v) && (css_is_global(v) || css_is_length(s, n, 1, 0));
        if (k != 2 || !css_is_length(s + st[0], ln[0], 1, 0) || !css_is_length(s + st[1], ln[1], 1, 0)) return 0;
        memset(v, 0, sizeof *v);
        v->unit = CSS_UNIT_TEXT;
        return 1;
    }
    if (g == G_COLOR) {
        /* light-dark(): kept as its text, made a colour by the element's scheme in the cascade */
        uint32_t c;
        if (css_parse_val(s, n, v) && css_valid(p, v)) return 1;
        if (!css_scheme_color(s, n, 0, &c)) return css_quirk_now && css_quirky(p, s, n, v);
        memset(v, 0, sizeof *v);
        v->unit = CSS_UNIT_TEXT;
        return 1;
    }
    if (css_is_align(p)) return css_align_val(p, s, n, v);
    if (p == CSS_PROP_TEXT_INDENT) {
        size_t a, an;
        if (css_indent_read(s, n, v, &a, &an)) {
            memset(v, 0, sizeof *v);
            v->unit = CSS_UNIT_TEXT;
            return 1;
        }
    }
    if (css_parse_val(s, n, v) && css_valid(p, v)) return 1;
    return css_quirk_now && css_quirky(p, s, n, v);
}

static const size_t css_side_of[4][4] = { { 0, 0, 0, 0 }, { 0, 1, 0, 1 }, { 0, 1, 2, 1 }, { 0, 1, 2, 3 } };

/* sides: one to four values for the four longhands base.. (top right bottom left; or the
   corners, top-left top-right bottom-right bottom-left) */
static int css_sides(css_prop base, const char *val, size_t vn, css_items *it) {
    size_t st[CSS_MAXPARTS], ln[CSS_MAXPARTS];
    size_t k = css_parts(val, vn, st, ln, CSS_MAXPARTS);
    if (k == 0 || k > 4) return 0;
    css_val v[4];
    for (size_t j = 0; j < k; j++)
        if (!css_longhand(base, val + st[j], ln[j], &v[j]) || css_is_global(&v[j])) return 0;
    for (int side = 0; side < 4; side++) {
        size_t j = css_side_of[k - 1][side];
        css_item_add(it, (css_prop)(base + side), &v[j], st[j], ln[j]);
    }
    return 1;
}

/* border-radius: one to four radii, and after a / one to four vertical ones */
static int css_radii(const char *val, size_t vn, css_items *it) {
    size_t slash = 0;
    while (slash < vn && val[slash] != '/') slash++;
    if (slash >= vn) return css_sides(CSS_PROP_BORDER_TOP_LEFT_RADIUS, val, vn, it);
    const char *vv = val + slash + 1;
    size_t hs[CSS_MAXPARTS], hl[CSS_MAXPARTS], vs[CSS_MAXPARTS], vl[CSS_MAXPARTS];
    size_t hk = css_parts(val, slash, hs, hl, CSS_MAXPARTS), vk = css_parts(vv, vn - slash - 1, vs, vl, CSS_MAXPARTS);
    if (hk == 0 || hk > 4 || vk == 0 || vk > 4) return 0;
    for (size_t j = 0; j < hk; j++) if (!css_is_length(val + hs[j], hl[j], 1, 0)) return 0;
    for (size_t j = 0; j < vk; j++) if (!css_is_length(vv + vs[j], vl[j], 1, 0)) return 0;
    for (int c = 0; c < 4; c++) {
        css_val v;
        memset(&v, 0, sizeof v);
        v.unit = CSS_UNIT_TEXT;
        size_t a = css_side_of[hk - 1][c], b = css_side_of[vk - 1][c];
        char t[160];
        int tn = snprintf(t, sizeof t, "%.*s %.*s", (int)hl[a], val + hs[a], (int)vl[b], vv + vs[b]);
        if (tn < 0 || (size_t)tn >= sizeof t) return 0;
        css_item_made(it, (css_prop)(CSS_PROP_BORDER_TOP_LEFT_RADIUS + c), &v, t, (size_t)tn);
    }
    return 1;
}

/* border, border-top ... border-left, outline: a width, a style and a colour in any
   order, what is left out reset; side -1 is the four, 4 the outline */
static int css_border(int side, const char *val, size_t vn, css_items *it) {
    size_t st[CSS_MAXPARTS], ln[CSS_MAXPARTS];
    size_t k = css_parts(val, vn, st, ln, CSS_MAXPARTS);
    if (k == 0 || k > 3) return 0;
    css_val width, style, color, v;
    size_t wj = 0, sj = 0, cj = 0;
    int has_width = 0, has_color = 0, has_style = 0;
    css_prop wp = side == 4 ? CSS_PROP_OUTLINE_WIDTH : CSS_PROP_BORDER_TOP_WIDTH;
    css_prop sp = side == 4 ? CSS_PROP_OUTLINE_STYLE : CSS_PROP_BORDER_TOP_STYLE;
    for (size_t j = 0; j < k; j++) {
        uint32_t c;
        if (!css_parse_val(val + st[j], ln[j], &v)) {
            /* light-dark(): kept as its text, made a colour by the element's scheme */
            if (has_color || !css_scheme_color(val + st[j], ln[j], 0, &c)) return 0;
            memset(&color, 0, sizeof color);
            color.unit = CSS_UNIT_TEXT;
            has_color = 1;
            cj = j;
            continue;
        }
        if (css_is_global(&v)) return 0;
        if (v.unit == CSS_UNIT_COLOR || css_is_word(&v, "currentcolor") ||
            (v.unit == CSS_UNIT_KEYWORD && css_system_color(v.word, strlen(v.word), 0, &c))) {
            if (has_color) return 0;
            color = v; has_color = 1; cj = j;
        } else if ((v.unit == CSS_UNIT_KEYWORD || v.unit == CSS_UNIT_AUTO) && css_valid(sp, &v)) {
            if (has_style) return 0;
            style = v; has_style = 1; sj = j;
        } else if (css_valid(wp, &v)) {
            if (has_width) return 0;
            width = v; has_width = 1; wj = j;
        } else return 0;
    }
    int from = side < 0 || side == 4 ? 0 : side, to = side < 0 ? 4 : side == 4 ? 1 : side + 1;
    for (int i = from; i < to; i++) {
        css_prop pw = side == 4 ? CSS_PROP_OUTLINE_WIDTH : (css_prop)(CSS_PROP_BORDER_TOP_WIDTH + i);
        css_prop ps = side == 4 ? CSS_PROP_OUTLINE_STYLE : (css_prop)(CSS_PROP_BORDER_TOP_STYLE + i);
        css_prop pc = side == 4 ? CSS_PROP_OUTLINE_COLOR : (css_prop)(CSS_PROP_BORDER_TOP_COLOR + i);
        if (has_width) css_item_add(it, pw, &width, st[wj], ln[wj]); else css_item_reset(it, pw);
        if (has_style) css_item_add(it, ps, &style, st[sj], ln[sj]); else css_item_reset(it, ps);
        if (has_color) css_item_add(it, pc, &color, st[cj], ln[cj]); else css_item_reset(it, pc);
    }
    return 1;
}

/* the place of a / in p[0, n) that no parentheses hold; n for none */
static size_t css_slash_at(const char *p, size_t n) {
    int depth = 0;
    for (size_t i = 0; i < n; i++) {
        if (p[i] == '(') depth++;
        else if (p[i] == ')' && depth) depth--;
        else if (p[i] == '/' && !depth) return i;
    }
    return n;
}
/* a shorthand's length as an item: with its own text s[a, a + n) where the cascade reads that (a unit still open), else the
   whole declaration's */
static void css_item_len(css_items *it, css_prop p, const css_val *v, size_t a, size_t n, size_t vn) {
    int open = v->unit == CSS_UNIT_CALC;
    css_item_add(it, p, v, open ? a : 0, open ? n : vn);
}
/* font: [style || weight || variant]? size[/line-height] family; what it leaves out is reset */
static int css_font(const char *val, size_t vn, css_items *it) {
    size_t st[CSS_MAXPARTS], ln[CSS_MAXPARTS];
    size_t k = css_parts(val, vn, st, ln, CSS_MAXPARTS);
    css_val style, weight, size, lh, v;
    int have_size = 0;
    css_word_val(&style, "normal");
    css_word_val(&weight, "normal");
    css_word_val(&lh, "normal");
    memset(&size, 0, sizeof size);
    size_t size_j = 0, sa = 0, sn = vn, ha = 0, hn = 0;
    for (size_t j = 0; j < k && !have_size; j++) {
        const char *p = val + st[j];
        size_t pn = ln[j], slash = css_slash_at(p, pn);
        size_j = j;
        if (!css_parse_val(p, slash, &v) || css_is_global(&v)) return 0;
        if (slash == pn && v.unit == CSS_UNIT_KEYWORD && css_word_in(v.word, "italic oblique")) style = v;
        else if (slash == pn && v.unit == CSS_UNIT_KEYWORD && css_word_in(v.word, "normal small-caps")) {}
        else if (slash == pn && css_valid(CSS_PROP_FONT_WEIGHT, &v)) weight = v;
        else if (css_valid(CSS_PROP_FONT_SIZE, &v)) {
            size = v;
            sa = st[j];
            sn = slash;
            have_size = 1;
            /* its line height, after a / that white space may be about */
            if (slash < pn) { ha = sa + slash + 1; hn = pn - slash - 1; }
            else if (j + 1 < k && val[st[j + 1]] == '/') { size_j++; ha = st[j + 1] + 1; hn = ln[j + 1] - 1; }
            if (ha && !hn) {
                if (++size_j >= k) return 0;
                ha = st[size_j];
                hn = ln[size_j];
            }
            if (ha && (!css_parse_val(val + ha, hn, &lh) || !css_valid(CSS_PROP_LINE_HEIGHT, &lh) || css_is_global(&lh))) return 0;
        } else return 0;
    }
    if (!have_size) return 0;     /* caption, menu and the other system fonts: not read */
    /* the family list follows the size (and its line height) */
    size_t after = size_j + 1 < k ? st[size_j + 1] : vn;
    if (after >= vn || !css_is_family(val + after, vn - after)) return 0;
    css_val fam;
    memset(&fam, 0, sizeof fam);
    fam.unit = CSS_UNIT_TEXT;
    css_item_add(it, CSS_PROP_FONT_FAMILY, &fam, after, vn - after);
    css_item_add(it, CSS_PROP_FONT_STYLE, &style, 0, vn);
    css_item_add(it, CSS_PROP_FONT_WEIGHT, &weight, 0, vn);
    css_item_len(it, CSS_PROP_FONT_SIZE, &size, sa, sn, vn);
    css_item_len(it, CSS_PROP_LINE_HEIGHT, &lh, ha, hn, vn);
    return 1;
}

/* background: layers, a comma between each, of an image, a position (and / a size) and a
   repeat; the last layer's colour. Each list longhand an item a layer; what a layer
   leaves out is its initial value */
static int css_background(const char *val, size_t vn, css_items *it) {
    vector<char> img, pos, size, rep, org, clp;
    css_val color;
    memset(&color, 0, sizeof color);
    color.unit = CSS_UNIT_COLOR;
    vector<char> ctext;                                 /* a light-dark() colour's text */
    int layers = 0, any_image = 0, has_color = 0;
    size_t cs = 0, cl = 0, a = 0;
    for (;;) {
        size_t b = css_comma(val, vn, a);
        if (has_color) return 0;                        /* a colour only in the last layer */
        /* the layer's parts, a / a part of its own */
        vector<char> lay;
        for (size_t i = a; i < b; i++) {
            char c = val[i];
            if (c == '(') { size_t e = css_block_end(val, b, i, '(', ')'); size_t stop = e < b ? e + 1 : b; append_range(lay, val + i, stop - i); i = stop - 1; continue; }
            if (c == '"' || c == '\'') { size_t e = css_string_end(val, b, i); size_t stop = e < b ? e + 1 : b; append_range(lay, val + i, stop - i); i = stop - 1; continue; }
            if (c == '/') { append_range(lay, " / ", 3); continue; }
            push(lay, c);
        }
        size_t st[CSS_MAXPARTS], ln[CSS_MAXPARTS];
        size_t k = css_parts(data(lay), len(lay), st, ln, CSS_MAXPARTS);
        int has_img = 0, has_size = 0, has_pos = 0, after_slash = 0, boxes = 0;
        vector<char> limg, lpos, lsize, lrep, lorg, lclp;
        for (size_t j = 0; j < k; j++) {
            const char *p = data(lay) + st[j];
            size_t pn = ln[j];
            uint32_t c;
            if (pn == 1 && p[0] == '/') { if (!has_pos || after_slash || has_size) return 0; after_slash = 1; continue; }
            if (after_slash && (css_eq_ci(p, pn, "cover") || css_eq_ci(p, pn, "contain") || css_eq_ci(p, pn, "auto") || css_is_length(p, pn, 1, 0))) {
                if (len(lsize)) push(lsize, ' ');
                append_range(lsize, p, pn);
                has_size = 1;
                continue;
            }
            if (after_slash) { if (!has_size) return 0; after_slash = 0; }
            if (css_is_image(p, pn) || css_eq_ci(p, pn, "none")) {
                if (has_img) return 0;
                has_img = 1;
                append_range(limg, p, pn);
                if (!css_eq_ci(p, pn, "none")) any_image = 1;
                continue;
            }
            if (css_eq_ci(p, pn, "repeat-x") || css_eq_ci(p, pn, "repeat-y") || css_eq_ci(p, pn, "repeat") || css_eq_ci(p, pn, "no-repeat") ||
                css_eq_ci(p, pn, "space") || css_eq_ci(p, pn, "round")) {
                if (len(lrep)) push(lrep, ' ');
                append_range(lrep, p, pn);
                continue;
            }
            if (css_eq_ci(p, pn, "left") || css_eq_ci(p, pn, "right") || css_eq_ci(p, pn, "top") || css_eq_ci(p, pn, "bottom") ||
                css_eq_ci(p, pn, "center") || css_is_length(p, pn, 1, 1)) {
                if (has_size) return 0;
                if (len(lpos)) push(lpos, ' ');
                append_range(lpos, p, pn);
                has_pos = 1;
                continue;
            }
            if (css_eq_ci(p, pn, "scroll") || css_eq_ci(p, pn, "fixed") || css_eq_ci(p, pn, "local")) continue;
            if (css_eq_ci(p, pn, "border-box") || css_eq_ci(p, pn, "padding-box") || css_eq_ci(p, pn, "content-box") ||
                (boxes == 1 && css_eq_ci(p, pn, "text"))) {
                /* a layer's boxes: the first its origin and its clip, a second its clip */
                if (boxes == 2) return 0;
                if (boxes == 0) append_range(lorg, p, pn);
                clear(lclp);
                append_range(lclp, p, pn);
                boxes++;
                continue;
            }
            if (css_eq_ci(p, pn, "currentcolor")) { if (has_color) return 0; css_word_val(&color, "currentcolor"); has_color = 1; continue; }
            if (css_parse_color(p, pn, &c)) {
                if (has_color) return 0;
                color.unit = CSS_UNIT_COLOR;
                color.color = c;
                has_color = 1;
                continue;
            }
            if (css_scheme_color(p, pn, 0, &c)) {
                /* a system colour (its keyword) or light-dark() (its text), made a colour by the
                   element's scheme in the cascade */
                if (has_color) return 0;
                if (!css_parse_val(p, pn, &color) || color.unit != CSS_UNIT_KEYWORD) {
                    memset(&color, 0, sizeof color);
                    color.unit = CSS_UNIT_TEXT;
                    append_range(ctext, p, pn);
                }
                has_color = 1;
                continue;
            }
            return 0;
        }
        if (after_slash && !has_size) return 0;
        if (layers) { append_range(img, ", ", 2); append_range(pos, ", ", 2); append_range(size, ", ", 2); append_range(rep, ", ", 2); }
        if (has_img) append_range(img, data(limg), len(limg)); else append_range(img, "none", 4);
        if (has_pos) append_range(pos, data(lpos), len(lpos)); else append_range(pos, "0% 0%", 5);
        if (has_size) append_range(size, data(lsize), len(lsize)); else append_range(size, "auto", 4);
        if (len(lrep)) append_range(rep, data(lrep), len(lrep)); else append_range(rep, "repeat", 6);
        if (layers) { append_range(org, ", ", 2); append_range(clp, ", ", 2); }
        if (len(lorg)) append_range(org, data(lorg), len(lorg)); else append_range(org, "padding-box", 11);
        if (len(lclp)) append_range(clp, data(lclp), len(lclp)); else append_range(clp, "border-box", 10);
        layers++;
        if (b >= vn) break;
        a = b + 1;
    }
    (void)cs;
    (void)cl;
    if (color.unit == CSS_UNIT_TEXT) css_item_made(it, CSS_PROP_BACKGROUND_COLOR, &color, data(ctext), len(ctext));
    else css_item_add(it, CSS_PROP_BACKGROUND_COLOR, &color, 0, vn);
    css_val t, none;
    memset(&t, 0, sizeof t);
    t.unit = CSS_UNIT_TEXT;
    css_word_val(&none, "none");
    if (any_image) css_item_made(it, CSS_PROP_BACKGROUND_IMAGE, &t, data(img), len(img));
    else css_item_made(it, CSS_PROP_BACKGROUND_IMAGE, &none, "none", 4);
    css_item_made(it, CSS_PROP_BACKGROUND_POSITION, &t, data(pos), len(pos));
    css_item_made(it, CSS_PROP_BACKGROUND_SIZE, &t, data(size), len(size));
    css_item_made(it, CSS_PROP_BACKGROUND_REPEAT, &t, data(rep), len(rep));
    css_item_made(it, CSS_PROP_BACKGROUND_ORIGIN, &t, data(org), len(org));
    css_item_made(it, CSS_PROP_BACKGROUND_CLIP, &t, data(clp), len(clp));
    return 1;
}

/* mask (CSS Masking 1, 7.15): layers, a comma between each, of a mask reference (an image, a gradient, a mask element's
   url(), none), a position (and / a size), a repeat, a box or two (the first the origin and the clip, a second the clip;
   no-clip a clip), a compositing operator and a mode; each longhand a list, an item a layer, what a layer leaves out its
   initial value */
static int css_mask(const char *val, size_t vn, css_items *it) {
    vector<char> img, pos, size, rep, org, clp, cmp, mode;
    int layers = 0, any_image = 0;
    size_t a = 0;
    for (;;) {
        size_t b = css_comma(val, vn, a);
        /* the layer's parts, a / a part of its own */
        vector<char> lay;
        for (size_t i = a; i < b; i++) {
            char c = val[i];
            if (c == '(') { size_t e = css_block_end(val, b, i, '(', ')'); size_t stop = e < b ? e + 1 : b; append_range(lay, val + i, stop - i); i = stop - 1; continue; }
            if (c == '"' || c == '\'') { size_t e = css_string_end(val, b, i); size_t stop = e < b ? e + 1 : b; append_range(lay, val + i, stop - i); i = stop - 1; continue; }
            if (c == '/') { append_range(lay, " / ", 3); continue; }
            push(lay, c);
        }
        size_t st[CSS_MAXPARTS], ln[CSS_MAXPARTS];
        size_t k = css_parts(data(lay), len(lay), st, ln, CSS_MAXPARTS);
        int has_img = 0, has_size = 0, has_pos = 0, after_slash = 0, boxes = 0, noclip = 0, has_cmp = 0, has_mode = 0;
        vector<char> limg, lpos, lsize, lrep, lorg, lclp, lcmp, lmode;
        for (size_t j = 0; j < k; j++) {
            const char *p = data(lay) + st[j];
            size_t pn = ln[j];
            if (pn == 1 && p[0] == '/') { if (!has_pos || after_slash || has_size) return 0; after_slash = 1; continue; }
            if (after_slash && (css_eq_ci(p, pn, "cover") || css_eq_ci(p, pn, "contain") || css_eq_ci(p, pn, "auto") || css_is_length(p, pn, 1, 0))) {
                if (len(lsize)) push(lsize, ' ');
                append_range(lsize, p, pn);
                has_size = 1;
                continue;
            }
            if (after_slash) { if (!has_size) return 0; after_slash = 0; }
            if (css_is_image(p, pn) || css_eq_ci(p, pn, "none")) {
                if (has_img) return 0;
                has_img = 1;
                append_range(limg, p, pn);
                if (!css_eq_ci(p, pn, "none")) any_image = 1;
                continue;
            }
            if (css_eq_ci(p, pn, "repeat-x") || css_eq_ci(p, pn, "repeat-y") || css_eq_ci(p, pn, "repeat") || css_eq_ci(p, pn, "no-repeat") ||
                css_eq_ci(p, pn, "space") || css_eq_ci(p, pn, "round")) {
                if (len(lrep)) push(lrep, ' ');
                append_range(lrep, p, pn);
                continue;
            }
            if (css_eq_ci(p, pn, "left") || css_eq_ci(p, pn, "right") || css_eq_ci(p, pn, "top") || css_eq_ci(p, pn, "bottom") ||
                css_eq_ci(p, pn, "center") || css_is_length(p, pn, 1, 1)) {
                if (has_size) return 0;
                if (len(lpos)) push(lpos, ' ');
                append_range(lpos, p, pn);
                has_pos = 1;
                continue;
            }
            if (css_eq_ci(p, pn, "no-clip")) {
                if (noclip || boxes == 2) return 0;
                noclip = 1;
                clear(lclp);
                append_range(lclp, p, pn);
                continue;
            }
            if (css_eq_ci(p, pn, "border-box") || css_eq_ci(p, pn, "padding-box") || css_eq_ci(p, pn, "content-box") ||
                css_eq_ci(p, pn, "fill-box") || css_eq_ci(p, pn, "stroke-box") || css_eq_ci(p, pn, "view-box")) {
                /* a layer's boxes: the first its origin and its clip, a second its clip */
                if (boxes == 2 || (boxes == 1 && noclip)) return 0;
                if (boxes == 0) append_range(lorg, p, pn);
                if (!noclip) { clear(lclp); append_range(lclp, p, pn); }
                boxes++;
                continue;
            }
            if (css_eq_ci(p, pn, "add") || css_eq_ci(p, pn, "subtract") || css_eq_ci(p, pn, "intersect") || css_eq_ci(p, pn, "exclude")) {
                if (has_cmp++) return 0;
                append_range(lcmp, p, pn);
                continue;
            }
            if (css_eq_ci(p, pn, "match-source") || css_eq_ci(p, pn, "alpha") || css_eq_ci(p, pn, "luminance")) {
                if (has_mode++) return 0;
                append_range(lmode, p, pn);
                continue;
            }
            return 0;
        }
        if (after_slash && !has_size) return 0;
        if (layers) {
            append_range(img, ", ", 2); append_range(pos, ", ", 2); append_range(size, ", ", 2); append_range(rep, ", ", 2);
            append_range(org, ", ", 2); append_range(clp, ", ", 2); append_range(cmp, ", ", 2); append_range(mode, ", ", 2);
        }
        if (has_img) append_range(img, data(limg), len(limg)); else append_range(img, "none", 4);
        if (has_pos) append_range(pos, data(lpos), len(lpos)); else append_range(pos, "0% 0%", 5);
        if (has_size) append_range(size, data(lsize), len(lsize)); else append_range(size, "auto", 4);
        if (len(lrep)) append_range(rep, data(lrep), len(lrep)); else append_range(rep, "repeat", 6);
        if (len(lorg)) append_range(org, data(lorg), len(lorg)); else append_range(org, "border-box", 10);
        if (len(lclp)) append_range(clp, data(lclp), len(lclp)); else append_range(clp, "border-box", 10);
        if (len(lcmp)) append_range(cmp, data(lcmp), len(lcmp)); else append_range(cmp, "add", 3);
        if (len(lmode)) append_range(mode, data(lmode), len(lmode)); else append_range(mode, "match-source", 12);
        layers++;
        if (b >= vn) break;
        a = b + 1;
    }
    css_val t, none;
    memset(&t, 0, sizeof t);
    t.unit = CSS_UNIT_TEXT;
    css_word_val(&none, "none");
    if (any_image) css_item_made(it, CSS_PROP_MASK_IMAGE, &t, data(img), len(img));
    else css_item_made(it, CSS_PROP_MASK_IMAGE, &none, "none", 4);
    css_item_made(it, CSS_PROP_MASK_POSITION, &t, data(pos), len(pos));
    css_item_made(it, CSS_PROP_MASK_SIZE, &t, data(size), len(size));
    css_item_made(it, CSS_PROP_MASK_REPEAT, &t, data(rep), len(rep));
    css_item_made(it, CSS_PROP_MASK_ORIGIN, &t, data(org), len(org));
    css_item_made(it, CSS_PROP_MASK_CLIP, &t, data(clp), len(clp));
    css_item_made(it, CSS_PROP_MASK_COMPOSITE, &t, data(cmp), len(cmp));
    css_item_made(it, CSS_PROP_MASK_MODE, &t, data(mode), len(mode));
    return 1;
}

/* the text up to the top-level /s of s: its pieces' bounds, at most max; their count */
static size_t css_slashes(const char *s, size_t n, size_t *st, size_t *ln, size_t max) {
    size_t k = 0, a = 0;
    for (size_t i = 0; i <= n && k < max; i++) {
        if (i < n && s[i] == '(') { i = css_block_end(s, n, i, '(', ')'); continue; }
        if (i < n && s[i] != '/') continue;
        size_t b = css_skip_ws(s, i, a), e = i;
        while (e > b && css_ws(s[e - 1])) e--;
        st[k] = b;
        ln[k] = e - b;
        k++;
        a = i + 1;
    }
    return k;
}

/* the shorthands this reads, each with its longhands */
typedef struct css_short { const char *name; uint8_t n; uint8_t p[12]; } css_short;
static const css_short css_shorts[] = {
    { "margin", 4, { CSS_PROP_MARGIN_TOP, CSS_PROP_MARGIN_RIGHT, CSS_PROP_MARGIN_BOTTOM, CSS_PROP_MARGIN_LEFT } },
    { "padding", 4, { CSS_PROP_PADDING_TOP, CSS_PROP_PADDING_RIGHT, CSS_PROP_PADDING_BOTTOM, CSS_PROP_PADDING_LEFT } },
    { "inset", 4, { CSS_PROP_TOP, CSS_PROP_RIGHT, CSS_PROP_BOTTOM, CSS_PROP_LEFT } },
    { "border-width", 4, { CSS_PROP_BORDER_TOP_WIDTH, CSS_PROP_BORDER_RIGHT_WIDTH, CSS_PROP_BORDER_BOTTOM_WIDTH, CSS_PROP_BORDER_LEFT_WIDTH } },
    { "border-style", 4, { CSS_PROP_BORDER_TOP_STYLE, CSS_PROP_BORDER_RIGHT_STYLE, CSS_PROP_BORDER_BOTTOM_STYLE, CSS_PROP_BORDER_LEFT_STYLE } },
    { "border-color", 4, { CSS_PROP_BORDER_TOP_COLOR, CSS_PROP_BORDER_RIGHT_COLOR, CSS_PROP_BORDER_BOTTOM_COLOR, CSS_PROP_BORDER_LEFT_COLOR } },
    { "border-radius", 4, { CSS_PROP_BORDER_TOP_LEFT_RADIUS, CSS_PROP_BORDER_TOP_RIGHT_RADIUS, CSS_PROP_BORDER_BOTTOM_RIGHT_RADIUS,
                            CSS_PROP_BORDER_BOTTOM_LEFT_RADIUS } },
    { "border", 12, { CSS_PROP_BORDER_TOP_WIDTH, CSS_PROP_BORDER_TOP_STYLE, CSS_PROP_BORDER_TOP_COLOR, CSS_PROP_BORDER_RIGHT_WIDTH,
                      CSS_PROP_BORDER_RIGHT_STYLE, CSS_PROP_BORDER_RIGHT_COLOR, CSS_PROP_BORDER_BOTTOM_WIDTH, CSS_PROP_BORDER_BOTTOM_STYLE,
                      CSS_PROP_BORDER_BOTTOM_COLOR, CSS_PROP_BORDER_LEFT_WIDTH, CSS_PROP_BORDER_LEFT_STYLE, CSS_PROP_BORDER_LEFT_COLOR } },
    { "border-top", 3, { CSS_PROP_BORDER_TOP_WIDTH, CSS_PROP_BORDER_TOP_STYLE, CSS_PROP_BORDER_TOP_COLOR } },
    { "border-right", 3, { CSS_PROP_BORDER_RIGHT_WIDTH, CSS_PROP_BORDER_RIGHT_STYLE, CSS_PROP_BORDER_RIGHT_COLOR } },
    { "border-bottom", 3, { CSS_PROP_BORDER_BOTTOM_WIDTH, CSS_PROP_BORDER_BOTTOM_STYLE, CSS_PROP_BORDER_BOTTOM_COLOR } },
    { "border-left", 3, { CSS_PROP_BORDER_LEFT_WIDTH, CSS_PROP_BORDER_LEFT_STYLE, CSS_PROP_BORDER_LEFT_COLOR } },
    { "outline", 3, { CSS_PROP_OUTLINE_WIDTH, CSS_PROP_OUTLINE_STYLE, CSS_PROP_OUTLINE_COLOR } },
    { "font", 5, { CSS_PROP_FONT_FAMILY, CSS_PROP_FONT_STYLE, CSS_PROP_FONT_WEIGHT, CSS_PROP_FONT_SIZE, CSS_PROP_LINE_HEIGHT } },
    { "background", 7, { CSS_PROP_BACKGROUND_COLOR, CSS_PROP_BACKGROUND_IMAGE, CSS_PROP_BACKGROUND_POSITION, CSS_PROP_BACKGROUND_SIZE,
                         CSS_PROP_BACKGROUND_REPEAT, CSS_PROP_BACKGROUND_ORIGIN, CSS_PROP_BACKGROUND_CLIP } },
    { "list-style", 2, { CSS_PROP_LIST_STYLE_TYPE, CSS_PROP_LIST_STYLE_POSITION } },
    { "text-decoration", 1, { CSS_PROP_TEXT_DECORATION } },
    { "overflow", 2, { CSS_PROP_OVERFLOW_X, CSS_PROP_OVERFLOW_Y } },
    { "flex", 3, { CSS_PROP_FLEX_GROW, CSS_PROP_FLEX_SHRINK, CSS_PROP_FLEX_BASIS } },
    { "flex-flow", 2, { CSS_PROP_FLEX_DIRECTION, CSS_PROP_FLEX_WRAP } },
    { "gap", 2, { CSS_PROP_ROW_GAP, CSS_PROP_COLUMN_GAP } },
    { "grid-gap", 2, { CSS_PROP_ROW_GAP, CSS_PROP_COLUMN_GAP } },
    { "place-content", 2, { CSS_PROP_ALIGN_CONTENT, CSS_PROP_JUSTIFY_CONTENT } },
    { "place-items", 2, { CSS_PROP_ALIGN_ITEMS, CSS_PROP_JUSTIFY_ITEMS } },
    { "place-self", 2, { CSS_PROP_ALIGN_SELF, CSS_PROP_JUSTIFY_SELF } },
    { "grid-row", 2, { CSS_PROP_GRID_ROW_START, CSS_PROP_GRID_ROW_END } },
    { "grid-column", 2, { CSS_PROP_GRID_COLUMN_START, CSS_PROP_GRID_COLUMN_END } },
    { "grid-area", 4, { CSS_PROP_GRID_ROW_START, CSS_PROP_GRID_COLUMN_START, CSS_PROP_GRID_ROW_END, CSS_PROP_GRID_COLUMN_END } },
    { "grid-template", 3, { CSS_PROP_GRID_TEMPLATE_ROWS, CSS_PROP_GRID_TEMPLATE_COLUMNS, CSS_PROP_GRID_TEMPLATE_AREAS } },
    { "animation", 8, { CSS_PROP_ANIMATION_NAME, CSS_PROP_ANIMATION_DURATION, CSS_PROP_ANIMATION_TIMING_FUNCTION, CSS_PROP_ANIMATION_DELAY,
                        CSS_PROP_ANIMATION_ITERATION_COUNT, CSS_PROP_ANIMATION_DIRECTION, CSS_PROP_ANIMATION_FILL_MODE,
                        CSS_PROP_ANIMATION_PLAY_STATE } },
    { "transition", 5, { CSS_PROP_TRANSITION_PROPERTY, CSS_PROP_TRANSITION_DURATION, CSS_PROP_TRANSITION_TIMING_FUNCTION,
                         CSS_PROP_TRANSITION_DELAY, CSS_PROP_TRANSITION_BEHAVIOR } },
    { "marker", 3, { CSS_PROP_MARKER_START, CSS_PROP_MARKER_MID, CSS_PROP_MARKER_END } },
    { "container", 2, { CSS_PROP_CONTAINER_NAME, CSS_PROP_CONTAINER_TYPE } },
    { "mask", 8, { CSS_PROP_MASK_IMAGE, CSS_PROP_MASK_POSITION, CSS_PROP_MASK_SIZE, CSS_PROP_MASK_REPEAT, CSS_PROP_MASK_ORIGIN,
                   CSS_PROP_MASK_CLIP, CSS_PROP_MASK_COMPOSITE, CSS_PROP_MASK_MODE } },
    /* CSS Logical 1's shorthands: a start and an end (one value both); a border's width, style and colour for both
       sides of an axis, or for one side */
    { "margin-block", 2, { CSS_PROP_MARGIN_BLOCK_START, CSS_PROP_MARGIN_BLOCK_END } },
    { "margin-inline", 2, { CSS_PROP_MARGIN_INLINE_START, CSS_PROP_MARGIN_INLINE_END } },
    { "padding-block", 2, { CSS_PROP_PADDING_BLOCK_START, CSS_PROP_PADDING_BLOCK_END } },
    { "padding-inline", 2, { CSS_PROP_PADDING_INLINE_START, CSS_PROP_PADDING_INLINE_END } },
    { "inset-block", 2, { CSS_PROP_INSET_BLOCK_START, CSS_PROP_INSET_BLOCK_END } },
    { "inset-inline", 2, { CSS_PROP_INSET_INLINE_START, CSS_PROP_INSET_INLINE_END } },
    { "border-block-width", 2, { CSS_PROP_BORDER_BLOCK_START_WIDTH, CSS_PROP_BORDER_BLOCK_END_WIDTH } },
    { "border-block-style", 2, { CSS_PROP_BORDER_BLOCK_START_STYLE, CSS_PROP_BORDER_BLOCK_END_STYLE } },
    { "border-block-color", 2, { CSS_PROP_BORDER_BLOCK_START_COLOR, CSS_PROP_BORDER_BLOCK_END_COLOR } },
    { "border-inline-width", 2, { CSS_PROP_BORDER_INLINE_START_WIDTH, CSS_PROP_BORDER_INLINE_END_WIDTH } },
    { "border-inline-style", 2, { CSS_PROP_BORDER_INLINE_START_STYLE, CSS_PROP_BORDER_INLINE_END_STYLE } },
    { "border-inline-color", 2, { CSS_PROP_BORDER_INLINE_START_COLOR, CSS_PROP_BORDER_INLINE_END_COLOR } },
    { "border-block", 6, { CSS_PROP_BORDER_BLOCK_START_WIDTH, CSS_PROP_BORDER_BLOCK_START_STYLE, CSS_PROP_BORDER_BLOCK_START_COLOR,
                           CSS_PROP_BORDER_BLOCK_END_WIDTH, CSS_PROP_BORDER_BLOCK_END_STYLE, CSS_PROP_BORDER_BLOCK_END_COLOR } },
    { "border-inline", 6, { CSS_PROP_BORDER_INLINE_START_WIDTH, CSS_PROP_BORDER_INLINE_START_STYLE, CSS_PROP_BORDER_INLINE_START_COLOR,
                            CSS_PROP_BORDER_INLINE_END_WIDTH, CSS_PROP_BORDER_INLINE_END_STYLE, CSS_PROP_BORDER_INLINE_END_COLOR } },
    { "border-block-start", 3, { CSS_PROP_BORDER_BLOCK_START_WIDTH, CSS_PROP_BORDER_BLOCK_START_STYLE, CSS_PROP_BORDER_BLOCK_START_COLOR } },
    { "border-block-end", 3, { CSS_PROP_BORDER_BLOCK_END_WIDTH, CSS_PROP_BORDER_BLOCK_END_STYLE, CSS_PROP_BORDER_BLOCK_END_COLOR } },
    { "border-inline-start", 3, { CSS_PROP_BORDER_INLINE_START_WIDTH, CSS_PROP_BORDER_INLINE_START_STYLE, CSS_PROP_BORDER_INLINE_START_COLOR } },
    { "border-inline-end", 3, { CSS_PROP_BORDER_INLINE_END_WIDTH, CSS_PROP_BORDER_INLINE_END_STYLE, CSS_PROP_BORDER_INLINE_END_COLOR } },
    { "border-spacing", 2, { CSS_PROP_WEBKIT_BORDER_HORIZONTAL_SPACING, CSS_PROP_WEBKIT_BORDER_VERTICAL_SPACING } },
};
#define CSS_NSHORTS (int)(sizeof css_shorts / sizeof css_shorts[0])

static const char *css_short_name(int i) { return css_shorts[i].name; }

static int css_short_of(const char *name, size_t nn) {
    if (!css_ready) css_order_make();
    int c = css_name_find(name, nn);
    return c < 0 ? -c - 1 : -1;
}

/* the longhand a property's other name names: grid-row-gap, grid-column-gap */
static int css_alias_of(const char *name, size_t nn) {
    if (css_eq_ci(name, nn, "grid-row-gap")) return CSS_PROP_ROW_GAP;
    if (css_eq_ci(name, nn, "grid-column-gap")) return CSS_PROP_COLUMN_GAP;
    /* word-wrap and -epub-word-break, Chromium's other names of overflow-wrap and word-break; -webkit-line-break's
       values are read in css_expand */
    if (css_eq_ci(name, nn, "word-wrap")) return CSS_PROP_OVERFLOW_WRAP;
    if (css_eq_ci(name, nn, "-epub-word-break")) return CSS_PROP_WORD_BREAK;
    if (css_eq_ci(name, nn, "-webkit-line-break")) return CSS_PROP_LINE_BREAK;
    return -1;
}

/* animation's and transition's shorthands (CSS Animations 1, 3.10; CSS Transitions 1,
   2.5): each item of the comma-separated list one animation (transition), its parts in
   any order: the first time its duration and the second its delay, an easing, and the
   rest each its own longhand's (a count, a direction, a fill mode, a play state; a
   transition's behaviour); a keyword the first longhand that takes it and has none yet
   takes, so that what is left is the animation's name (the transition's property). Each
   longhand's list as text, what an item leaves out its initial value */
static int css_anim_short(int transition, const char *val, size_t vn, css_items *it) {
    static const css_prop ap[8] = { CSS_PROP_ANIMATION_NAME, CSS_PROP_ANIMATION_DURATION, CSS_PROP_ANIMATION_TIMING_FUNCTION,
                                    CSS_PROP_ANIMATION_DELAY, CSS_PROP_ANIMATION_ITERATION_COUNT, CSS_PROP_ANIMATION_DIRECTION,
                                    CSS_PROP_ANIMATION_FILL_MODE, CSS_PROP_ANIMATION_PLAY_STATE };
    static const css_prop tp[5] = { CSS_PROP_TRANSITION_PROPERTY, CSS_PROP_TRANSITION_DURATION, CSS_PROP_TRANSITION_TIMING_FUNCTION,
                                    CSS_PROP_TRANSITION_DELAY, CSS_PROP_TRANSITION_BEHAVIOR };
    static const char *const adef[8] = { "none", "0s", "ease", "0s", "1", "normal", "none", "running" };
    static const char *const tdef[5] = { "all", "0s", "ease", "0s", "normal" };
    int nl = transition ? 5 : 8;
    vector<char> l0, l1, l2, l3, l4, l5, l6, l7;
    size_t a = 0;
    int items = 0;
    while (a <= vn) {
        size_t b = css_comma(val, vn, a);
        size_t st[CSS_MAXPARTS], ln[CSS_MAXPARTS];
        size_t k = css_parts(val + a, b - a, st, ln, CSS_MAXPARTS);
        /* each longhand's part in this item: its start and length, unset at -1 */
        long ps[8], pl[8];
        for (int q = 0; q < 8; q++) { ps[q] = -1; pl[q] = 0; }
        int times = 0;
        for (size_t j = 0; j < k; j++) {
            const char *x = val + a + st[j];
            size_t xl = ln[j];
            double ms;
            int slot = -1;
            if (css_time_ms(x, xl, &ms)) {
                if (times == 2) return 0;
                slot = times++ == 0 ? 1 : 3;
                if (slot == 1 && ms < 0) return 0;
            } else if (css_is_easing(x, xl) && ps[2] < 0) slot = 2;
            else if (!transition && ps[4] < 0 && css_anim_item(CSS_PROP_ANIMATION_ITERATION_COUNT, x, xl)) slot = 4;
            else if (!transition && ps[5] < 0 && css_anim_item(CSS_PROP_ANIMATION_DIRECTION, x, xl)) slot = 5;
            else if (!transition && ps[6] < 0 && css_anim_item(CSS_PROP_ANIMATION_FILL_MODE, x, xl)) slot = 6;
            else if (!transition && ps[7] < 0 && css_anim_item(CSS_PROP_ANIMATION_PLAY_STATE, x, xl)) slot = 7;
            else if (transition && ps[4] < 0 && css_anim_item(CSS_PROP_TRANSITION_BEHAVIOR, x, xl)) slot = 4;
            else if (ps[0] < 0 && (transition ? css_is_ident(x, xl) : css_anim_item(CSS_PROP_ANIMATION_NAME, x, xl))) slot = 0;
            if (slot < 0 || ps[slot] >= 0) return 0;
            ps[slot] = (long)(a + st[j]);
            pl[slot] = (long)xl;
        }
        /* a transition of none: none alone in the list */
        if (transition && ps[0] >= 0 && css_eq_ci(val + ps[0], (size_t)pl[0], "none") && (items || b < vn)) return 0;
        for (int q = 0; q < nl; q++) {
            vector<char> *l = q == 0 ? &l0 : q == 1 ? &l1 : q == 2 ? &l2 : q == 3 ? &l3 : q == 4 ? &l4 : q == 5 ? &l5 : q == 6 ? &l6 : &l7;
            if (items) append_range(*l, ", ", 2);
            if (ps[q] >= 0) append_range(*l, val + ps[q], (size_t)pl[q]);
            else if (transition) append_range(*l, tdef[q], strlen(tdef[q]));
            else append_range(*l, adef[q], strlen(adef[q]));
        }
        items++;
        if (b >= vn) break;
        a = b + 1;
    }
    if (!items) return 0;
    css_val t;
    memset(&t, 0, sizeof t);
    t.unit = CSS_UNIT_TEXT;
    for (int q = 0; q < nl; q++) {
        vector<char> *l = q == 0 ? &l0 : q == 1 ? &l1 : q == 2 ? &l2 : q == 3 ? &l3 : q == 4 ? &l4 : q == 5 ? &l5 : q == 6 ? &l6 : &l7;
        css_item_made(it, transition ? tp[q] : ap[q], &t, data(*l), len(*l));
    }
    return 1;
}

/* place-content, place-items and place-self (Box Alignment 3): the alignment across the lines and the one along them, of
   one or two words each; one for both -- but a baseline of place-content's, start along the lines */
static int css_place(const css_short *d, const char *val, size_t vn, css_items *it) {
    size_t st[5], ln[5], k = css_parts(val, vn, st, ln, 5);
    css_val v, w;
    if (k < 1 || k > 4) return 0;
    size_t a = k > 1 && css_align_two(val + st[0], ln[0]) ? 2 : 1, b = k > a ? a : 0;
    size_t vl = st[a - 1] + ln[a - 1] - st[0], wl = st[k - 1] + ln[k - 1] - st[b];
    if (!css_longhand((css_prop)d->p[0], val + st[0], vl, &v) || css_is_global(&v)) return 0;
    if (k == a && d->p[0] == CSS_PROP_ALIGN_CONTENT && css_is_word(&v, "baseline")) css_word_val(&w, "start");
    else if (!css_longhand((css_prop)d->p[1], val + st[b], wl, &w) || css_is_global(&w)) return 0;
    css_item_add(it, (css_prop)d->p[0], &v, st[0], vl);
    css_item_add(it, (css_prop)d->p[1], &w, st[b], wl);
    return 1;
}

/* a shorthand's value read into its longhands: 0 when it is none it takes */
static int css_short_read(int sh, const char *val, size_t vn, css_items *it) {
    const css_short *d = &css_shorts[sh];
    size_t st[CSS_MAXPARTS], ln[CSS_MAXPARTS];
    size_t k;
    css_val v, w;
    switch (sh) {
    case 0: case 1: case 2: case 3: case 4: case 5: return css_sides((css_prop)d->p[0], val, vn, it);
    case 6: return css_radii(val, vn, it);
    case 7: return css_border(-1, val, vn, it);
    case 8: case 9: case 10: case 11: return css_border(sh - 8, val, vn, it);
    case 12: return css_border(4, val, vn, it);
    case 13: return css_font(val, vn, it);
    case 14: return css_background(val, vn, it);
    case 15: {
        /* list-style: a type, a position, an image (read past); none is the type's */
        int typ = 0, posn = 0;
        k = css_parts(val, vn, st, ln, CSS_MAXPARTS);
        for (size_t j = 0; j < k; j++) {
            if (css_is_fn(val + st[j], ln[j], "url")) continue;
            if (css_parse_val(val + st[j], ln[j], &v) && !css_is_global(&v) && css_valid(CSS_PROP_LIST_STYLE_POSITION, &v)) {
                if (posn++) return 0;
                css_item_add(it, CSS_PROP_LIST_STYLE_POSITION, &v, st[j], ln[j]);
            } else if (css_longhand(CSS_PROP_LIST_STYLE_TYPE, val + st[j], ln[j], &v) && !css_is_global(&v)) {
                if (typ++) return 0;
                css_item_add(it, CSS_PROP_LIST_STYLE_TYPE, &v, st[j], ln[j]);
            } else return 0;
        }
        if (!typ) { css_word_val(&w, "disc"); css_item_add(it, CSS_PROP_LIST_STYLE_TYPE, &w, 0, vn); }
        if (!posn) css_item_reset(it, CSS_PROP_LIST_STYLE_POSITION);
        return 1;
    }
    case 16: {
        /* text-decoration: its line (the colour, style and thickness read past) */
        int line = 0;
        k = css_parts(val, vn, st, ln, CSS_MAXPARTS);
        for (size_t j = 0; j < k; j++) {
            if (!css_parse_val(val + st[j], ln[j], &v) || css_is_global(&v)) return 0;
            if (css_valid(CSS_PROP_TEXT_DECORATION, &v)) { if (!line++) css_item_add(it, CSS_PROP_TEXT_DECORATION, &v, st[j], ln[j]); }
        }
        if (!line) { css_word_val(&w, "none"); css_item_add(it, CSS_PROP_TEXT_DECORATION, &w, 0, vn); }
        return 1;
    }
    case 17: case 19: case 20: case 21: case 22: case 23: case 24: case 52: {
        /* two longhands: one value for both (overflow, gap, border-spacing; css_place) or two; flex-flow's in any order */
        if (sh >= 22 && sh <= 24) return css_place(d, val, vn, it);
        k = css_parts(val, vn, st, ln, CSS_MAXPARTS);
        if (k == 0 || k > 2) return 0;
        if (sh == 19) {
            int dir = 0, wrap = 0;
            for (size_t j = 0; j < k; j++) {
                if (!css_parse_val(val + st[j], ln[j], &v) || css_is_global(&v)) return 0;
                if (css_valid(CSS_PROP_FLEX_DIRECTION, &v)) { if (dir++) return 0; css_item_add(it, CSS_PROP_FLEX_DIRECTION, &v, st[j], ln[j]); }
                else if (css_valid(CSS_PROP_FLEX_WRAP, &v)) { if (wrap++) return 0; css_item_add(it, CSS_PROP_FLEX_WRAP, &v, st[j], ln[j]); }
                else return 0;
            }
            if (!dir) css_item_reset(it, CSS_PROP_FLEX_DIRECTION);
            if (!wrap) css_item_reset(it, CSS_PROP_FLEX_WRAP);
            return 1;
        }
        if (!css_longhand((css_prop)d->p[0], val + st[0], ln[0], &v) || css_is_global(&v)) return 0;
        size_t j2 = k == 2 ? 1 : 0;
        if (!css_longhand((css_prop)d->p[1], val + st[j2], ln[j2], &w) || css_is_global(&w)) return 0;
        css_item_add(it, (css_prop)d->p[0], &v, st[0], ln[0]);
        css_item_add(it, (css_prop)d->p[1], &w, st[j2], ln[j2]);
        return 1;
    }
    case 18: {
        /* flex: none, auto, or a grow factor, a shrink factor and a basis (a number alone
           is a grow factor with a basis of 0%) */
        css_val g, s, b;
        memset(&g, 0, sizeof g); g.unit = CSS_UNIT_NUMBER; g.num = 1;
        s = g;
        memset(&b, 0, sizeof b); b.unit = CSS_UNIT_PERCENT; b.num = 0;
        size_t bj = 0;
        int basis = 0;
        if (css_eq_ci(val, vn, "none")) { g.num = 0; s.num = 0; b.unit = CSS_UNIT_AUTO; }
        else if (css_eq_ci(val, vn, "auto")) b.unit = CSS_UNIT_AUTO;
        else {
            k = css_parts(val, vn, st, ln, CSS_MAXPARTS);
            if (k == 0 || k > 3) return 0;
            int nums = 0;
            for (size_t j = 0; j < k; j++) {
                if (!css_parse_val(val + st[j], ln[j], &v) || css_is_global(&v)) return 0;
                if (v.unit == CSS_UNIT_NUMBER && !(basis && nums == 1) && nums < 2 && !(v.num == 0 && nums == 2)) {
                    if (v.num < 0) return 0;
                    if (nums == 0) g.num = v.num; else s.num = v.num;
                    nums++;
                    continue;
                }
                if (basis || !css_valid(CSS_PROP_FLEX_BASIS, &v)) return 0;
                b = v;
                bj = j;
                basis = 1;
            }
        }
        css_item_add(it, CSS_PROP_FLEX_GROW, &g, 0, vn);
        css_item_add(it, CSS_PROP_FLEX_SHRINK, &s, 0, vn);
        css_item_len(it, CSS_PROP_FLEX_BASIS, &b, basis ? st[bj] : 0, basis ? ln[bj] : vn, vn);
        return 1;
    }
    case 25: case 26: {
        /* grid-row, grid-column: a start line, and after a / an end line (a name alone is both) */
        k = css_slashes(val, vn, st, ln, 3);
        if (k == 0 || k > 2) return 0;
        if (!css_longhand((css_prop)d->p[0], val + st[0], ln[0], &v) || css_is_global(&v)) return 0;
        css_item_add(it, (css_prop)d->p[0], &v, st[0], ln[0]);
        if (k == 2) {
            if (!css_longhand((css_prop)d->p[1], val + st[1], ln[1], &w) || css_is_global(&w)) return 0;
            css_item_add(it, (css_prop)d->p[1], &w, st[1], ln[1]);
        } else if (css_is_ident(val + st[0], ln[0]) && !css_eq_ci(val + st[0], ln[0], "auto")) css_item_add(it, (css_prop)d->p[1], &v, st[0], ln[0]);
        else { css_val au; memset(&au, 0, sizeof au); au.unit = CSS_UNIT_TEXT; css_item_made(it, (css_prop)d->p[1], &au, "auto", 4); }
        return 1;
    }
    case 27: {
        /* grid-area: row-start / column-start / row-end / column-end; a part left out is the
           one it pairs with when that is a name (column-start and row-end row-start's,
           column-end column-start's), else auto (Grid 1, 8.4) */
        k = css_slashes(val, vn, st, ln, 5);
        if (k == 0 || k > 4) return 0;
        for (size_t j = 0; j < 4; j++) {
            css_val x;
            if (j < k) {
                if (!css_longhand((css_prop)d->p[j], val + st[j], ln[j], &x) || css_is_global(&x)) return 0;
                css_item_add(it, (css_prop)d->p[j], &x, st[j], ln[j]);
                continue;
            }
            size_t f = j == 3 && k >= 2 ? 1 : 0;
            if (css_is_ident(val + st[f], ln[f]) && !css_eq_ci(val + st[f], ln[f], "auto") && !css_eq_ci(val + st[f], ln[f], "span")) {
                if (!css_longhand((css_prop)d->p[j], val + st[f], ln[f], &x)) return 0;
                css_item_add(it, (css_prop)d->p[j], &x, st[f], ln[f]);
            } else { memset(&x, 0, sizeof x); x.unit = CSS_UNIT_TEXT; css_item_made(it, (css_prop)d->p[j], &x, "auto", 4); }
        }
        return 1;
    }
    case 28: {
        /* grid-template: none; rows / columns; or the areas' strings, each row's after its
           string with its line names, and after a / the columns (Grid 1, 7.4) */
        if (css_eq_ci(val, vn, "none")) {
            css_word_val(&v, "none");
            css_item_add(it, CSS_PROP_GRID_TEMPLATE_ROWS, &v, 0, vn);
            css_item_add(it, CSS_PROP_GRID_TEMPLATE_COLUMNS, &v, 0, vn);
            css_item_add(it, CSS_PROP_GRID_TEMPLATE_AREAS, &v, 0, vn);
            return 1;
        }
        k = css_slashes(val, vn, st, ln, 3);
        if (k == 0 || k > 2) return 0;
        size_t q = css_skip_ws(val, st[0] + ln[0], st[0]);
        int strings = 0;
        for (size_t j = st[0]; j < st[0] + ln[0]; j++) if (val[j] == '"' || val[j] == '\'') strings = 1;
        if (!strings) {
            if (k != 2) return 0;
            if (!css_longhand(CSS_PROP_GRID_TEMPLATE_ROWS, val + st[0], ln[0], &v) || !css_longhand(CSS_PROP_GRID_TEMPLATE_COLUMNS, val + st[1], ln[1], &w)) return 0;
            css_item_add(it, CSS_PROP_GRID_TEMPLATE_ROWS, &v, st[0], ln[0]);
            css_item_add(it, CSS_PROP_GRID_TEMPLATE_COLUMNS, &w, st[1], ln[1]);
            css_word_val(&v, "none");
            css_item_add(it, CSS_PROP_GRID_TEMPLATE_AREAS, &v, 0, vn);
            return 1;
        }
        /* the strings are the areas; the rows their sizes (auto where none is given) and
           the line names about them. state: 0 before a string, 1 after one, 2 after its size */
        char rows[1024], areas[1024];
        size_t rn = 0, an = 0, e0 = st[0] + ln[0];
        int state = 0;
        while (q < e0) {
            size_t b = q, e;
            if (val[q] == '"' || val[q] == '\'') {
                e = css_string_end(val, e0, q);
                if (e >= e0) return 0;
                if (state == 1) { if (rn + 5 > sizeof rows) return 0; memcpy(rows + rn, "auto ", 5); rn += 5; }
                if (an + (e - b) + 2 > sizeof areas) return 0;
                memcpy(areas + an, val + b, e - b + 1);
                an += e - b + 1;
                areas[an++] = ' ';
                state = 1;
            } else if (val[q] == '[') {
                e = css_block_end(val, e0, q, '[', ']');
                if (e >= e0) return 0;
                if (state == 1) { if (rn + 5 > sizeof rows) return 0; memcpy(rows + rn, "auto ", 5); rn += 5; state = 2; }
                if (rn + (e - b) + 2 > sizeof rows) return 0;
                memcpy(rows + rn, val + b, e - b + 1);
                rn += e - b + 1;
                rows[rn++] = ' ';
            } else {
                /* a row's size: to the next white space, a function's parentheses kept whole */
                size_t z = q;
                while (z < e0 && !css_ws(val[z])) { if (val[z] == '(') z = css_block_end(val, e0, z, '(', ')'); if (z < e0) z++; }
                e = z - 1;
                if (state != 1 || !css_is_track(val + b, e - b + 1) || rn + (e - b) + 2 > sizeof rows) return 0;
                memcpy(rows + rn, val + b, e - b + 1);
                rn += e - b + 1;
                rows[rn++] = ' ';
                state = 2;
            }
            q = css_skip_ws(val, e0, e + 1);
        }
        if (state == 1) { if (rn + 4 > sizeof rows) return 0; memcpy(rows + rn, "auto", 4); rn += 4; }
        while (rn > 0 && rows[rn - 1] == ' ') rn--;
        while (an > 0 && areas[an - 1] == ' ') an--;
        if (!css_is_areas(areas, an) || !css_is_tracks(rows, rn, 0)) return 0;
        css_val tv;
        memset(&tv, 0, sizeof tv);
        tv.unit = CSS_UNIT_TEXT;
        if (k == 2) {
            if (!css_longhand(CSS_PROP_GRID_TEMPLATE_COLUMNS, val + st[1], ln[1], &w) || css_is_global(&w)) return 0;
            css_item_add(it, CSS_PROP_GRID_TEMPLATE_COLUMNS, &w, st[1], ln[1]);
        } else { css_word_val(&w, "none"); css_item_add(it, CSS_PROP_GRID_TEMPLATE_COLUMNS, &w, 0, vn); }
        css_item_made(it, CSS_PROP_GRID_TEMPLATE_ROWS, &tv, rows, rn);
        css_item_made(it, CSS_PROP_GRID_TEMPLATE_AREAS, &tv, areas, an);
        return 1;
    }
    case 29: return css_anim_short(0, val, vn, it);
    case 30: return css_anim_short(1, val, vn, it);
    case 31:
        /* marker (SVG 2, 13.7.4): none or one url(), each of marker-start, -mid and -end's */
        if (!css_longhand(CSS_PROP_MARKER_START, val, vn, &v) || css_is_global(&v)) return 0;
        for (int q = 0; q < 3; q++) css_item_add(it, (css_prop)d->p[q], &v, 0, vn);
        return 1;
    case 32: {
        /* container: a name (or none), and after a / a type (CSS Conditional 5, 6.1.3) */
        k = css_slashes(val, vn, st, ln, 3);
        if (k == 0 || k > 2 || !ln[0]) return 0;
        if (!css_longhand(CSS_PROP_CONTAINER_NAME, val + st[0], ln[0], &v) || css_is_global(&v)) return 0;
        css_item_add(it, CSS_PROP_CONTAINER_NAME, &v, st[0], ln[0]);
        if (k == 2) {
            if (!css_longhand(CSS_PROP_CONTAINER_TYPE, val + st[1], ln[1], &w) || css_is_global(&w)) return 0;
            css_item_add(it, CSS_PROP_CONTAINER_TYPE, &w, st[1], ln[1]);
        } else css_item_reset(it, CSS_PROP_CONTAINER_TYPE);
        return 1;
    }
    case 33: return css_mask(val, vn, it);
    case 34: case 35: case 36: case 37: case 38: case 39: case 40: case 41: case 42: case 43: case 44: case 45: {
        /* a flow-relative pair: a start and an end, one value both */
        k = css_parts(val, vn, st, ln, CSS_MAXPARTS);
        if (k == 0 || k > 2) return 0;
        if (!css_longhand((css_prop)d->p[0], val + st[0], ln[0], &v) || css_is_global(&v)) return 0;
        size_t j2 = k == 2 ? 1 : 0;
        if (!css_longhand((css_prop)d->p[1], val + st[j2], ln[j2], &w) || css_is_global(&w)) return 0;
        css_item_add(it, (css_prop)d->p[0], &v, st[0], ln[0]);
        css_item_add(it, (css_prop)d->p[1], &w, st[j2], ln[j2]);
        return 1;
    }
    default: {
        /* border-block, border-inline and their sides: border-top's value, made each side's (its width, style and
           colour, what it leaves out reset) */
        css_items one;
        one.n = 0;
        one.bn = 0;
        one.vn = (uint32_t)vn;
        if (sh < 46 || sh > 51 || !css_border(0, val, vn, &one) || one.n != 3) return 0;
        for (int q = 0; q < d->n; q++) {
            css_item x = one.it[q % 3];
            css_item_add(it, (css_prop)d->p[q], &x.v, x.ts, x.tn);
        }
        return 1;
    }
    }
}

/* a declaration's longhands and their values: 0 when it is none this reads */
static int css_expand(const char *name, size_t nn, const char *val, size_t vn, css_items *it) {
    it->n = 0;
    it->bn = 0;
    it->vn = (uint32_t)vn;
    css_val g;
    int global = vn >= 5 && vn <= 12 && css_parse_val(val, vn, &g) && css_is_global(&g);
    int sh = css_short_of(name, nn);
    if (sh >= 0) {
        if (global) {
            for (int k = 0; k < css_shorts[sh].n; k++) css_item_add(it, (css_prop)css_shorts[sh].p[k], &g, 0, vn);
            return 1;
        }
        /* quirky values (a quirks-mode document's author sheet): through the four sides' shorthands of
           the margins, the paddings, the border widths and colours alone, and border-spacing's lengths */
        css_quirk_now = css_quirk_read && css_word_in(css_shorts[sh].name, "margin padding border-width border-color border-spacing");
        int ok = css_short_read(sh, val, vn, it);
        css_quirk_now = 0;
        return ok;
    }
    if ((nn == 20 && css_eq_ci(name, nn, "-webkit-text-combine")) || (nn == 24 && css_eq_ci(name, nn, "-webkit-text-orientation"))) {
        /* Chromium's old names: -webkit-text-combine's horizontal is text-combine-upright's all (all is not its own), and
           -webkit-text-orientation is text-orientation's (vertical-right its mixed) */
        int comb = nn == 20;
        css_prop cp = comb ? CSS_PROP_TEXT_COMBINE_UPRIGHT : CSS_PROP_TEXT_ORIENTATION;
        const char *from = comb ? "horizontal" : "vertical-right", *to = comb ? "all" : "mixed";
        css_val cv;
        if (css_eq_ci(val, vn, from)) { css_word_val(&cv, to); css_item_made(it, cp, &cv, to, strlen(to)); return 1; }
        if ((comb && css_eq_ci(val, vn, "all")) || !css_longhand(cp, val, vn, &cv)) return 0;
        css_item_add(it, cp, &cv, 0, vn);
        return 1;
    }
    if (nn == 18 && css_eq_ci(name, nn, "-webkit-line-break")) {
        /* Chromium's old name of line-break: its keywords but anywhere, and after-white-space, which line-break by its own
           name refuses (measured) */
        css_val cv;
        if (css_eq_ci(val, vn, "anywhere") || !css_longhand(CSS_PROP_LINE_BREAK, val, vn, &cv)) return 0;
        css_item_add(it, CSS_PROP_LINE_BREAK, &cv, 0, vn);
        return 1;
    }
    if (nn == 10 && css_eq_ci(name, nn, "line-break") && css_eq_ci(val, vn, "after-white-space")) return 0;
    int p = css_prop_of(name, nn);
    if (p < 0) p = css_alias_of(name, nn);
    if (p < 0) return 0;
    css_val v;
    /* a longhand by its own name may take a quirky value; by another (an alias, a -webkit- one), never */
    css_quirk_now = css_quirk_read && p < CSS_NPROPS && css_eq_ci(name, nn, css_pdefs[p].name);
    int ok = css_longhand((css_prop)p, val, vn, &v);
    css_quirk_now = 0;
    if (!ok) return 0;
    css_item_add(it, (css_prop)p, &v, 0, vn);
    return 1;
}

/* the value holds var() */
static int css_has_var(const char *s, size_t n) {
    for (size_t i = 0; i + 4 <= n; i++)
        if (css_lower(s[i]) == 'v' && css_lower(s[i + 1]) == 'a' && css_lower(s[i + 2]) == 'r' && s[i + 3] == '(' &&
            (i == 0 || !css_namechar(s[i - 1]))) return 1;
    return 0;
}

static void css_add_decl(css_style *s, uint32_t rule, css_prop prop, const css_val *v, int important, const char *text, size_t tn,
                         uint32_t word) {
    amb_span t = text_add(s, text, tn);
    uint32_t w = word ? word : v->unit == CSS_UNIT_KEYWORD ? names_intern(s, v->word, strlen(v->word)) : 0;
    css_decl_h h = decl_new(s);
    s->decl[h.index].prop = prop;
    s->decl[h.index].important = (uint8_t)important;
    s->decl[h.index].unit = v->unit;
    s->decl[h.index].num = v->num;
    s->decl[h.index].color = v->color;
    s->decl[h.index].word = w;
    s->decl[h.index].text = t;
    decls_append(s, rule, h.index);
}

/* the text v[0, n) is no value (CSS Syntax 3, 8.2), though it is taken as written: a string in it is broken by its line's
   end (that may be past n, among the white space up to end), a url() is a bad one, a bracket closes that none opened, or a !
   stands in none. The parsers of the other values take none such */
static int css_value_broken(const char *v, size_t n, size_t end) {
    char close[64];
    int k = 0;
    for (size_t i = 0; i < n; i++) {
        char c = v[i];
        if (c == '!' && !k && !(i && i + 2 < n && v[i - 1] == '<' && v[i + 1] == '-' && v[i + 2] == '-')) return 1;     /* (a <!-- is one token) */
        if (!(css_scan[(unsigned char)c] & CSS_B_BLOCK)) continue;
        if (c == '\\') i++;
        else if (c == '"' || c == '\'') {
            i = css_string_end(v, n, i);
            if (i < n && v[i] != c) return 1;
            for (size_t j = n; i >= n && j < end; j++) if (v[j] == '\n' || v[j] == '\r' || v[j] == '\f') return 1;
        } else if (c == '(' && css_url_at(v, n, i)) {
            size_t e = css_url_end(v, n, i);
            for (i = css_skip_ws(v, e, i + 1); i < e; i++) {
                if (v[i] == '"' || v[i] == '\'' || v[i] == '(' || (css_ws(v[i]) && css_skip_ws(v, e, i) < e)) return 1;
                if (v[i] == '\\') i++;
            }
            i = e;
        } else if (c == '(' || c == '[' || c == '{') {
            if (k == 64) return 1;
            close[k++] = c == '(' ? ')' : c == '[' ? ']' : '}';
        } else if (!k || close[--k] != c) return 1;
    }
    return 0;
}
/* a declaration: its name and value, its shorthand expanded */
static void css_declaration(css_style *s, uint32_t rule, const char *name, size_t nn, const char *val, size_t vn) {
    int important = 0;
    size_t end = vn;
    while (vn && css_ws(val[vn - 1])) vn--;
    if (vn >= 9 && css_eq_ci(val + vn - 9, 9, "important")) {
        size_t b = vn - 9;
        while (b && css_ws(val[b - 1])) b--;
        if (b && val[b - 1] == '!') {
            important = 1;
            vn = b - 1;
            while (vn && css_ws(val[vn - 1])) vn--;
        }
    }
    size_t vs = css_skip_ws(val, vn, 0);
    val += vs;
    vn -= vs;
    end -= vs;
    if (nn == 0) return;
    css_val v;
    memset(&v, 0, sizeof v);
    if (nn > 2 && name[0] == '-' && name[1] == '-') {
        /* a custom property: its value as written, var() and all, read in the cascade */
        if (css_value_broken(val, vn, end)) return;
        v.unit = CSS_UNIT_TEXT;
        uint32_t w = names_intern(s, name, nn);
        css_add_decl(s, rule, CSS_PROP_CUSTOM, &v, important, val, vn, w);
        return;
    }
    if (vn == 0) return;
    if (css_has_var(val, vn)) {
        /* each longhand waits for the cascade: the value whole, and a shorthand's name */
        if (css_value_broken(val, vn, end)) return;
        v.unit = CSS_UNIT_VAR;
        int sh = css_short_of(name, nn);
        if (sh >= 0) {
            char ln[32];
            snprintf(ln, sizeof ln, "%s", css_shorts[sh].name);
            uint32_t w = names_intern(s, ln, strlen(ln));
            for (int k = 0; k < css_shorts[sh].n; k++) css_add_decl(s, rule, (css_prop)css_shorts[sh].p[k], &v, important, val, vn, w);
            return;
        }
        int p = css_prop_of(name, nn);
        if (p < 0) p = css_alias_of(name, nn);
        if (p >= 0) css_add_decl(s, rule, (css_prop)p, &v, important, val, vn, 0);
        return;
    }
    css_items it;
    if (!css_expand(name, nn, val, vn, &it)) return;
    for (int k = 0; k < it.n; k++) {
        css_item x = it.it[k];
        if (x.mine) css_add_decl(s, rule, x.prop, &x.v, important, it.buf + x.ts, x.tn, 0);
        else css_add_decl(s, rule, x.prop, &x.v, important, val + x.ts, x.tn, 0);
    }
}

/* a declaration block: name: value; ... An at-rule in one (a style attribute's: a style rule's are css_nest_lead's to
   part) is passed over, to its block's end or its ; */
static void css_parse_block(css_style *s, uint32_t rule, const char *t, size_t n) {
    size_t d = 0;
    while (d < n) {
        d = css_skip_ws(t, n, d);
        size_t e = d;
        while (e < n) {
            char c = t[e];
            if (!(css_scan[(unsigned char)c] & CSS_B_DECL)) { e++; continue; }
            if (c == ';') break;
            if (c == '(') e = css_block_end(t, n, e, '(', ')');
            else if (c == '[') e = css_block_end(t, n, e, '[', ']');
            else if (c == '{') { e = css_block_end(t, n, e, '{', '}'); if (t[d] == '@') break; }
            else if (c == '\\') e++;
            else e = css_string_end(t, n, e);
            if (e < n) e++;
        }
        size_t colon = d;
        while (colon < e && t[colon] != ':') colon++;
        if (colon < e) {
            size_t na = css_skip_ws(t, colon, d), nb = colon;
            while (nb > na && css_ws(t[nb - 1])) nb--;
            css_declaration(s, rule, t + na, nb - na, t + colon + 1, e - colon - 1);
        }
        d = e + 1;
    }
}


/* ---- specificity (Selectors 4, 17) ---- */

/* a complex selector's compounds, left to right, each with the combinator before it
   (0 for the first); 0 when it is not a selector this reads */
static size_t css_split(const char *s, size_t n, css_part *parts, size_t max) {
    size_t k = 0, i = css_skip_ws(s, n, 0);
    char comb = 0;
    while (i < n) {
        if (k == max) return 0;
        size_t b = i;
        for (;;) {
            while (i < n && !(css_scan[(unsigned char)s[i]] & CSS_B_PART)) i++;
            if (i >= n) break;
            if (s[i] == '[') i = css_block_end(s, n, i, '[', ']');
            else if (s[i] == '(') i = css_block_end(s, n, i, '(', ')');
            else if (s[i] == '\\') { i = css_escape_end(s, n, i); continue; }
            else break;
            if (i < n) i++;
        }
        if (i == b) return 0;
        parts[k].start = (uint32_t)b;
        parts[k].len = (uint32_t)(i - b);
        parts[k].comb = comb;
        k++;
        size_t j = css_skip_ws(s, n, i);
        if (j >= n) return k;
        comb = ' ';
        if (s[j] == '>' || s[j] == '+' || s[j] == '~') {
            comb = s[j];
            j = css_skip_ws(s, n, j + 1);
            if (j >= n) return 0;
        }
        i = j;
    }
    return k;
}

static uint32_t css_spec_list(const char *s, size_t n, int depth);
/* two specificities added, a component no more than 255: one that passes it stays there, and what was to be added with it is
   lost (as Chromium reckons them) */
static uint32_t css_spec_add(uint32_t sum, uint32_t one) {
    uint32_t both = sum + one;
    for (uint32_t c = 0xff0000; c; c >>= 8) if ((both & c) < (sum & c)) return sum | c;
    return both;
}
/* where the selector list of an :nth-child()'s or an :nth-last-child()'s argument begins (An+B of S), or n */
static size_t css_nth_of(const char *s, size_t n) {
    for (size_t i = 1; i + 3 < n; i++) {
        if (s[i] == '(' || s[i] == '"' || s[i] == '\'' || s[i] == '.') return n;
        if (css_ws(s[i - 1]) && css_lower(s[i]) == 'o' && css_lower(s[i + 1]) == 'f' && !css_namechar(s[i + 2]) && s[i + 2] != '\\') return i + 2;
    }
    return n;
}

static uint32_t css_spec_compound(const char *s, size_t n, int depth) {
    enum { A = 65536, B = 256, C = 1 };         /* an id; a class, an attribute, a pseudo-class; a type, a pseudo-element */
    uint32_t sum = 0;
    if (depth > CSS_MAX_NESTING) return 0;
    size_t i = 0;
    while (i < n) {
        char ch = s[i];
        if (ch == '*') { i++; continue; }
        if (css_namechar(ch) || ch == '\\') { sum = css_spec_add(sum, C); i = css_name_end(s, n, i); continue; }
        if (ch == '#' || ch == '.') { sum = css_spec_add(sum, ch == '#' ? A : B); i = css_name_end(s, n, i + 1); continue; }
        if (ch == '[') { sum = css_spec_add(sum, B); i = css_block_end(s, n, i, '[', ']') + 1; continue; }
        if (ch == ':') {
            int element = i + 1 < n && s[i + 1] == ':';
            i += element ? 2 : 1;
            size_t pb = i;
            while (i < n && css_namechar(s[i])) i++;
            const char *ps = s + pb;
            size_t pn = i - pb;
            if (i < n && s[i] == '(') {
                size_t e = css_block_end(s, n, i, '(', ')');
                if (e >= n) return sum;
                if (css_eq_ci(ps, pn, "where")) {}
                else if (css_eq_ci(ps, pn, "not") || css_eq_ci(ps, pn, "is") || css_eq_ci(ps, pn, "has"))
                    sum = css_spec_add(sum, css_spec_list(s + i + 1, e - i - 1, depth + 1));
                /* :host(), :host-context(): a pseudo-class and their argument; ::slotted(): a pseudo-element and
                   its argument (CSS Scoping 1, 3.2, 3.3); ::part(): a pseudo-element */
                else if (!element && (css_eq_ci(ps, pn, "host") || css_eq_ci(ps, pn, "host-context")))
                    sum = css_spec_add(sum, css_spec_add(B, css_spec_list(s + i + 1, e - i - 1, depth + 1)));
                else if (element && css_eq_ci(ps, pn, "slotted")) sum = css_spec_add(sum, css_spec_add(C, css_spec_list(s + i + 1, e - i - 1, depth + 1)));
                /* :nth-child(An+B of S): a pseudo-class and its list */
                else if (!element && css_nth_of(s + i + 1, e - i - 1) < e - i - 1) {
                    size_t of = i + 1 + css_nth_of(s + i + 1, e - i - 1);
                    sum = css_spec_add(sum, css_spec_add(B, css_spec_list(s + of, e - of, depth + 1)));
                }
                else sum = css_spec_add(sum, element ? C : B);
                i = e + 1;
                continue;
            }
            if (element || css_eq_ci(ps, pn, "before") || css_eq_ci(ps, pn, "after") || css_eq_ci(ps, pn, "first-line") ||
                css_eq_ci(ps, pn, "first-letter")) sum = css_spec_add(sum, C);
            else sum = css_spec_add(sum, B);
            continue;
        }
        i++;
    }
    return sum;
}

static uint32_t css_spec_complex(const char *s, size_t n, int depth) {
    css_part parts[CSS_MAXPARTS];
    size_t k = css_split(s, n, parts, CSS_MAXPARTS);
    uint32_t sum = 0;
    while (k-- > 0) sum = css_spec_add(sum, css_spec_compound(s + parts[k].start, parts[k].len, depth));
    return sum;
}

/* a list's specificity: its most specific selector's (a :has()'s, which a combinator may lead) */
static uint32_t css_spec_list(const char *s, size_t n, int depth) {
    uint32_t best = 0;
    size_t a = 0;
    while (a < n) {
        size_t b = css_comma(s, n, a);
        a = css_skip_ws(s, b, a);
        if (a < b && (s[a] == '>' || s[a] == '+' || s[a] == '~')) a++;
        uint32_t sp = css_spec_complex(s + a, b - a, depth);
        if (sp > best) best = sp;
        a = b + 1;
    }
    return best;
}

/* ---- media queries (src/css/media.c), against the reader's settings ---- */
static double css_mfont_px;             /* the size css_mfont was asked at */
static css_measures css_mfont;

void css_media_env(css_menv *e) {
    memset(e, 0, sizeof *e);
    e->view_w = css_view_w;
    e->view_h = css_view_h;
    e->screen_w = css_screen_w;
    e->screen_h = css_screen_h;
    e->dppx = css_screen_dppx;
    e->dark = css_pref_dark;
    e->reduce = css_pref_reduce;
    e->scripting = css_scripting;
    css_menv_font(e, css_font_px);
    /* the initial font's measures at another size than the default (css_menv_font has the default's), asked once */
    if (css_font_px != 16 && css_uf_fn) {
        if (css_mfont_px != css_font_px) {
            css_fontof f;
            memset(&f, 0, sizeof f);
            memcpy(f.fam, "serif", 6);
            f.size = css_font_px;
            f.weight = 400;
            css_uf_fn(0, 0, &f, &css_mfont);
            css_mfont_px = css_font_px;
        }
        e->ex = css_mfont.ex;
        e->cap = css_mfont.cap;
        e->ch = css_mfont.ch;
        e->ic = css_mfont.ic;
        e->lh = css_mfont.line;
    }
}
/* a media query list: empty, or one of its queries holds */
static int css_media_matches(const char *s, size_t n) {
    css_menv e;
    vector<char> text;
    css_media_env(&e);
    return css_media_text(&e, s, n, &text);
}

/* ---- the sheet's rules ---- */

/* ---- @supports (CSS Conditional 3): its condition, over what the module reads ---- */

static int css_selector_ok(const char *s, size_t n, int depth, int has);
static int css_anb(const char *s, size_t n, int *a, int *b);

/* a selector's pseudo-class or pseudo-element is one the matcher knows */
static int css_pseudo_known(const char *p, size_t pn, int element, int fn) {
    if (element && fn) return css_eq_ci(p, pn, "slotted") || css_eq_ci(p, pn, "part");
    if (element)
        return css_eq_ci(p, pn, "before") || css_eq_ci(p, pn, "after") || css_eq_ci(p, pn, "first-line") ||
               css_eq_ci(p, pn, "first-letter") || css_eq_ci(p, pn, "marker") || css_eq_ci(p, pn, "placeholder");
    if (fn)
        return css_eq_ci(p, pn, "not") || css_eq_ci(p, pn, "is") || css_eq_ci(p, pn, "where") || css_eq_ci(p, pn, "has") ||
               css_eq_ci(p, pn, "nth-child") || css_eq_ci(p, pn, "nth-last-child") || css_eq_ci(p, pn, "nth-of-type") ||
               css_eq_ci(p, pn, "nth-last-of-type") || css_eq_ci(p, pn, "host") || css_eq_ci(p, pn, "host-context");
    char w[24];
    if (pn == 0 || pn >= sizeof w) return 0;
    for (size_t i = 0; i < pn; i++) w[i] = css_lower(p[i]);
    w[pn] = 0;
    return css_word_in(w, "first-child last-child only-child first-of-type last-of-type only-of-type root empty link any-link "
                          "visited checked disabled enabled hover focus focus-visible focus-within active target scope before after "
                          "first-line first-letter host");
}
/* a name (a type's, a class's, an id's, an attribute's) begins at s[i] (CSS Syntax 3, 4.3.9) */
static int css_name_starts(const char *s, size_t n, size_t i) {
    if (i < n && s[i] == '-') { i++; if (i < n && s[i] == '-') return 1; }
    if (i >= n) return 0;
    char c = css_lower(s[i]);
    return (c >= 'a' && c <= 'z') || c == '_' || (unsigned char)c >= 0x80 || (c == '\\' && i + 1 < n && s[i + 1] != '\n');
}
/* an attribute selector, [ to ] (e is the ]), as Chromium takes one: a name; an operator and an identifier or a string, an i
   after it or not */
static int css_attr_ok(const char *s, size_t i, size_t e) {
    size_t a = css_skip_ws(s, e, i + 1);
    if (!css_name_starts(s, e, a)) return 0;
    a = css_skip_ws(s, e, css_name_end(s, e, a));
    if (a >= e) return 1;
    if (s[a] != '=' && (a + 1 >= e || s[a + 1] != '=' || !(s[a] == '~' || s[a] == '|' || s[a] == '^' || s[a] == '$' || s[a] == '*'))) return 0;
    a = css_skip_ws(s, e, s[a] == '=' ? a + 1 : a + 2);
    if (a >= e) return 0;
    if (s[a] == '"' || s[a] == '\'') a = css_string_end(s, e, a) + 1;
    else if (css_name_starts(s, e, a)) a = css_name_end(s, e, a);
    else return 0;
    if (a > e) return 0;
    a = css_skip_ws(s, e, a);
    if (a < e && css_lower(s[a]) == 'i') a = css_skip_ws(s, e, a + 1);
    return a >= e;
}
/* the argument c[a, e) of the functional pseudo-class or pseudo-element p, which css_pseudo_known has, is one. has: 1, it is
   in a :has(), where another is none (Selectors 4, 14.1); 2, in a :host(), :host-context() or ::slotted(), where none is in
   Chromium, and where each selector of a function's list is one compound */
static int css_argument_ok(const char *p, size_t pn, const char *c, size_t a, size_t e, int depth, int has) {
    int rel = css_eq_ci(p, pn, "has"), not = css_eq_ci(p, pn, "not");
    if (css_eq_ci(p, pn, "part")) {
        /* one or more part names (CSS Shadow Parts 1, 4.1) */
        size_t names = 0;
        while (a < e) {
            a = css_skip_ws(c, e, a);
            if (a >= e) break;
            if (!css_name_starts(c, e, a)) return 0;
            a = css_name_end(c, e, a);
            names++;
        }
        return names > 0;
    }
    if (css_eq_ci(p, pn, "host") || css_eq_ci(p, pn, "host-context") || css_eq_ci(p, pn, "slotted")) {
        /* a compound selector, one alone (CSS Scoping 1, 3.2 and 3.3) */
        css_part one[2];
        a = css_skip_ws(c, e, a);
        return css_comma(c, e, a) >= e && css_split(c + a, e - a, one, 2) == 1 && css_selector_ok(c + a, e - a, depth, 2);
    }
    if (rel && has) return 0;
    if (!rel && !not && !css_eq_ci(p, pn, "is") && !css_eq_ci(p, pn, "where")) {
        /* An+B, and of :nth-child() and :nth-last-child() the list after its of */
        size_t of = css_nth_of(c + a, e - a);
        int x, y;
        if (!css_anb(c + a, of < e - a ? of - 2 : e - a, &x, &y)) return 0;
        if (of >= e - a) return 1;
        if (memcmp(c + a + of - 2, "of", 2) != 0 || !(css_eq_ci(p, pn, "nth-child") || css_eq_ci(p, pn, "nth-last-child"))) return 0;
        a += of;
    } else if (!rel && !not && css_skip_ws(c, e, a) >= e) return 1;       /* :is() and :where() may be empty */
    /* a selector list, :has()'s relative */
    for (;;) {
        size_t z = css_comma(c, e, a);
        a = css_skip_ws(c, z, a);
        if (rel && a < z && (c[a] == '>' || c[a] == '+' || c[a] == '~')) a++;
        if (!css_selector_ok(c + a, z - a, depth, has ? has : rel)) return 0;
        if (z >= e) return 1;
        a = z + 1;
    }
}
/* past the pseudo-class or the pseudo-element at c[i] of a compound, one the matcher knows and Chromium takes there: 0 when
   it is none. *pe: what of its compound comes before it (0 no pseudo-element, 1 one, 2 ::part(), 3 ::slotted()) and then with
   it; none is in a function's argument */
static size_t css_pseudo_ok(const char *c, size_t cn, size_t i, int depth, int has, int *pe) {
    int element = i + 1 < cn && c[i + 1] == ':', was = *pe;
    i += element ? 2 : 1;
    size_t b = i;
    while (i < cn && css_namechar(c[i])) i++;
    const char *p = c + b;
    size_t pn = i - b;
    int fn = i < cn && c[i] == '(';
    if (!css_pseudo_known(p, pn, element, fn)) return 0;
    int line = !fn && (css_eq_ci(p, pn, "first-line") || css_eq_ci(p, pn, "first-letter"));
    if (element || line || (!fn && (css_eq_ci(p, pn, "before") || css_eq_ci(p, pn, "after")))) {
        if (depth || was == 1 || (was && fn) || (was == 3 && line)) return 0;
        *pe = !fn ? 1 : css_eq_ci(p, pn, "part") ? 2 : 3;
    } else if (was && (was != 2 || fn || !(css_eq_ci(p, pn, "hover") || css_eq_ci(p, pn, "active") || css_eq_ci(p, pn, "focus")))) return 0;
    if (!fn) return i;
    size_t e = css_block_end(c, cn, i, '(', ')');
    return e < cn && depth < CSS_MAX_NESTING && css_argument_ok(p, pn, c, i + 1, e, depth + 1, has) ? e + 1 : 0;
}
/* a compound selector whose simple selectors are each one the matcher reads and Chromium takes where it stands: a type first,
   a pseudo-element last (2 then, else 1); 0 for another */
static int css_compound_ok(const char *c, size_t cn, int depth, int has) {
    int pe = 0;
    size_t i = cn && c[0] == '*' ? 1 : css_name_starts(c, cn, 0) ? css_name_end(c, cn, 0) : 0;
    while (i < cn) {
        if (c[i] == ':') {
            i = css_pseudo_ok(c, cn, i, depth, has, &pe);
            if (!i) return 0;
            continue;
        }
        if (pe) return 0;
        if (c[i] == '&') i++;
        else if (c[i] == '#' || c[i] == '.') {
            if (!css_name_starts(c, cn, i + 1)) return 0;
            i = css_name_end(c, cn, i + 1);
        } else if (c[i] == '[') {
            size_t e = css_block_end(c, cn, i, '[', ']');
            if (e >= cn || !css_attr_ok(c, i, e)) return 0;
            i = e + 1;
        } else return 0;
    }
    return pe ? 2 : 1;
}
/* a complex selector of types, *, classes, ids and combinators alone, each where it may stand: what most are, told at one
   pass (0 says nothing of the others) */
static int css_selector_plain(const char *s, size_t n) {
    size_t i = 0;
    for (int k = 0; k < CSS_MAXPARTS; k++) {
        size_t b = i;
        if (i < n && (s[i] == '*' || (css_scan[(unsigned char)s[i]] & CSS_B_START))) {
            int name = s[i] != '*';
            i++;
            while (name && i < n && css_namechar(s[i])) i++;
        }
        while (i < n && (s[i] == '.' || s[i] == '#')) {
            i++;
            if (i >= n || !(css_scan[(unsigned char)s[i]] & CSS_B_START)) return 0;
            while (i < n && css_namechar(s[i])) i++;
        }
        if (i == b) return 0;
        if (i >= n) return 1;
        size_t w = i;
        i = css_skip_ws(s, n, i);
        if (i < n && (s[i] == '>' || s[i] == '+' || s[i] == '~')) i = css_skip_ws(s, n, i + 1);
        else if (i == w) return 0;
    }
    return 0;
}
/* a complex selector is one Chromium takes and each compound of it one the matcher reads: none with a pseudo-element has
   another after it */
static int css_selector_ok(const char *s, size_t n, int depth, int has) {
    if (has != 2 && css_selector_plain(s, n)) return 1;
    css_part parts[CSS_MAXPARTS];
    size_t k = css_split(s, n, parts, CSS_MAXPARTS);
    if (has == 2 && k > 1) return 0;
    for (size_t j = 0; j < k; j++) {
        int ok = css_compound_ok(s + parts[j].start, parts[j].len, depth, has);
        if (!ok || (ok == 2 && j + 1 < k)) return 0;
    }
    return k > 0;
}

static int css_supports(const char *s, size_t n, int depth);

/* what a test's parentheses hold: a declaration the module reads, or a condition */
static int css_supports_test(const char *in, size_t inn, int depth) {
    {
        size_t colon = 0;
        while (colon < inn && in[colon] != ':' && in[colon] != '(') colon++;
        if (colon < inn && in[colon] == ':') {
            size_t a = css_skip_ws(in, colon, 0), b = colon;
            while (b > a && css_ws(in[b - 1])) b--;
            if (b - a > 2 && in[a] == '-' && in[a + 1] == '-') return 1;   /* a custom property takes any value */
            size_t va = css_skip_ws(in, inn, colon + 1), vb = inn;
            while (vb > va && css_ws(in[vb - 1])) vb--;
            if (vb == va) return 0;
            if (css_has_var(in + va, vb - va)) return css_short_of(in + a, b - a) >= 0 || css_prop_of(in + a, b - a) >= 0;
            css_items it;
            return css_expand(in + a, b - a, in + va, vb - va, &it);
        }
        return css_supports(in, inn, depth + 1);
    }
}

/* one parenthesized test, or selector() */
static int css_supports_in(const char *s, size_t n, int depth) {
    if (n >= 2 && s[0] == '(' && s[n - 1] == ')') return css_supports_test(s + 1, n - 2, depth);
    if (css_is_fn(s, n, "selector")) return css_selector_ok(s + 9, n - 10, 0, 0);
    return 0;               /* font-tech(), font-format() and what else: not known, false */
}

static int css_supports(const char *s, size_t n, int depth) {
    if (depth > 16) return 0;
    /* its parts: parenthesized tests, functions, and the words not, and, or */
    size_t st[CSS_MAXPARTS], ln[CSS_MAXPARTS], k = 0, i = 0;
    while (i < n && k < CSS_MAXPARTS) {
        i = css_skip_ws(s, n, i);
        if (i >= n) break;
        size_t b = i;
        if (s[i] == '(') { size_t e = css_block_end(s, n, i, '(', ')'); if (e >= n) return 0; i = e + 1; }
        else {
            while (i < n && css_namechar(s[i])) i++;
            if (i < n && s[i] == '(') { size_t e = css_block_end(s, n, i, '(', ')'); if (e >= n) return 0; i = e + 1; }
            if (i == b) return 0;
        }
        st[k] = b;
        ln[k] = i - b;
        k++;
    }
    if (k == 0) return 0;
    if (css_eq_ci(s + st[0], ln[0], "not")) return k == 2 && !css_supports_in(s + st[1], ln[1], depth);
    int v = css_supports_in(s + st[0], ln[0], depth), op = 0;
    for (size_t j = 1; j + 1 < k; j += 2) {
        int this_op = css_eq_ci(s + st[j], ln[j], "and") ? 1 : css_eq_ci(s + st[j], ln[j], "or") ? 2 : 0;
        if (!this_op || (op && this_op != op)) return 0;          /* and and or are not mixed without parentheses */
        op = this_op;
        int w = css_supports_in(s + st[j + 1], ln[j + 1], depth);
        v = op == 1 ? v && w : v || w;
    }
    return k % 2 == 1 ? v : 0;
}

/* ---- @layer (CSS Cascade 5) ---- */

/* the tree the sheets being read are in (CSS Scoping 1): a shadow root's node and its depth; 0, the document. A name a
   sheet gives (a layer's, an @keyframes', a counter style's) is its tree's */
static dom_node_h css_read_tree;
static uint32_t css_read_depth;

/* the layer name (one name of a dotted one) in the layer parent, made if it is new: of the tree being read */
static uint32_t css_layer_named(css_style *s, uint32_t parent, const char *name, size_t nn) {
    for (uint32_t l = 1; l < s->layer_len; l++) {
        if (s->layer[l].parent != parent || s->layer[l].tree.index != css_read_tree.index) continue;
        amb_span sp = s->layer[l].name;
        const char *t = text_ptr(s, sp);
        size_t dot = sp.len;
        while (dot > 0 && (t[dot - 1] != '.' || (dot > 1 && t[dot - 2] == '\\'))) dot--;
        if (sp.len - dot == nn && memcmp(t + dot, name, nn) == 0) return l;
    }
    vector<char> full;
    if (parent) { amb_span pp = s->layer[parent].name; append_range(full, text_ptr(s, pp), pp.len); push(full, '.'); }
    append_range(full, name, nn);
    amb_span sp = text_add(s, data(full), len(full));
    css_layer_h h = layer_new(s);
    s->layer[h.index].name = sp;
    s->layer[h.index].parent = parent;
    s->layer[h.index].tree = css_read_tree;
    return h.index;
}

/* the text is a layer's name: identifiers, each two a dot apart (Cascade 5, 6.4.3), a CSS-wide keyword one too, as Chromium
   takes them */
static int css_layer_ok(const char *s, size_t n) {
    size_t i = css_skip_ws(s, n, 0);
    while (n > i && css_ws(s[n - 1])) n--;
    for (;;) {
        if (!css_name_starts(s, n, i)) return 0;
        i = css_name_end(s, n, i);
        if (i >= n) return 1;
        if (s[i++] != '.') return 0;
    }
}
/* a dotted layer name (a.b.c), one css_layer_ok has, in the layer parent: its last layer */
static uint32_t css_layer_path(css_style *s, uint32_t parent, const char *name, size_t nn) {
    size_t a = css_skip_ws(name, nn, 0), e = nn;
    while (e > a && css_ws(name[e - 1])) e--;
    uint32_t l = parent;
    while (a < e) {
        size_t b = css_name_end(name, e, a);
        l = css_layer_named(s, l, name + a, b - a);
        a = b + 1;
    }
    return l;
}

/* an anonymous layer in parent: a layer of its own, which no rule names */
static uint32_t css_layer_anon(css_style *s, uint32_t parent) {
    char nm[40];
    int k = snprintf(nm, sizeof nm, "<anonymous %u>", (unsigned)s->layer_len);
    return css_layer_named(s, parent, nm, k > 0 ? (size_t)k : 0);
}

/* each layer's rank: the order its rules cascade in -- a layer's sublayers before its own
   rules, siblings in the order they were first named (a walk, children before parents) */
static uint32_t css_layer_rank(css_style *s, uint32_t parent, uint32_t next) {
    for (uint32_t l = 1; l < s->layer_len; l++) {
        if (s->layer[l].parent != parent) continue;
        next = css_layer_rank(s, l, next);
        s->layer[l].rank = next++;
    }
    return next;
}

/* ---- @import and @font-face: what the loader fetches for a sheet ---- */

/* how far a sheet's rules are, by what may come yet (Cascade 5, 4.1; CSS Namespaces 3, 3; as Chromium reads a sheet): the
   @layer statements before its @imports, those, its @namespaces and the @layer statements among them, any other. What is no
   rule, an unknown at-rule or one with a selector that is none, moves it nowhere, nor does an @charset */
enum { CSS_AT_LAYERS, CSS_AT_IMPORTS, CSS_AT_NAMESPACES, CSS_AT_RULES };
/* a sheet being read: its sheet, layer, depth of @import, how far its rules are (at: CSS_AT_*), its origin, its
   base URL; the element an @scope without roots is rooted at (its style element's or link's parent, a shadow tree's host
   at its top); the @container and the @scope (0 none) its rules are in; the encoding its URLs' queries are written in
   (css_sheet_encoding; a style element's, its document's). In a style rule (CSS Nesting 1): that rule's own records
   [nest0, nest1), one a selector (0, 0: in none), and its place as written (cnest). where: what a style rule's selector
   is relative to here (CSS_NEST_*, src/css/nesting.h); level: how many blocks deep; grown: the bytes nested rules'
   selectors came to; prefixes: the sheet has an @namespace, so that a selector may have a prefix; idle: in an
   @starting-style, whose style rules hold at no time a page is at rest */
typedef struct css_pctx { uint32_t sheet, layer; int depth, at; css_origin origin; char base[2048]; dom_node_h scope_host;
                          uint32_t scope, container; int enc; uint32_t nest0, nest1, nest; int where, level; size_t grown; int prefixes, idle; } css_pctx;
/* the most blocks a rule may be in, and the most bytes a sheet's nested rules' selectors may come to: past them, a rule is
   not read */
enum { CSS_MAX_LEVELS = 1000, CSS_MAX_GROWN = 16 << 20 };

static void css_rules(css_style *s, net_loader *net, css_pctx *cx, const char *t, size_t n);

static void css_parse_block(css_style *s, uint32_t rule, const char *t, size_t n);

/* a rule of the context cx: its selector sel (in the store's pool), specificity spec, its place as written nest (0 none) */
static uint32_t css_rule_add(css_style *s, const css_pctx *cx, amb_span sel, uint32_t spec, uint32_t nest) {
    css_rule_h r = rule_new(s);
    s->rule[r.index].selector = sel;
    s->rule[r.index].spec = spec;
    s->rule[r.index].order = r.index;
    s->rule[r.index].layer = cx->layer;
    s->rule[r.index].scope = cx->scope;
    s->rule[r.index].container = cx->container;
    s->rule[r.index].nest = nest;
    rules_append(s, cx->sheet, r.index);
    return r.index;
}
/* a selector (or a list) p[a, b) as written, each run of white space one space (after the one that ends an escape's digits, a
   part of the escape), without the comments left in it, into out */
static void css_as_written(const char *p, size_t a, size_t b, vector<char> *out) {
    size_t i = a;
    while (i < b) {
        if (p[i] == '\\') {
            size_t e = css_escape_end(p, b, i);
            int hex = i + 1 < b && css_hex(p[i + 1]) >= 0, ended = hex && css_ws(p[e - 1]);
            append_range(out, p + i, (ended ? e - 1 - (p[e - 1] == '\n' && p[e - 2] == '\r') : e) - i);
            if (ended) push(out, ' ');
            i = e;
            if (i < b && css_ws(p[i])) push(out, ' ');
            i = css_skip_ws(p, b, i);
            continue;
        }
        if (p[i] == '"' || p[i] == '\'') {
            size_t e = css_string_end(p, b, i);
            size_t stop = e < b ? e + 1 : b;
            append_range(out, p + i, stop - i);
            i = stop;
            continue;
        }
        int cm = p[i] == '/' && i + 1 < b && p[i + 1] == '*';
        if (cm || css_ws(p[i])) { if (len(*out) && back(*out) != ' ') push(out, ' '); }
        else push(out, p[i]);
        i = cm ? css_comment_end(p, b, i) : i + 1;
    }
}
/* each white space in s[0, n) is one blank: it is as css_as_written has it */
static int css_even_space(const char *s, size_t n) {
    for (size_t i = 0; i < n; i++)
        if ((css_scan[(unsigned char)s[i]] & CSS_B_WS) && (s[i] != ' ' || (i + 1 < n && css_ws(s[i + 1])))) return 0;
    return 1;
}
/* a style rule's place as written: its prelude pre, in the style rule whose place is parent (0: in none) */
static uint32_t css_nest_place(css_style *s, uint32_t parent, const char *pre, size_t pn) {
    vector<char> t;
    size_t a = css_skip_ws(pre, pn, 0), b = pn;
    while (b > a && css_ws(pre[b - 1])) b--;
    css_as_written(pre, a, b, &t);
    amb_span sp = text_add(s, data(t), len(t));
    css_cnest_h h = cnest_new(s);
    s->cnest[h.index].text = sp;
    s->cnest[h.index].parent = parent;
    return h.index;
}
/* the selectors of the style rule the context is in, for its nested rules' & */
static void css_nest_of(const css_style *s, const css_pctx *cx, css_nest *p) {
    for (uint32_t r = cx->nest0; r < cx->nest1; r++) css_nest_add(p, text_ptr(s, s->rule[r].selector), s->rule[r].selector.len);
}

/* how the selector list pre of a style rule in no other reads: 0, it is none, and its rule is dropped whole (CSS Syntax 3, 9:
   an invalid selector makes its rule invalid); 1, as it is written; 2, as can has it, the CSSOM's text of it (css_om_selector,
   Chromium's parser), which is without what a forgiving list leaves out: it has what the matcher does not know. The
   browser's own sheet reads as it is written */
static int css_list_read(const css_pctx *cx, const char *pre, size_t pn, vector<char> *can) {
    if (cx->origin != CSS_ORIGIN_AUTHOR) return 1;
    for (size_t a = 0;;) {
        size_t b = css_comma(pre, pn, a), sa = css_skip_ws(pre, b, a), sb = b;
        while (sb > sa && css_ws(pre[sb - 1])) sb--;
        if (sb == sa || !css_selector_ok(pre + sa, sb - sa, 0, 0)) return css_om_selector(pre, pn, CSS_NEST_NONE, cx->prefixes ? CSS_SEL_PREFIX : 0, can) ? 2 : 0;
        if (b >= pn) return 1;
        a = b + 1;
    }
}
/* a style rule in no other and in no @scope: each selector of its list a rule of its own, as it is written, with the
   declarations blk */
static void css_style_plain(css_style *s, const css_pctx *cx, const char *pre, size_t pn, const char *blk, size_t bn) {
    size_t a = 0;
    while (a < pn) {
        size_t b = css_comma(pre, pn, a);
        size_t sa = css_skip_ws(pre, b, a), sb = b;
        while (sb > sa && css_ws(pre[sb - 1])) sb--;
        if (sb > sa) {
            vector<char> even;
            int as = css_even_space(pre + sa, sb - sa);
            if (!as) css_as_written(pre, sa, sb, &even);
            const char *sel = as ? pre + sa : data(even);
            size_t n = as ? sb - sa : len(even);
            amb_span sp = text_add(s, sel, n);
            uint32_t r = css_rule_add(s, cx, sp, css_spec_complex(sel, n, 0), 0);
            css_parse_block(s, r, blk, bn);
        }
        a = b + 1;
    }
}
/* a style rule in another, or in an @scope (CSS Nesting 1, 3; Cascade 6, 2.5): each selector of its list the one that
   says alone what it matches (css_nest_selectors), none when the list is not one; its place as written, 0 in no style rule */
static uint32_t css_style_nested(css_style *s, css_pctx *cx, const char *pre, size_t pn, const char *blk, size_t bn) {
    css_nest p = {0};
    vector<char> sel;
    vector<uint32_t> ends;
    p.prefixes = cx->prefixes;
    if (cx->grown > CSS_MAX_GROWN) return 0;
    if (cx->where == CSS_NEST_RULE) css_nest_of(s, cx, &p);
    int read = css_nest_selectors(cx->where, &p, pre, pn, &sel, &ends);
    cx->grown += len(sel);
    if (!read) return 0;
    uint32_t nest = cx->nest1 ? css_nest_place(s, cx->nest, pre, pn) : 0;
    size_t a = 0;
    for (size_t k = 0; k < len(ends); k++) {
        size_t b = at(ends, k);
        amb_span sp = text_add(s, data(sel) + a, b - a);
        uint32_t r = css_rule_add(s, cx, sp, css_spec_complex(data(sel) + a, b - a, 0), nest);
        css_parse_block(s, r, blk, bn);
        a = b;
    }
    return nest;
}

static void css_block(css_style *s, net_loader *net, css_pctx *cx, const char *t, size_t n);

/* a style rule in an @starting-style: no rule is made of it, but when its selectors are ones what follows its first
   declarations is read, for the names the layers there give (measured). 1 when they are */
static int css_style_idle(css_style *s, net_loader *net, css_pctx *cx, const char *pre, size_t pn, const char *blk, size_t bn) {
    int w = cx->where;
    {
        vector<char> can;
        if (!css_om_selector(pre, pn, w == CSS_NEST_RULE ? 1 : w == CSS_NEST_SCOPE ? 2 : 0, cx->prefixes ? CSS_SEL_PREFIX : 0, &can)) return 0;
    }
    size_t lead = css_nest_lead(blk, bn);
    if (lead >= bn || cx->level >= CSS_MAX_LEVELS) return 1;
    uint32_t n0 = cx->nest0, n1 = cx->nest1;
    cx->nest0 = cx->nest1 = 1;              /* in a style rule, of no records */
    cx->where = CSS_NEST_RULE;
    cx->level++;
    css_block(s, net, cx, blk + lead, bn - lead);
    cx->level--;
    cx->where = w;
    cx->nest0 = n0;
    cx->nest1 = n1;
    return 1;
}

/* a style rule: its selectors' rules with the declarations its block begins with, then what follows those: the rules
   nested in it, and the declarations among them (css_block). 0 when it has a selector that is none, and is no rule */
static int css_style_rule(css_style *s, net_loader *net, css_pctx *cx, const char *pre, size_t pn, const char *blk, size_t bn) {
    if (cx->idle) return css_style_idle(s, net, cx, pre, pn, blk, bn);
    uint32_t r0 = (uint32_t)s->rule_len, nest = 0;
    size_t lead = bn && memchr(blk, '{', bn) ? css_nest_lead(blk, bn) : bn;
    if (cx->where != CSS_NEST_NONE) nest = css_style_nested(s, cx, pre, pn, blk, lead);
    else {
        vector<char> can;
        int how = css_list_read(cx, pre, pn, &can);
        if (!how) return 0;
        if (how == 2) css_style_plain(s, cx, data(can), len(can), blk, lead);
        else css_style_plain(s, cx, pre, pn, blk, lead);
    }
    uint32_t r1 = (uint32_t)s->rule_len;
    if (lead >= bn || r1 == r0 || cx->level >= CSS_MAX_LEVELS) return r1 != r0;
    uint32_t n0 = cx->nest0, n1 = cx->nest1, nk = cx->nest;
    int w = cx->where;
    cx->nest = nest ? nest : css_nest_place(s, cx->nest, pre, pn);
    cx->nest0 = r0;
    cx->nest1 = r1;
    cx->where = CSS_NEST_RULE;
    cx->level++;
    css_block(s, net, cx, blk + lead, bn - lead);
    cx->level--;
    cx->where = w;
    cx->nest0 = n0;
    cx->nest1 = n1;
    cx->nest = nk;
    return 1;
}

/* declarations t of a block that are not its style rule's first (CSS Nesting 1, 4: a nested declarations rule): the
   style rule's own while no rule has come after its records and they are in the context theirs are; else a rule of their
   own at their place for each of its selectors, whose specificity it has. An @scope's are its roots', with none */
static void css_nested_decls(css_style *s, const css_pctx *cx, const char *t, size_t n) {
    if (cx->idle) return;
    if (cx->where == CSS_NEST_SCOPE) {
        amb_span sp = text_add(s, ":where(:scope)", 14);
        uint32_t r = css_rule_add(s, cx, sp, 0, cx->nest);
        css_parse_block(s, r, t, n);
        return;
    }
    uint32_t p = cx->nest0;
    int mine = cx->nest1 == s->rule_len && s->rule[p].layer == cx->layer && s->rule[p].scope == cx->scope && s->rule[p].container == cx->container;
    for (uint32_t q = p; q < cx->nest1; q++) {
        uint32_t r = mine ? q : css_rule_add(s, cx, s->rule[q].selector, s->rule[q].spec, s->rule[q].nest);
        css_parse_block(s, r, t, n);
    }
}

static int css_at_group(css_style *s, net_loader *net, css_pctx *cx, const char *name, size_t nn, const char *pre, size_t pn, const char *blk, size_t bn);
static int css_at_rule(css_style *s, net_loader *net, css_pctx *cx, const char *name, size_t nn, const char *pre, size_t pn, const char *blk, size_t bn);
static void css_at_statement(css_style *s, net_loader *net, css_pctx *cx, const char *name, size_t nn, const char *t, size_t n);

/* a block of declarations and rules in their order: a style rule's past its first declarations, a grouping rule's in a
   style rule, an @scope's (CSS Nesting 1; CSS Syntax 3, 5.4.5) */
static void css_block(css_style *s, net_loader *net, css_pctx *cx, const char *t, size_t n) {
    size_t i = 0, da = 0, db = 0;           /* [da, db): the declarations since the last rule */
    css_nitem it;
    for (;;) {
        int k = css_nest_item(t, n, &i, &it);
        if (k == CSS_ITEM_DECL) { if (db == da) da = it.a; db = it.b; continue; }
        if (db > da) css_nested_decls(s, cx, t + da, db - da);
        da = db = 0;
        if (k == CSS_ITEM_END) return;
        if (k == CSS_ITEM_RULE) css_style_rule(s, net, cx, t + it.a, it.b - it.a, t + it.ba, it.bb - it.ba);
        else if (it.block) {
            if (!css_at_group(s, net, cx, t + it.na, it.nb - it.na, t + it.a, it.b - it.a, t + it.ba, it.bb - it.ba) && !cx->nest1)
                css_at_rule(s, net, cx, t + it.na, it.nb - it.na, t + it.a, it.b - it.a, t + it.ba, it.bb - it.ba);
        } else css_at_statement(s, net, cx, t + it.na, it.nb - it.na, t + it.a, it.b - it.a);
    }
}
/* a grouping rule's block, read as the list it is in: in a style rule declarations and rules, elsewhere rules alone */
static void css_group(css_style *s, net_loader *net, css_pctx *cx, const char *t, size_t n) {
    if (cx->level >= CSS_MAX_LEVELS) return;
    cx->level++;
    if (cx->where == CSS_NEST_RULE) css_block(s, net, cx, t, n);
    else css_rules(s, net, cx, t, n);
    cx->level--;
}

/* an @scope rule (Cascade 6, 2.5): its prelude [(roots)] [to (limits)], each a selector list; its rules' selectors below a
   root, the root's own declarations among them. Dropped when its prelude is not one: -1 */
static int css_scope_rule(css_style *s, net_loader *net, css_pctx *cx, const char *pre, size_t pn, const char *blk, size_t bn) {
    size_t i = css_skip_ws(pre, pn, 0);
    vector<char> st, et;
    css_nest p = {0};
    p.prefixes = cx->prefixes;
    /* in another @scope the & of its roots is that one's :scope, whatever style rules stand between (as Chromium has it) */
    int in = cx->where == CSS_NEST_RULE && cx->scope ? CSS_NEST_ROOTS : cx->where;
    if (in == CSS_NEST_RULE) css_nest_of(s, cx, &p);
    if (i < pn && pre[i] == '(') {
        size_t e = css_block_end(pre, pn, i, '(', ')');
        if (e >= pn || !css_nest_scope(in, &p, 0, pre + i + 1, e - i - 1, &st)) return -1;
        i = css_skip_ws(pre, pn, e + 1);
    }
    if (i + 2 < pn && css_eq_ci(pre + i, 2, "to") && css_ws(pre[i + 2])) {        /* (to( is a function) */
        i = css_skip_ws(pre, pn, i + 2);
        if (i >= pn || pre[i] != '(') return -1;
        size_t e = css_block_end(pre, pn, i, '(', ')');
        if (e >= pn || !css_nest_scope(in, &p, 1, pre + i + 1, e - i - 1, &et)) return -1;
        i = css_skip_ws(pre, pn, e + 1);
    }
    if (i < pn) return -1;
    if (cx->level >= CSS_MAX_LEVELS) return 1;
    uint32_t outer = cx->scope;
    int w = cx->where;
    if (!cx->idle) {
        amb_span ss = text_add(s, data(st), len(st)), es = text_add(s, data(et), len(et));
        css_cscope_h h = cscope_new(s);
        s->cscope[h.index].start = ss;
        s->cscope[h.index].limits = es;
        s->cscope[h.index].parent = cx->scope;
        if (!len(st)) s->cscope[h.index].host = cx->scope_host;
        cx->scope = h.index;
    }
    cx->where = CSS_NEST_SCOPE;
    cx->level++;
    css_block(s, net, cx, blk, bn);
    cx->level--;
    cx->where = w;
    cx->scope = outer;
    return 1;
}

/* an @keyframes rule (CSS Animations 1, 4): its name (an identifier other than none and
   the CSS-wide keywords, or a string) and its keyframes, each selector of a block (from,
   to, a percentage) a rule of its own with its place, in the sheet but matched by no
   element (css_index_rules leaves it out); a block whose selector this does not read is
   dropped, as the standard has it. 0 when its name is none */
static int css_property_rule(css_style *s, const css_pctx *cx, const char *pre, size_t pn, const char *blk, size_t bn);
static int css_keyframes_rule(css_style *s, const css_pctx *cx, const char *pre, size_t pn, const char *blk, size_t bn) {
    size_t a = css_skip_ws(pre, pn, 0), b = pn;
    while (b > a && css_ws(pre[b - 1])) b--;
    if (b <= a) return 0;
    size_t na = a, nl = b - a;
    if (css_is_string(pre + a, b - a)) { na = a + 1; nl = b - a - 2; }
    else if (!css_is_ident(pre + a, nl) || css_eq_ci(pre + a, nl, "none") || css_eq_ci(pre + a, nl, "initial") ||
             css_eq_ci(pre + a, nl, "inherit") || css_eq_ci(pre + a, nl, "unset") || css_eq_ci(pre + a, nl, "revert") ||
             css_eq_ci(pre + a, nl, "revert-layer") || css_eq_ci(pre + a, nl, "default")) return 0;
    amb_span nsp = text_add(s, pre + na, nl);
    css_keyframes_h kh = keyframes_new(s);
    s->keyframes[kh.index].name = nsp;
    s->keyframes[kh.index].sheet = cx->sheet;
    s->keyframes[kh.index].layer = cx->layer;
    size_t i = 0;
    while (i < bn) {
        size_t open = i;
        while (open < bn && blk[open] != '{') open++;
        if (open >= bn) break;
        size_t end = css_block_end(blk, bn, open, '{', '}');
        size_t stop = end < bn ? end : bn;
        /* its selectors, each a place */
        double offs[64];
        size_t os[64], ol[64];
        int no = 0, ok = 1;
        size_t q = i;
        while (q <= open && ok) {
            size_t c = css_comma(blk, open, q);
            size_t sa = css_skip_ws(blk, c, q), sb = c;
            while (sb > sa && css_ws(blk[sb - 1])) sb--;
            double x = 0;
            size_t used = sb > sa ? css_number(blk + sa, sb - sa, &x) : 0;
            if (sb > sa && css_eq_ci(blk + sa, sb - sa, "from")) x = 0;
            else if (sb > sa && css_eq_ci(blk + sa, sb - sa, "to")) x = 1;
            else if (used && used + 1 == sb - sa && blk[sa + used] == '%' && x >= 0 && x <= 100) x /= 100;
            else ok = 0;
            if (ok && no < 64) { offs[no] = x; os[no] = sa; ol[no] = sb - sa; no++; }
            if (c >= open) break;
            q = c + 1;
        }
        for (int z = 0; ok && z < no; z++) {
            amb_span sp = text_add(s, blk + os[z], ol[z]);
            css_rule_h r = rule_new(s);
            s->rule[r.index].selector = sp;
            s->rule[r.index].order = r.index;
            s->rule[r.index].layer = cx->layer;
            s->rule[r.index].keyframes = kh.index;
            s->rule[r.index].offset = offs[z];
            rules_append(s, cx->sheet, r.index);
            css_parse_block(s, r.index, blk + open + 1, stop - open - 1);
        }
        i = stop + 1;
    }
    return 1;
}

/* a url() or a string's text, its quotes and white space gone, into out: 1 when it is one */
static int css_url_of(const char *s, size_t n, char *out, size_t cap) {
    size_t a = 0, e = n;
    if (css_is_fn(s, n, "url")) { a = 4; e = n - 1; }
    a = css_skip_ws(s, e, a);
    while (e > a && css_ws(s[e - 1])) e--;
    if (e > a && (s[a] == '"' || s[a] == '\'')) { if (s[e - 1] != s[a] || e - a < 2) return 0; a++; e--; }
    else if (!css_is_fn(s, n, "url")) return 0;
    if (e - a + 1 > cap) return 0;
    memcpy(out, s + a, e - a);
    out[e - a] = 0;
    return 1;
}

/* a URL a sheet names, made absolute against its base, and fetched for the page, the sheet's URL
   its referrer -- unless a page not read from a file names a file (the loader's rule, net.c): the
   resource, or 0. A font (NET_KIND_OTHER) of the network is asked for in CORS mode, as Fonts 4 has
   it (4.8.2): another origin's server must let the page have it */
static uint32_t css_fetch(net_loader *net, const css_pctx *cx, const char *ref, net_kind kind, char *abs, size_t cap) {
    /* its query in the sheet's encoding, as Chromium resolves a sheet's URLs (measured: a style element's in its
       document's, a fetched sheet's in its own) */
    if (!net || !cx->base[0] || !net_url_resolve_enc(cx->base, ref, cx->enc, abs, cap)) return 0;
    if (strncmp(abs, "file:", 5) == 0 && strncmp(cx->base, "file:", 5) != 0) return 0;
    /* one the loader has fetched already (a cascade made again, as a page's is once its frames
       have loaded) is that one: Chromium fetches an imported sheet once (measured) */
    net_ask ask;
    memset(&ask, 0, sizeof ask);
    ask.mode = NET_MODE_NO_CORS;
    if (kind == NET_KIND_OTHER && strncmp(abs, "file:", 5) != 0) {
        ask.mode = NET_MODE_CORS;
        ask.credentials = NET_CREDENTIALS_SAME_ORIGIN;
        ask.flags = ASK_FONT;
    }
    size_t al = strlen(abs);
    for (uint32_t r = 1; r < net->resource_len; r++)
        if (net->resource[r].live && net->resource[r].kind == kind && net->resource[r].mode == ask.mode && net->resource[r].url.len == al &&
            memcmp(text_ptr(net, net->resource[r].url), abs, al) == 0)
            return net->resource[r].outcome == NET_OUTCOME_OK ? r : 0;
    net_resource_h h = net_fetch_as(net, abs, strlen(abs), kind, &ask, "GET", "", 0, "", 0, net_page_of(net), cx->base);
    return net->resource[h.index].outcome == NET_OUTCOME_OK ? h.index : 0;
}

/* a fetched sheet's encoding (CSS Syntax 3, 3.2: decode, and determine the fallback
   encoding), an encoding's number (src/html/encoding.h; 0 UTF-8): its byte order mark's, else
   the encoding its Content-Type's charset names, else an @charset rule's at its very start
   (`@charset "label";', UTF-16BE or LE taken for UTF-8), else its referrer's (the
   environment encoding: a linked sheet's document's, an imported sheet's importing sheet's),
   else UTF-8; *bom the mark's length. Measured: of a windows-1252 page, a sheet served with
   charset=utf-8 writes its URLs' queries in UTF-8, so does one that begins with
   @charset "utf-8" and a sheet the first imports, and one with neither in windows-1252 */
static int css_sheet_encoding(const net_loader *net, uint32_t r, int referrer, size_t *bom) {
    const uint8_t *b = (const uint8_t *)bytes_ptr(net, net->resource[r].body);
    size_t n = net->resource[r].body.len;
    *bom = 0;
    if (n >= 3 && b[0] == 0xEF && b[1] == 0xBB && b[2] == 0xBF) { *bom = 3; return 0; }
    if (n >= 2 && b[0] == 0xFE && b[1] == 0xFF) { *bom = 2; return html_enc_of_label("utf-16be", 8); }
    if (n >= 2 && b[0] == 0xFF && b[1] == 0xFE) { *bom = 2; return html_enc_of_label("utf-16le", 8); }
    amb_span cs = net->resource[r].charset;
    if (cs.len) {
        int e = html_enc_of_label(text_ptr(net, cs), cs.len);
        if (e >= 0) return e;
    }
    if (n > 10 && memcmp(b, "@charset \"", 10) == 0) {
        size_t k = 10;
        while (k < n && k < 1024 && b[k] != '"') k++;
        if (k + 1 < n && b[k] == '"' && b[k + 1] == ';') {
            int e = html_enc_of_label((const char *)b + 10, k - 10);
            if (e >= 0 && (e == html_enc_of_label("utf-16be", 8) || e == html_enc_of_label("utf-16le", 8))) e = 0;
            if (e >= 0) return e;
        }
    }
    return referrer >= 0 ? referrer : 0;
}
/* a fetched sheet's text in UTF-8: its bytes past their byte order mark, decoded from enc
   when that is another (UTF-8's are taken as they are) */
static void css_sheet_text(const net_loader *net, uint32_t r, int enc, size_t bom, vector<char> *out) {
    const char *b = bytes_ptr(net, net->resource[r].body);
    size_t n = net->resource[r].body.len;
    if (bom > n) bom = n;
    if (enc <= 0) append_range(*out, b + bom, n - bom);
    else html_decode(enc, b + bom, n - bom, out);
}

/* a sheet's text, its comments stripped, read into a new sheet of the store; host the root of its @scopes without roots;
   enc the encoding its URLs' queries are written in */
static uint32_t css_sheet_read(css_style *s, net_loader *net, css_origin origin, const char *src, size_t n, const char *url,
                               uint32_t parent, uint32_t layer, int depth, const char *base, dom_node_h host, int enc) {
    vector<char> t;
    int strip = css_has_comment(src, n);
    if (strip) css_strip_comments(src, n, &t);
    css_sheets_read++;
    css_sheet_h sh = sheet_new(s);
    s->sheet[sh.index].origin = origin;
    s->sheet[sh.index].parent = parent;
    s->sheet[sh.index].enc = enc;
    s->sheet[sh.index].tree = css_read_tree;
    s->sheet[sh.index].depth = css_read_depth;
    if (url) s->sheet[sh.index].url = text_add(s, url, strlen(url));
    css_pctx cx;
    memset(&cx, 0, sizeof cx);
    cx.sheet = sh.index;
    cx.layer = layer;
    cx.depth = depth;
    cx.origin = origin;
    cx.scope_host = host;
    cx.enc = enc;
    snprintf(cx.base, sizeof cx.base, "%s", base ? base : "");
    if (strip) css_rules(s, net, &cx, data(t), len(t));
    else css_rules(s, net, &cx, src, n);
    s->revision++;
    return sh.index;
}

/* @import url [layer | layer(name)] [supports(...)] [media]: the sheet fetched and read
   where the rule stands, its rules in the layer it names */
static void css_import(css_style *s, net_loader *net, css_pctx *cx, const char *p, size_t n) {
    size_t i = 0, st, ln;
    char ref[2048], abs[4096];
    if (!css_next_part(p, n, &i, &st, &ln) || !css_url_of(p + st, ln, ref, sizeof ref)) return;
    cx->at = CSS_AT_IMPORTS;
    uint32_t layer = cx->layer;
    size_t rest = i;
    /* its layer, then its supports(), each at most once; what is neither is of its media queries */
    for (int part = 0; css_next_part(p, n, &i, &st, &ln); rest = i) {
        if (!part && css_eq_ci(p + st, ln, "layer")) { layer = css_layer_anon(s, cx->layer); part = 1; }
        else if (!part && css_is_fn(p + st, ln, "layer") && css_layer_ok(p + st + 6, ln - 7)) { layer = css_layer_path(s, cx->layer, p + st + 6, ln - 7); part = 1; }
        else if (part < 2 && css_is_fn(p + st, ln, "supports")) {
            if (!css_supports_test(p + st + 9, ln - 10, 0)) return;
            part = 2;
        } else break;
    }
    if (!css_media_matches(p + rest, n - rest) || cx->depth >= 8) return;
    uint32_t r = css_fetch(net, cx, ref, NET_KIND_STYLESHEET, abs, sizeof abs);
    if (!r) return;
    /* an import of a sheet already being read (a cycle) is not read again */
    for (uint32_t a = cx->sheet; a; a = s->sheet[a].parent) {
        amb_span u = s->sheet[a].url;
        if (u.len == strlen(abs) && memcmp(text_ptr(s, u), abs, u.len) == 0) return;
    }
    char base[4096];
    amb_span fu = net->resource[r].final_url;
    snprintf(base, sizeof base, "%.*s", (int)fu.len, text_ptr(net, fu));
    /* in its own encoding, else its importing sheet's */
    size_t bom;
    int enc = css_sheet_encoding(net, r, cx->enc, &bom);
    vector<char> body;
    css_sheet_text(net, r, enc, bom, &body);
    css_sheet_read(s, net, cx->origin, data(body), len(body), abs, cx->sheet, layer, cx->depth + 1, base, cx->scope_host, enc);
}

/* the bytes begin as a font the painter reads: TrueType, OpenType (with TrueType or CFF
   outlines), WOFF, WOFF2 */
static int css_font_magic(const char *b, size_t n) {
    if (n < 4) return 0;
    return (b[0] == 0 && b[1] == 1 && b[2] == 0 && b[3] == 0) || memcmp(b, "true", 4) == 0 || memcmp(b, "OTTO", 4) == 0 ||
           memcmp(b, "wOFF", 4) == 0 || memcmp(b, "wOF2", 4) == 0;
}

/* @font-face: its family, the sources whose format the painter reads, its weight and
   style; the first of those sources that is fetched and is a font */
static void css_font_face(css_style *s, net_loader *net, const css_pctx *cx, const char *t, size_t n) {
    vector<char> family;
    char refs[4][2048], abs[4096], first[4096];
    int nref = 0;
    uint32_t weight = 400;
    int italic = 0;
    size_t d = 0;
    while (d < n) {
        size_t e = d;
        while (e < n && t[e] != ';') {
            if (t[e] == '(') e = css_block_end(t, n, e, '(', ')');
            else if (t[e] == '"' || t[e] == '\'') e = css_string_end(t, n, e);
            if (e < n) e++;
        }
        size_t colon = d;
        while (colon < e && t[colon] != ':') colon++;
        if (colon < e) {
            size_t na = css_skip_ws(t, colon, d), nb = colon, va = css_skip_ws(t, e, colon + 1), vb = e;
            while (nb > na && css_ws(t[nb - 1])) nb--;
            while (vb > va && css_ws(t[vb - 1])) vb--;
            const char *v = t + va;
            size_t vn = vb - va;
            if (css_eq_ci(t + na, nb - na, "font-family")) {
                clear(family);
                if (vn >= 2 && (v[0] == '"' || v[0] == '\'')) append_range(family, v + 1, vn - 2);
                else append_range(family, v, vn);
            } else if (css_eq_ci(t + na, nb - na, "src") && !nref) {
                /* the sources in order: the url()s whose format() is none or one read (the
                   first four) */
                size_t a = 0;
                while (a < vn && nref < 4) {
                    size_t b = css_comma(v, vn, a), i = a, st, ln;
                    int ok = 1;
                    char u[2048];
                    u[0] = 0;
                    while (css_next_part(v, b, &i, &st, &ln)) {
                        if (css_is_fn(v + st, ln, "url")) { if (!css_url_of(v + st, ln, u, sizeof u)) ok = 0; }
                        else if (css_is_fn(v + st, ln, "format")) {
                            char f[64];
                            if (!css_url_of(v + st + 7, ln - 8, f, sizeof f)) snprintf(f, sizeof f, "%.*s", (int)(ln - 8), v + st + 7);
                            for (size_t q = 0; f[q]; q++) f[q] = css_lower(f[q]);
                            if (!css_word_in(f, "truetype opentype woff woff2")) ok = 0;
                        } else if (css_is_fn(v + st, ln, "tech")) ok = 0;
                    }
                    if (ok && u[0]) snprintf(refs[nref++], sizeof refs[0], "%s", u);
                    a = b + 1;
                }
            } else if (css_eq_ci(t + na, nb - na, "font-weight")) {
                double x;
                if (css_eq_ci(v, vn, "bold")) weight = 700;
                else if (css_number(v, vn, &x)) weight = (uint32_t)x;
            } else if (css_eq_ci(t + na, nb - na, "font-style")) italic = vn >= 6 && (css_eq_ci(v, 6, "italic") || css_eq_ci(v, 7, "oblique"));
        }
        d = e + 1;
    }
    if (!len(family) || !nref) return;
    css_face_h h = face_new(s);
    uint32_t fi = h.index;
    amb_span fam = text_add(s, data(family), len(family));
    s->face[fi].family = fam;
    s->face[fi].weight = weight;
    s->face[fi].italic = (uint8_t)italic;
    /* each source fetched in turn till one is a font (as Chromium tries the next when one
       fails to load): the face's URL that one's, else the first fetched, else the first
       as written; an if, as a ternary between two arrays is not lowered (toolchain
       finding) */
    uint32_t r = 0, fetched = 0;
    for (int k = 0; k < nref && !s->face[fi].font.index; k++) {
        r = css_fetch(net, cx, refs[k], NET_KIND_OTHER, abs, sizeof abs);
        if (r && !fetched) {
            fetched = r;
            snprintf(first, sizeof first, "%s", abs);
        }
        if (r && css_font_magic(bytes_ptr(net, net->resource[r].body), net->resource[r].body.len)) s->face[fi].font = resource_handle(net, r);
    }
    amb_span ua;
    if (s->face[fi].font.index) ua = text_add(s, abs, strlen(abs));
    else if (fetched) ua = text_add(s, first, strlen(first));
    else ua = text_add(s, refs[0], strlen(refs[0]));
    s->face[fi].url = ua;
}

/* ---- @container (CSS Conditional 5, 6) ----
   A prelude is a list of queries a comma apart, each a container's name, a condition, or both. A condition is not,
   and or or (not mixed) over conditions in parentheses: a size feature (width, height, inline-size, block-size,
   aspect-ratio, orientation; min- and max- of the range ones) as a plain value, a boolean or a range of one or two
   comparisons, or a style query (style(): a custom property's value as written, or that it has one). The rules in it
   are the sheet's, each knowing its innermost @container (rule.container); a rule applies to an element where each
   @container's condition holds. A condition is answered for the container it asks: the nearest ancestor (for a
   pseudo-element, its element too) whose name is the query's and whose container-type gives the axes its size
   features need. A container whose size layout has not given answers unknown, which is false; so does a feature or
   a query this does not read (scroll-state()), and a prelude this cannot read drops the rule, as Chromium's does. */

/* what a condition is answered against: the container's content box (w x h px, -1 where layout gave none), its font
   size and the root's (em and rem in the query), its first value (style queries; 0 for none); eval 0: the text is
   only read (its axes found, its syntax checked) */
typedef struct css_cqc { double w, h, fs, rem; uint32_t c0; int eval; } css_cqc;

/* the word w at t[i]: a whole word, white space or a parenthesis after it */
static int css_cq_word(const char *t, size_t n, size_t i, const char *w) {
    size_t k = strlen(w);
    return i + k < n && css_bytes_eq(t + i, w, k, 1) && (css_ws(t[i + k]) || t[i + k] == '(');
}

/* the size feature named s[0, n): 1 a length of the inline axis, 2 of the block axis, 3 aspect-ratio, 4 orientation;
   *mm 1 for its min- form, 2 for max- (orientation has none); 0 for none */
static int css_cq_feature(const char *s, size_t n, int *mm) {
    *mm = 0;
    if (n > 4 && (css_bytes_eq(s, "min-", 4, 1) || css_bytes_eq(s, "max-", 4, 1))) {
        *mm = css_lower(s[1]) == 'i' ? 1 : 2;
        s += 4;
        n -= 4;
    }
    if (css_eq_ci(s, n, "width") || css_eq_ci(s, n, "inline-size")) return 1;
    if (css_eq_ci(s, n, "height") || css_eq_ci(s, n, "block-size")) return 2;
    if (css_eq_ci(s, n, "aspect-ratio")) return 3;
    if (!*mm && css_eq_ci(s, n, "orientation")) return 4;
    return 0;
}

/* a value of a query: a length in px (relative units the container's: its em, the root's rem; the viewport's units),
   0 alone; for aspect-ratio (ratio) a number or a ratio a / b. 1 when it is one */
static int css_cq_value(const css_cqc *c, const char *t, size_t n, int ratio, double *out) {
    size_t a = css_skip_ws(t, n, 0), b = n;
    while (b > a && css_ws(t[b - 1])) b--;
    if (b <= a) return 0;
    if (ratio) {
        size_t sl = a;
        while (sl < b && t[sl] != '/') sl++;
        double x, y = 1;
        size_t e1 = sl;
        while (e1 > a && css_ws(t[e1 - 1])) e1--;
        if (css_number(t + a, e1 - a, &x) != e1 - a || x < 0) return 0;
        if (sl < b) {
            size_t s2 = css_skip_ws(t, b, sl + 1);
            if (s2 >= b || css_number(t + s2, b - s2, &y) != b - s2 || y < 0) return 0;
        }
        *out = y > 0 ? x / y : x > 0 ? 1e300 : 0;
        return 1;
    }
    css_cenv e = { c->fs > 0 ? c->fs : 16, c->rem > 0 ? c->rem : 16, -1 };
    css_lin l;
    size_t i = a;
    if (!css_calc_value(t, b, &i, &e, 0, &l) || css_skip_ws(t, b, i) != b || l.open || l.nonlin) return 0;
    if (l.kind == CSS_CK_NUM) { if (l.num != 0) return 0; *out = 0; return 1; }
    if (l.kind != CSS_CK_LEN) return 0;
    *out = l.px;
    return 1;
}

/* a comparison of a range feature, its text at t[i]: 1 <, 2 <=, 3 >, 4 >=, 5 =, its length in *k; 0 for none */
static int css_cq_op(const char *t, size_t n, size_t i, size_t *k) {
    if (i >= n) return 0;
    int eq = i + 1 < n && t[i + 1] == '=';
    *k = eq ? 2 : 1;
    if (t[i] == '<') return eq ? 2 : 1;
    if (t[i] == '>') return eq ? 4 : 3;
    if (t[i] == '=') { *k = 1; return 5; }
    return 0;
}
static int css_cq_cmp(double a, int op, double b) {
    return op == 1 ? a < b : op == 2 ? a <= b : op == 3 ? a > b : op == 4 ? a >= b : a == b;
}

/* a size feature in parentheses, t[0, n) its inside: its value for the container (1, 0; -1 unknown), -2 when it is not
   one; *axes takes the axes it needs */
static int css_cq_size(const css_cqc *c, const char *t, size_t n, int *axes) {
    size_t a = css_skip_ws(t, n, 0), b = n;
    while (b > a && css_ws(t[b - 1])) b--;
    if (b <= a) return -2;
    /* the comparisons and the colon at its top level */
    size_t ops[3], opk[3], colon = 0;
    int opc[3], nops = 0, has_colon = 0;
    for (size_t i = a; i < b; i++) {
        if (t[i] == '(') { i = css_block_end(t, b, i, '(', ')'); continue; }
        size_t k;
        int op = css_cq_op(t, b, i, &k);
        if (op) { if (nops == 2) return -2; ops[nops] = i; opk[nops] = k; opc[nops] = op; nops++; i += k - 1; continue; }
        if (t[i] == ':') { if (has_colon) return -2; has_colon = 1; colon = i; }
    }
    if (has_colon && nops) return -2;
    double fv = 0;
    int known = 0, mm, f;
    if (!nops) {
        size_t ne = has_colon ? colon : b;
        while (ne > a && css_ws(t[ne - 1])) ne--;
        f = css_cq_feature(t + a, ne - a, &mm);
        if (!f || (!has_colon && mm)) return -2;
        *axes |= f == 1 ? 1 : f == 2 ? 2 : 3;
        known = f == 1 ? c->w >= 0 : f == 2 ? c->h >= 0 : c->w >= 0 && c->h >= 0;
        if (known) fv = f == 1 ? c->w : f == 2 ? c->h : c->h > 0 ? c->w / c->h : c->w > 0 ? 1e300 : 0;
        if (!has_colon) return !c->eval ? 1 : !known ? -1 : f == 4 ? 1 : fv != 0;
        const char *v = t + colon + 1;
        size_t vn = b - colon - 1;
        if (f == 4) {
            size_t va = css_skip_ws(v, vn, 0), vb = vn;
            while (vb > va && css_ws(v[vb - 1])) vb--;
            int portrait = css_eq_ci(v + va, vb - va, "portrait");
            if (!portrait && !css_eq_ci(v + va, vb - va, "landscape")) return -2;
            if (!c->eval) return 1;
            if (!known) return -1;
            return portrait == (c->h >= c->w);
        }
        double qv;
        if (!css_cq_value(c, v, vn, f == 3, &qv)) return -2;
        if (!c->eval) return 1;
        if (!known) return -1;
        return mm == 1 ? fv >= qv : mm == 2 ? fv <= qv : fv == qv;
    }
    /* a range: name op value, value op name, or value op name op value */
    size_t ps[3], pe[3];
    ps[0] = a;
    pe[0] = ops[0];
    ps[1] = ops[0] + opk[0];
    pe[1] = nops == 2 ? ops[1] : b;
    if (nops == 2) { ps[2] = ops[1] + opk[1]; pe[2] = b; }
    int np = nops + 1, which = -1;
    for (int k = 0; k < np; k++) {
        size_t s0 = css_skip_ws(t, pe[k], ps[k]), e0 = pe[k];
        while (e0 > s0 && css_ws(t[e0 - 1])) e0--;
        ps[k] = s0;
        pe[k] = e0;
        int m2;
        if (e0 > s0 && css_cq_feature(t + s0, e0 - s0, &m2) && !m2) { if (which >= 0) return -2; which = k; }
    }
    if (which < 0 || (np == 3 && which != 1)) return -2;
    f = css_cq_feature(t + ps[which], pe[which] - ps[which], &mm);
    if (f == 4) return -2;
    if (np == 3) {
        int lo = opc[0] <= 2, hi = opc[1] <= 2;
        if (opc[0] == 5 || opc[1] == 5 || lo != hi) return -2;
    }
    *axes |= f == 1 ? 1 : f == 2 ? 2 : 3;
    known = f == 1 ? c->w >= 0 : f == 2 ? c->h >= 0 : c->w >= 0 && c->h >= 0;
    if (known) fv = f == 1 ? c->w : f == 2 ? c->h : c->h > 0 ? c->w / c->h : c->w > 0 ? 1e300 : 0;
    int r = 1;
    for (int k = 0; k < np; k++) {
        if (k == which) continue;
        double qv;
        if (!css_cq_value(c, t + ps[k], pe[k] - ps[k], f == 3, &qv)) return -2;
        if (!c->eval || !known) continue;
        /* value op name: the feature on the right of its comparison */
        if (k < which) r &= css_cq_cmp(qv, opc[k], fv);
        else r &= css_cq_cmp(fv, opc[k - 1], qv);
    }
    if (!c->eval) return 1;
    return known ? r : -1;
}

/* a style feature, t[0, n): a custom property's value on the container equal to the one written (as text, its white
   space about it gone), or that it has one; another property's is false, as Chromium answers it */
static int css_cq_style_feature(const css_style *s, const css_cqc *c, const char *t, size_t n) {
    size_t a = css_skip_ws(t, n, 0), b = n;
    while (b > a && css_ws(t[b - 1])) b--;
    size_t colon = a;
    while (colon < b && t[colon] != ':') colon++;
    size_t ne = colon;
    while (ne > a && css_ws(t[ne - 1])) ne--;
    if (ne <= a || !css_is_ident(t + a, ne - a)) return -2;
    if (!c->eval) return 1;
    if (ne - a < 3 || t[a] != '-' || t[a + 1] != '-' || !c->c0) return 0;
    size_t va = colon < b ? css_skip_ws(t, b, colon + 1) : b;
    uint32_t name = names_find(s, t + a, ne - a);
    if (!name) return 0;
    uint32_t sid = s->cval[c->c0].style;
    for (uint32_t e = c->c0 + CSS_NPROPS; e < s->cval_len && s->cval[e].style == sid; e++) {
        if (s->cval[e].prop != CSS_PROP_CUSTOM || s->cval[e].word != name) continue;
        if (s->cval[e].how == CSS_HOW_INITIAL) return 0;
        if (colon >= b) return 1;
        amb_span sp = s->cval[e].text;
        const char *v = text_ptr(s, sp);
        size_t x = 0, y = sp.len;
        while (x < y && css_ws(v[x])) x++;
        while (y > x && css_ws(v[y - 1])) y--;
        return y - x == b - va && memcmp(v + x, t + va, y - x) == 0;
    }
    return 0;
}

static int css_cq_cond(const css_style *s, const css_cqc *c, const char *t, size_t n, int depth, int style, int *axes);

/* a condition in parentheses (or a style() or scroll-state() of one) at t[*i]: its value, -2 when it is none; *i past it.
   In a style query (style) its inside is a style feature or a condition over them */
static int css_cq_in_parens(const css_style *s, const css_cqc *c, const char *t, size_t n, size_t *i, int depth, int style, int *axes) {
    size_t p = *i;
    if (p >= n) return -2;
    int fn = 0;
    if (t[p] != '(') {
        if (!style && p + 6 <= n && css_bytes_eq(t + p, "style(", 6, 1)) { fn = 1; p += 5; }
        else if (!style && p + 13 <= n && css_bytes_eq(t + p, "scroll-state(", 13, 1)) { fn = 2; p += 12; }
        else return -2;
    }
    size_t e = css_block_end(t, n, p, '(', ')');
    if (e >= n) return -2;
    *i = e + 1;
    const char *in = t + p + 1;
    size_t inn = e - p - 1, a = css_skip_ws(in, inn, 0);
    if (fn == 2) return c->eval ? -1 : 1;      /* scroll-state(): not read; unknown */
    int nested = a < inn && (in[a] == '(' || css_cq_word(in, inn, a, "not") ||
                             (!style && !fn && ((a + 6 <= inn && css_bytes_eq(in + a, "style(", 6, 1)) ||
                                                (a + 13 <= inn && css_bytes_eq(in + a, "scroll-state(", 13, 1)))));
    if (fn == 1) return nested ? css_cq_cond(s, c, in, inn, depth + 1, 1, axes) : css_cq_style_feature(s, c, in, inn);
    if (nested) return css_cq_cond(s, c, in, inn, depth + 1, style, axes);
    return style ? css_cq_style_feature(s, c, in, inn) : css_cq_size(c, in, inn, axes);
}

/* a condition, t[0, n) whole: not, and or or over conditions in parentheses (Kleene's logic: unknown -1). -2 when it
   is not one this reads */
static int css_cq_cond(const css_style *s, const css_cqc *c, const char *t, size_t n, int depth, int style, int *axes) {
    if (depth > 16) return -2;
    size_t i = css_skip_ws(t, n, 0);
    if (i >= n) return -2;
    if (css_cq_word(t, n, i, "not")) {
        i = css_skip_ws(t, n, i + 3);
        int r = css_cq_in_parens(s, c, t, n, &i, depth, style, axes);
        if (r == -2 || css_skip_ws(t, n, i) != n) return -2;
        return r < 0 ? -1 : !r;
    }
    int r = css_cq_in_parens(s, c, t, n, &i, depth, style, axes), op = 0;
    if (r == -2) return -2;
    for (;;) {
        i = css_skip_ws(t, n, i);
        if (i >= n) return r;
        int o = css_cq_word(t, n, i, "and") ? 1 : css_cq_word(t, n, i, "or") ? 2 : 0;
        if (!o || (op && o != op)) return -2;
        op = o;
        i = css_skip_ws(t, n, i + (o == 1 ? 3 : 2));
        int q = css_cq_in_parens(s, c, t, n, &i, depth, style, axes);
        if (q == -2) return -2;
        if (op == 1) r = r == 0 || q == 0 ? 0 : r < 0 || q < 0 ? -1 : 1;
        else r = r == 1 || q == 1 ? 1 : r < 0 || q < 0 ? -1 : 0;
    }
}

/* one query of a prelude, q[0, n): its container's name (*na, *nl; none: *nl 0) and its condition (*ca, *cl; none: *cl
   0); 0 when it is none this reads (a name of none, and, or, not or a CSS-wide keyword; neither part) */
static int css_cq_split(const char *q, size_t n, size_t *na, size_t *nl, size_t *ca, size_t *cl) {
    size_t a = css_skip_ws(q, n, 0), b = n;
    while (b > a && css_ws(q[b - 1])) b--;
    *nl = 0;
    *cl = 0;
    if (b <= a) return 0;
    size_t e = a;
    while (e < b && css_namechar(q[e])) e++;
    if (e > a && (e == b || q[e] != '(') && !css_eq_ci(q + a, e - a, "not")) {
        if (!css_is_ident(q + a, e - a) || css_eq_ci(q + a, e - a, "none") || css_eq_ci(q + a, e - a, "and") || css_eq_ci(q + a, e - a, "or") ||
            css_eq_ci(q + a, e - a, "initial") || css_eq_ci(q + a, e - a, "inherit") || css_eq_ci(q + a, e - a, "unset") ||
            css_eq_ci(q + a, e - a, "revert") || css_eq_ci(q + a, e - a, "revert-layer") || css_eq_ci(q + a, e - a, "default")) return 0;
        *na = a;
        *nl = e - a;
        a = css_skip_ws(q, b, e);
    }
    if (a < b) { *ca = a; *cl = b - a; }
    return *nl || *cl;
}

/* an @container's prelude this reads: each of its queries, their conditions read */
static int css_cq_prelude_ok(const css_style *s, const char *pre, size_t pn) {
    css_cqc c;
    memset(&c, 0, sizeof c);
    size_t a = 0;
    for (;;) {
        size_t b = css_comma(pre, pn, a), na, nl, ca, cl;
        if (!css_cq_split(pre + a, b - a, &na, &nl, &ca, &cl)) return 0;
        int axes = 0;
        if (cl && css_cq_cond(s, &c, pre + a + ca, cl, 0, 0, &axes) == -2) return 0;
        if (b >= pn) return 1;
        a = b + 1;
    }
}

/* an @container rule: its query kept (cquery: its prelude as written, white space about it gone; a style query compares
   its value as written), its rules the sheet's in it. -1 when its prelude is none */
static int css_container_rule(css_style *s, net_loader *net, css_pctx *cx, const char *pre, size_t pn, const char *blk, size_t bn) {
    if (!css_cq_prelude_ok(s, pre, pn)) return -1;
    if (cx->idle) { css_group(s, net, cx, blk, bn); return 1; }
    size_t a = css_skip_ws(pre, pn, 0), b = pn;
    while (b > a && css_ws(pre[b - 1])) b--;
    css_cquery_h h = cquery_new(s);
    amb_span sp = text_add(s, pre + a, b - a);
    s->cquery[h.index].text = sp;
    s->cquery[h.index].parent = cx->container;
    s->cquery[h.index].sheet = cx->sheet;
    uint32_t outer = cx->container;
    cx->container = h.index;
    css_group(s, net, cx, blk, bn);
    cx->container = outer;
    return 1;
}

/* ---- @counter-style (CSS Counter Styles 3) ----
   A sheet's @counter-style rule is kept as a record (cstyle): its name, its system, its descriptors as written. A
   counter's value is written by its style's algorithm: cyclic, fixed (from its first value), symbolic, alphabetic,
   numeric, additive (its weights in order), or extends (another style's, the descriptors it gives over its own);
   its range (auto: the system's), negative sign, pad, prefix and suffix (a marker's) as the descriptors give them,
   its fallback where the range or the algorithm gives nothing (decimal past a cycle of fallbacks). The predefined
   styles are Chromium's (css_cs_ua): the spec's simple ones, its complex ones by Chromium's algorithms (the
   Chinese, Japanese and Korean longhands, Hebrew to 999999, Armenian to 99999999, Ethiopic numbers), and the
   legacy ones Chromium keeps (ethiopic-halehame..., hangul, hangul-consonant, urdu). speak-as is read and ignored;
   symbols() and images as symbols are not read (Chromium reads neither). */

/* the predefined counter styles, as Chromium defines them: a name, then its descriptors */
static const char *const css_cs_ua[] = {
    "decimal", "system: numeric; symbols: '0' '1' '2' '3' '4' '5' '6' '7' '8' '9';",
    "decimal-leading-zero", "system: extends decimal; pad: 2 '0';",
    "arabic-indic", "system: numeric; symbols: '\\660' '\\661' '\\662' '\\663' '\\664' '\\665' '\\666' '\\667' '\\668' '\\669';",
    "armenian", "system: -internal-upper-armenian; range: 1 99999999;",
    "upper-armenian", "system: extends armenian;",
    "lower-armenian", "system: -internal-lower-armenian; range: 1 99999999;",
    "bengali", "system: numeric; symbols: '\\9E6' '\\9E7' '\\9E8' '\\9E9' '\\9EA' '\\9EB' '\\9EC' '\\9ED' '\\9EE' '\\9EF';",
    "cambodian", "system: numeric; symbols: '\\17E0' '\\17E1' '\\17E2' '\\17E3' '\\17E4' '\\17E5' '\\17E6' '\\17E7' '\\17E8' '\\17E9';",
    "khmer", "system: extends cambodian;",
    "cjk-decimal", "system: numeric; range: 0 infinite; symbols: '\\3007' '\\4E00' '\\4E8C' '\\4E09' '\\56DB' '\\4E94' '\\516D' '\\4E03' "
                   "'\\516B' '\\4E5D'; suffix: '\\3001';",
    "devanagari", "system: numeric; symbols: '\\966' '\\967' '\\968' '\\969' '\\96A' '\\96B' '\\96C' '\\96D' '\\96E' '\\96F';",
    "georgian", "system: additive; range: 1 19999; additive-symbols: 10000 '\\10F5', 9000 '\\10F0', 8000 '\\10EF', 7000 '\\10F4', "
                "6000 '\\10EE', 5000 '\\10ED', 4000 '\\10EC', 3000 '\\10EB', 2000 '\\10EA', 1000 '\\10E9', 900 '\\10E8', 800 '\\10E7', "
                "700 '\\10E6', 600 '\\10E5', 500 '\\10E4', 400 '\\10F3', 300 '\\10E2', 200 '\\10E1', 100 '\\10E0', 90 '\\10DF', 80 '\\10DE', "
                "70 '\\10DD', 60 '\\10F2', 50 '\\10DC', 40 '\\10DB', 30 '\\10DA', 20 '\\10D9', 10 '\\10D8', 9 '\\10D7', 8 '\\10F1', "
                "7 '\\10D6', 6 '\\10D5', 5 '\\10D4', 4 '\\10D3', 3 '\\10D2', 2 '\\10D1', 1 '\\10D0';",
    "gujarati", "system: numeric; symbols: '\\AE6' '\\AE7' '\\AE8' '\\AE9' '\\AEA' '\\AEB' '\\AEC' '\\AED' '\\AEE' '\\AEF';",
    "gurmukhi", "system: numeric; symbols: '\\A66' '\\A67' '\\A68' '\\A69' '\\A6A' '\\A6B' '\\A6C' '\\A6D' '\\A6E' '\\A6F';",
    "hebrew", "system: -internal-hebrew; range: 0 999999;",
    "kannada", "system: numeric; symbols: '\\CE6' '\\CE7' '\\CE8' '\\CE9' '\\CEA' '\\CEB' '\\CEC' '\\CED' '\\CEE' '\\CEF';",
    "lao", "system: numeric; symbols: '\\ED0' '\\ED1' '\\ED2' '\\ED3' '\\ED4' '\\ED5' '\\ED6' '\\ED7' '\\ED8' '\\ED9';",
    "malayalam", "system: numeric; symbols: '\\D66' '\\D67' '\\D68' '\\D69' '\\D6A' '\\D6B' '\\D6C' '\\D6D' '\\D6E' '\\D6F';",
    "mongolian", "system: numeric; symbols: '\\1810' '\\1811' '\\1812' '\\1813' '\\1814' '\\1815' '\\1816' '\\1817' '\\1818' '\\1819';",
    "myanmar", "system: numeric; symbols: '\\1040' '\\1041' '\\1042' '\\1043' '\\1044' '\\1045' '\\1046' '\\1047' '\\1048' '\\1049';",
    "oriya", "system: numeric; symbols: '\\B66' '\\B67' '\\B68' '\\B69' '\\B6A' '\\B6B' '\\B6C' '\\B6D' '\\B6E' '\\B6F';",
    "persian", "system: numeric; symbols: '\\6F0' '\\6F1' '\\6F2' '\\6F3' '\\6F4' '\\6F5' '\\6F6' '\\6F7' '\\6F8' '\\6F9';",
    "lower-roman", "system: additive; range: 1 3999; additive-symbols: 1000 m, 900 cm, 500 d, 400 cd, 100 c, 90 xc, 50 l, 40 xl, 10 x, "
                   "9 ix, 5 v, 4 iv, 1 i;",
    "upper-roman", "system: additive; range: 1 3999; additive-symbols: 1000 M, 900 CM, 500 D, 400 CD, 100 C, 90 XC, 50 L, 40 XL, 10 X, "
                   "9 IX, 5 V, 4 IV, 1 I;",
    "tamil", "system: numeric; symbols: '\\BE6' '\\BE7' '\\BE8' '\\BE9' '\\BEA' '\\BEB' '\\BEC' '\\BED' '\\BEE' '\\BEF';",
    "telugu", "system: numeric; symbols: '\\C66' '\\C67' '\\C68' '\\C69' '\\C6A' '\\C6B' '\\C6C' '\\C6D' '\\C6E' '\\C6F';",
    "thai", "system: numeric; symbols: '\\E50' '\\E51' '\\E52' '\\E53' '\\E54' '\\E55' '\\E56' '\\E57' '\\E58' '\\E59';",
    "tibetan", "system: numeric; symbols: '\\F20' '\\F21' '\\F22' '\\F23' '\\F24' '\\F25' '\\F26' '\\F27' '\\F28' '\\F29';",
    "lower-alpha", "system: alphabetic; symbols: a b c d e f g h i j k l m n o p q r s t u v w x y z;",
    "lower-latin", "system: extends lower-alpha;",
    "upper-alpha", "system: alphabetic; symbols: A B C D E F G H I J K L M N O P Q R S T U V W X Y Z;",
    "upper-latin", "system: extends upper-alpha;",
    "lower-greek", "system: alphabetic; symbols: '\\3B1' '\\3B2' '\\3B3' '\\3B4' '\\3B5' '\\3B6' '\\3B7' '\\3B8' '\\3B9' '\\3BA' '\\3BB' "
                   "'\\3BC' '\\3BD' '\\3BE' '\\3BF' '\\3C0' '\\3C1' '\\3C3' '\\3C4' '\\3C5' '\\3C6' '\\3C7' '\\3C8' '\\3C9';",
    "hiragana", "system: alphabetic; symbols: '\\3042' '\\3044' '\\3046' '\\3048' '\\304A' '\\304B' '\\304D' '\\304F' '\\3051' '\\3053' "
                "'\\3055' '\\3057' '\\3059' '\\305B' '\\305D' '\\305F' '\\3061' '\\3064' '\\3066' '\\3068' '\\306A' '\\306B' '\\306C' '\\306D' "
                "'\\306E' '\\306F' '\\3072' '\\3075' '\\3078' '\\307B' '\\307E' '\\307F' '\\3080' '\\3081' '\\3082' '\\3084' '\\3086' '\\3088' "
                "'\\3089' '\\308A' '\\308B' '\\308C' '\\308D' '\\308F' '\\3090' '\\3091' '\\3092' '\\3093'; suffix: '\\3001';",
    "hiragana-iroha", "system: alphabetic; symbols: '\\3044' '\\308D' '\\306F' '\\306B' '\\307B' '\\3078' '\\3068' '\\3061' '\\308A' "
                      "'\\306C' '\\308B' '\\3092' '\\308F' '\\304B' '\\3088' '\\305F' '\\308C' '\\305D' '\\3064' '\\306D' '\\306A' '\\3089' "
                      "'\\3080' '\\3046' '\\3090' '\\306E' '\\304A' '\\304F' '\\3084' '\\307E' '\\3051' '\\3075' '\\3053' '\\3048' '\\3066' "
                      "'\\3042' '\\3055' '\\304D' '\\3086' '\\3081' '\\307F' '\\3057' '\\3091' '\\3072' '\\3082' '\\305B' '\\3059'; "
                      "suffix: '\\3001';",
    "katakana", "system: alphabetic; symbols: '\\30A2' '\\30A4' '\\30A6' '\\30A8' '\\30AA' '\\30AB' '\\30AD' '\\30AF' '\\30B1' '\\30B3' "
                "'\\30B5' '\\30B7' '\\30B9' '\\30BB' '\\30BD' '\\30BF' '\\30C1' '\\30C4' '\\30C6' '\\30C8' '\\30CA' '\\30CB' '\\30CC' '\\30CD' "
                "'\\30CE' '\\30CF' '\\30D2' '\\30D5' '\\30D8' '\\30DB' '\\30DE' '\\30DF' '\\30E0' '\\30E1' '\\30E2' '\\30E4' '\\30E6' '\\30E8' "
                "'\\30E9' '\\30EA' '\\30EB' '\\30EC' '\\30ED' '\\30EF' '\\30F0' '\\30F1' '\\30F2' '\\30F3'; suffix: '\\3001';",
    "katakana-iroha", "system: alphabetic; symbols: '\\30A4' '\\30ED' '\\30CF' '\\30CB' '\\30DB' '\\30D8' '\\30C8' '\\30C1' '\\30EA' "
                      "'\\30CC' '\\30EB' '\\30F2' '\\30EF' '\\30AB' '\\30E8' '\\30BF' '\\30EC' '\\30BD' '\\30C4' '\\30CD' '\\30CA' '\\30E9' "
                      "'\\30E0' '\\30A6' '\\30F0' '\\30CE' '\\30AA' '\\30AF' '\\30E4' '\\30DE' '\\30B1' '\\30D5' '\\30B3' '\\30A8' '\\30C6' "
                      "'\\30A2' '\\30B5' '\\30AD' '\\30E6' '\\30E1' '\\30DF' '\\30B7' '\\30F1' '\\30D2' '\\30E2' '\\30BB' '\\30B9'; "
                      "suffix: '\\3001';",
    "disc", "system: cyclic; symbols: '\\2022'; suffix: ' ';",
    "circle", "system: cyclic; symbols: '\\25E6'; suffix: ' ';",
    "square", "system: cyclic; symbols: '\\25A0'; suffix: ' ';",
    "disclosure-open", "system: cyclic; symbols: '\\25BE'; suffix: ' ';",
    "disclosure-closed", "system: cyclic; symbols: '\\25B8'; suffix: ' ';",
    "cjk-earthly-branch", "system: fixed; symbols: '\\5B50' '\\4E11' '\\5BC5' '\\536F' '\\8FB0' '\\5DF3' '\\5348' '\\672A' '\\7533' "
                          "'\\9149' '\\620C' '\\4EA5'; suffix: '\\3001'; fallback: cjk-decimal;",
    "cjk-heavenly-stem", "system: fixed; symbols: '\\7532' '\\4E59' '\\4E19' '\\4E01' '\\620A' '\\5DF1' '\\5E9A' '\\8F9B' '\\58EC' '\\7678'; "
                         "suffix: '\\3001'; fallback: cjk-decimal;",
    "japanese-informal", "system: additive; range: -9999 9999; additive-symbols: 9000 '\\4E5D\\5343', 8000 '\\516B\\5343', "
                         "7000 '\\4E03\\5343', 6000 '\\516D\\5343', 5000 '\\4E94\\5343', 4000 '\\56DB\\5343', 3000 '\\4E09\\5343', "
                         "2000 '\\4E8C\\5343', 1000 '\\5343', 900 '\\4E5D\\767E', 800 '\\516B\\767E', 700 '\\4E03\\767E', 600 '\\516D\\767E', "
                         "500 '\\4E94\\767E', 400 '\\56DB\\767E', 300 '\\4E09\\767E', 200 '\\4E8C\\767E', 100 '\\767E', 90 '\\4E5D\\5341', "
                         "80 '\\516B\\5341', 70 '\\4E03\\5341', 60 '\\516D\\5341', 50 '\\4E94\\5341', 40 '\\56DB\\5341', 30 '\\4E09\\5341', "
                         "20 '\\4E8C\\5341', 10 '\\5341', 9 '\\4E5D', 8 '\\516B', 7 '\\4E03', 6 '\\516D', 5 '\\4E94', 4 '\\56DB', 3 '\\4E09', "
                         "2 '\\4E8C', 1 '\\4E00', 0 '\\3007'; suffix: '\\3001'; negative: '\\30DE\\30A4\\30CA\\30B9'; fallback: cjk-decimal;",
    "japanese-formal", "system: additive; range: -9999 9999; additive-symbols: 9000 '\\4E5D\\9621', 8000 '\\516B\\9621', "
                       "7000 '\\4E03\\9621', 6000 '\\516D\\9621', 5000 '\\4F0D\\9621', 4000 '\\56DB\\9621', 3000 '\\53C2\\9621', "
                       "2000 '\\5F10\\9621', 1000 '\\58F1\\9621', 900 '\\4E5D\\767E', 800 '\\516B\\767E', 700 '\\4E03\\767E', "
                       "600 '\\516D\\767E', 500 '\\4F0D\\767E', 400 '\\56DB\\767E', 300 '\\53C2\\767E', 200 '\\5F10\\767E', "
                       "100 '\\58F1\\767E', 90 '\\4E5D\\62FE', 80 '\\516B\\62FE', 70 '\\4E03\\62FE', 60 '\\516D\\62FE', 50 '\\4F0D\\62FE', "
                       "40 '\\56DB\\62FE', 30 '\\53C2\\62FE', 20 '\\5F10\\62FE', 10 '\\58F1\\62FE', 9 '\\4E5D', 8 '\\516B', 7 '\\4E03', "
                       "6 '\\516D', 5 '\\4F0D', 4 '\\56DB', 3 '\\53C2', 2 '\\5F10', 1 '\\58F1', 0 '\\96F6'; suffix: '\\3001'; "
                       "negative: '\\30DE\\30A4\\30CA\\30B9'; fallback: cjk-decimal;",
    "korean-hangul-formal", "system: -internal-korean-hangul-formal; suffix: ', '; negative: '\\B9C8\\C774\\B108\\C2A4  '; fallback: cjk-decimal;",
    "korean-hanja-informal", "system: -internal-korean-hanja-informal; suffix: ', '; negative: '\\B9C8\\C774\\B108\\C2A4  '; fallback: cjk-decimal;",
    "korean-hanja-formal", "system: -internal-korean-hanja-formal; suffix: ', '; negative: '\\B9C8\\C774\\B108\\C2A4  '; fallback: cjk-decimal;",
    "simp-chinese-informal", "system: -internal-simp-chinese-informal; suffix: '\\3001'; negative: '\\8D1F'; fallback: cjk-decimal;",
    "simp-chinese-formal", "system: -internal-simp-chinese-formal; suffix: '\\3001'; negative: '\\8D1F'; fallback: cjk-decimal;",
    "trad-chinese-informal", "system: -internal-trad-chinese-informal; suffix: '\\3001'; negative: '\\8CA0'; fallback: cjk-decimal;",
    "trad-chinese-formal", "system: -internal-trad-chinese-formal; suffix: '\\3001'; negative: '\\8CA0'; fallback: cjk-decimal;",
    "cjk-ideographic", "system: extends trad-chinese-informal;",
    "ethiopic-numeric", "system: -internal-ethiopic-numeric; range: 1 infinite; suffix: '/ ';",
    "ethiopic-halehame", "system: alphabetic; symbols: '\\1200' '\\1208' '\\1210' '\\1218' '\\1220' '\\1228' '\\1230' '\\1240' '\\1260' "
                         "'\\1270' '\\1280' '\\1290' '\\12A0' '\\12A8' '\\12C8' '\\12D0' '\\12D8' '\\12E8' '\\12F0' '\\1308' '\\1320' '\\1330' "
                         "'\\1338' '\\1340' '\\1348' '\\1350'; suffix: '\\1366 ';",
    "ethiopic-halehame-am", "system: alphabetic; symbols: '\\1200' '\\1208' '\\1210' '\\1218' '\\1220' '\\1228' '\\1230' '\\1238' '\\1240' "
                            "'\\1260' '\\1270' '\\1278' '\\1280' '\\1290' '\\1298' '\\12A0' '\\12A8' '\\12B8' '\\12C8' '\\12D0' '\\12D8' '\\12E0' "
                            "'\\12E8' '\\12F0' '\\1300' '\\1308' '\\1320' '\\1328' '\\1330' '\\1338' '\\1340' '\\1348' '\\1350'; suffix: '\\1366 ';",
    "ethiopic-halehame-ti-er", "system: alphabetic; symbols: '\\1200' '\\1208' '\\1210' '\\1218' '\\1228' '\\1230' '\\1238' '\\1240' "
                               "'\\1250' '\\1260' '\\1270' '\\1278' '\\1290' '\\1298' '\\12A0' '\\12A8' '\\12B8' '\\12C8' '\\12D0' '\\12D8' "
                               "'\\12E0' '\\12E8' '\\12F0' '\\1300' '\\1308' '\\1320' '\\1328' '\\1330' '\\1338' '\\1348' '\\1350'; "
                               "suffix: '\\1366 ';",
    "ethiopic-halehame-ti-et", "system: alphabetic; symbols: '\\1200' '\\1208' '\\1210' '\\1218' '\\1220' '\\1228' '\\1230' '\\1238' "
                               "'\\1240' '\\1250' '\\1260' '\\1270' '\\1278' '\\1280' '\\1290' '\\1298' '\\12A0' '\\12A8' '\\12B8' '\\12C8' "
                               "'\\12D0' '\\12D8' '\\12E0' '\\12E8' '\\12F0' '\\1300' '\\1308' '\\1320' '\\1328' '\\1330' '\\1338' '\\1340' "
                               "'\\1348' '\\1350'; suffix: '\\1366 ';",
    "hangul", "system: alphabetic; symbols: '\\AC00' '\\B098' '\\B2E4' '\\B77C' '\\B9C8' '\\BC14' '\\C0AC' '\\C544' '\\C790' '\\CC28' "
              "'\\CE74' '\\D0C0' '\\D30C' '\\D558';",
    "hangul-consonant", "system: alphabetic; symbols: '\\3131' '\\3134' '\\3137' '\\3139' '\\3141' '\\3142' '\\3145' '\\3147' '\\3148' "
                        "'\\314A' '\\314B' '\\314C' '\\314D' '\\314E';",
    "urdu", "system: extends persian;",
};
#define CSS_CS_NUA (sizeof css_cs_ua / sizeof css_cs_ua[0] / 2)

/* the systems: the spec's, then Chromium's own algorithms for the complex predefined styles */
enum { CS_NONE, CS_CYCLIC, CS_NUMERIC, CS_ALPHABETIC, CS_SYMBOLIC, CS_ADDITIVE, CS_FIXED, CS_EXTENDS, CS_HEBREW, CS_UARMENIAN,
       CS_LARMENIAN, CS_SCH_INF, CS_SCH_FORM, CS_TCH_INF, CS_TCH_FORM, CS_KO_HANGUL, CS_KO_HANJA_INF, CS_KO_HANJA_FORM, CS_ETHIOPIC };
enum { CSS_CS_SYMS = 64, CSS_CS_RANGES = 8, CSS_CS_BUF = 2048 };

/* a counter style read: its system (fixed's first value), symbols and additive weights, range, negative, pad, prefix
   and suffix (each a span of buf, *_l 0xffff when not given), fallback, what it extends; predefined, and which of
   the predefined symbol markers it is or extends (lay's codes: 1 disc, 2 circle, 3 square, 9 disclosure-closed, 10
   disclosure-open) */
typedef struct css_cs {
    int system, nsym, nrange, has_range, symbol;
    long first, pad, weight[CSS_CS_SYMS], rlo[CSS_CS_RANGES], rhi[CSS_CS_RANGES];
    uint16_t so[CSS_CS_SYMS], sl[CSS_CS_SYMS];
    uint16_t neg_o, neg_l, nsuf_o, nsuf_l, pre_o, pre_l, suf_o, suf_l, pads_o, pads_l;
    char fb[64], ext[64];
    uint32_t tree;                         /* the tree of its rule, whose names its fallback and what it extends are */
    uint16_t bn;
    char buf[CSS_CS_BUF];
} css_cs;
#define CSS_CS_UNSET 0xffff

static void css_put_cp(vector<char> *out, uint32_t cp) {
    if (cp < 0x80) push(out, (char)cp);
    else if (cp < 0x800) { push(out, (char)(0xC0 | cp >> 6)); push(out, (char)(0x80 | (cp & 0x3F))); }
    else if (cp < 0x10000) {
        push(out, (char)(0xE0 | cp >> 12));
        push(out, (char)(0x80 | (cp >> 6 & 0x3F)));
        push(out, (char)(0x80 | (cp & 0x3F)));
    } else {
        push(out, (char)(0xF0 | cp >> 18));
        push(out, (char)(0x80 | (cp >> 12 & 0x3F)));
        push(out, (char)(0x80 | (cp >> 6 & 0x3F)));
        push(out, (char)(0x80 | (cp & 0x3F)));
    }
}
static void css_cs_put_cp(css_cs *c, uint32_t cp) {
    char u[4];
    int k = 0;
    if (cp < 0x80) u[k++] = (char)cp;
    else if (cp < 0x800) { u[k++] = (char)(0xC0 | cp >> 6); u[k++] = (char)(0x80 | (cp & 0x3F)); }
    else if (cp < 0x10000) { u[k++] = (char)(0xE0 | cp >> 12); u[k++] = (char)(0x80 | (cp >> 6 & 0x3F)); u[k++] = (char)(0x80 | (cp & 0x3F)); }
    else {
        u[k++] = (char)(0xF0 | cp >> 18);
        u[k++] = (char)(0x80 | (cp >> 12 & 0x3F));
        u[k++] = (char)(0x80 | (cp >> 6 & 0x3F));
        u[k++] = (char)(0x80 | (cp & 0x3F));
    }
    if (c->bn + k > CSS_CS_BUF) return;
    memcpy(c->buf + c->bn, u, (size_t)k);
    c->bn = (uint16_t)(c->bn + k);
}
/* a symbol at t[*i]: a string or an identifier, its escapes made characters, appended to c's buf (its start *o and
   length *l); *i past it. 0 when there is none */
static int css_cs_symbol(css_cs *c, const char *t, size_t n, size_t *i, uint16_t *o, uint16_t *l) {
    size_t p = css_skip_ws(t, n, *i);
    if (p >= n) return 0;
    char q = t[p] == '"' || t[p] == '\'' ? t[p] : 0;
    if (!q && !(css_namechar(t[p]) || t[p] == '\\')) return 0;
    if (!q && css_is_digit(t[p])) return 0;
    *o = c->bn;
    if (q) p++;
    while (p < n) {
        char ch = t[p];
        if (q && ch == q) { p++; break; }
        if (!q && !(css_namechar(ch) || ch == '\\')) break;
        if (ch == '\\' && p + 1 < n) {
            p++;
            uint32_t cp = 0;
            int k = 0;
            while (k < 6 && p < n) {
                int v = css_hex(t[p]);
                if (v < 0) break;
                cp = cp * 16 + (uint32_t)v;
                p++;
                k++;
            }
            if (k == 0) { css_cs_put_cp(c, (unsigned char)t[p]); p++; continue; }
            if (p < n && css_ws(t[p])) p++;
            if (cp == 0 || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) cp = 0xFFFD;
            css_cs_put_cp(c, cp);
            continue;
        }
        if (c->bn < CSS_CS_BUF) c->buf[c->bn++] = ch;
        p++;
    }
    *l = (uint16_t)(c->bn - *o);
    *i = p;
    return 1;
}
/* a string token's value (t[0, n) its quotes included), its escapes made characters, appended to out */
static void css_string_text(const char *t, size_t n, vector<char> *out) {
    if (n < 2) return;
    for (size_t p = 1; p + 1 < n;) {
        if (t[p] != '\\') { push(out, t[p]); p++; continue; }
        p++;
        if (p + 1 >= n) break;
        if (t[p] == '\n') { p++; continue; }
        uint32_t cp = 0;
        int k = 0;
        while (k < 6 && p + 1 < n) {
            int v = css_hex(t[p]);
            if (v < 0) break;
            cp = cp * 16 + (uint32_t)v;
            p++;
            k++;
        }
        if (k == 0) { push(out, t[p]); p++; continue; }
        if (p + 1 < n && css_ws(t[p])) p++;
        if (cp == 0 || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) cp = 0xFFFD;
        css_put_cp(out, cp);
    }
}

/* an integer at t[*i] (or infinite, *inf): 1 when it is one, *i past it */
static int css_cs_int(const char *t, size_t n, size_t *i, long *v, int *inf) {
    size_t p = css_skip_ws(t, n, *i), b = p;
    *inf = 0;
    if (p + 8 <= n && css_eq_ci(t + p, 8, "infinite")) { *inf = 1; *i = p + 8; return 1; }
    if (p < n && (t[p] == '-' || t[p] == '+')) p++;
    size_t d0 = p;
    while (p < n && css_is_digit(t[p])) p++;
    if (p == d0) return 0;
    long x = 0;
    for (size_t k = d0; k < p; k++) if (x < 1000000000000L) x = x * 10 + (t[k] - '0');
    *v = t[b] == '-' ? -x : x;
    *i = p;
    return 1;
}

/* the descriptors' text of a counter style read into c (over what it holds: an extended style's); 0 when its system
   and symbols are not a style (Chromium's HasValidSymbols); ua: the predefined table's, whose internal systems it may
   name */
static int css_cs_read(css_cs *c, const char *t, size_t n, int ua) {
    size_t d = 0;
    int sym_given = 0, add_given = 0, sys_given = 0;
    while (d < n) {
        size_t e = d;
        while (e < n && t[e] != ';') {
            if (t[e] == '"' || t[e] == '\'') e = css_string_end(t, n, e);
            else if (t[e] == '(') e = css_block_end(t, n, e, '(', ')');
            if (e < n) e++;
        }
        size_t colon = d;
        while (colon < e && t[colon] != ':') colon++;
        size_t na = css_skip_ws(t, colon, d), nb = colon;
        while (nb > na && css_ws(t[nb - 1])) nb--;
        size_t va = colon < e ? colon + 1 : e, ve = e;
        while (ve > va && css_ws(t[ve - 1])) ve--;
        const char *nm = t + na;
        size_t nl = nb - na, i = va;
        if (colon >= e) { d = e + 1; continue; }
        if (css_eq_ci(nm, nl, "system")) {
            size_t a = css_skip_ws(t, ve, va), b = a;
            while (b < ve && css_namechar(t[b])) b++;
            const char *w = t + a;
            size_t wn = b - a, rest = css_skip_ws(t, ve, b);
            int sys = css_eq_ci(w, wn, "cyclic") ? CS_CYCLIC : css_eq_ci(w, wn, "numeric") ? CS_NUMERIC :
                      css_eq_ci(w, wn, "alphabetic") ? CS_ALPHABETIC : css_eq_ci(w, wn, "symbolic") ? CS_SYMBOLIC :
                      css_eq_ci(w, wn, "additive") ? CS_ADDITIVE : css_eq_ci(w, wn, "fixed") ? CS_FIXED :
                      css_eq_ci(w, wn, "extends") ? CS_EXTENDS : 0;
            if (!sys && ua) {
                static const char *const internal[11] = { "-internal-hebrew", "-internal-upper-armenian", "-internal-lower-armenian",
                    "-internal-simp-chinese-informal", "-internal-simp-chinese-formal", "-internal-trad-chinese-informal",
                    "-internal-trad-chinese-formal", "-internal-korean-hangul-formal", "-internal-korean-hanja-informal",
                    "-internal-korean-hanja-formal", "-internal-ethiopic-numeric" };
                for (int k = 0; k < 11 && !sys; k++) if (css_eq_ci(w, wn, internal[k])) sys = CS_HEBREW + k;
            }
            if (sys == CS_FIXED) {
                long v = 1;
                int inf;
                size_t p = rest;
                if (p < ve && (!css_cs_int(t, ve, &p, &v, &inf) || inf || css_skip_ws(t, ve, p) != ve)) sys = 0;
                else c->first = v;
            } else if (sys == CS_EXTENDS) {
                size_t b2 = rest;
                while (b2 < ve && css_namechar(t[b2])) b2++;
                if (b2 == rest || css_skip_ws(t, ve, b2) != ve || b2 - rest >= sizeof c->ext || css_eq_ci(t + rest, b2 - rest, "none")) sys = 0;
                else { memcpy(c->ext, t + rest, b2 - rest); c->ext[b2 - rest] = 0; }
            } else if (rest != ve) sys = 0;
            if (sys) { c->system = sys; sys_given = 1; }
        } else if (css_eq_ci(nm, nl, "symbols")) {
            int k = 0;
            uint16_t o, l;
            uint16_t so[CSS_CS_SYMS], sl[CSS_CS_SYMS];
            uint16_t bn0 = c->bn;
            int ok = 1;
            while (ok && css_skip_ws(t, ve, i) < ve) {
                if (k == CSS_CS_SYMS || !css_cs_symbol(c, t, ve, &i, &o, &l)) ok = 0;
                else { so[k] = o; sl[k] = l; k++; }
            }
            if (!ok || !k) c->bn = bn0;
            else {
                for (int q = 0; q < k; q++) { c->so[q] = so[q]; c->sl[q] = sl[q]; }
                c->nsym = k;
                sym_given = 1;
            }
        } else if (css_eq_ci(nm, nl, "additive-symbols")) {
            int k = 0, ok = 1;
            long last = -1;
            uint16_t so[CSS_CS_SYMS], sl[CSS_CS_SYMS];
            long wt[CSS_CS_SYMS];
            uint16_t bn0 = c->bn;
            size_t a = va;
            while (ok && a < ve) {
                size_t b = css_comma(t, ve, a), p = a;
                long w = -1;
                int inf, got_w = 0, got_s = 0;
                uint16_t o = 0, l = 0;
                for (int part = 0; part < 2 && ok; part++) {
                    size_t p0 = css_skip_ws(t, b, p);
                    if (p0 >= b) { ok = 0; break; }
                    if (!got_w && (css_is_digit(t[p0]) || t[p0] == '+' || t[p0] == '-') && css_cs_int(t, b, &p0, &w, &inf) && !inf) got_w = 1;
                    else if (!got_s && css_cs_symbol(c, t, b, &p0, &o, &l)) got_s = 1;
                    else ok = 0;
                    p = p0;
                }
                if (!ok || !got_w || !got_s || w < 0 || css_skip_ws(t, b, p) != b || k == CSS_CS_SYMS || (last >= 0 && w >= last)) { ok = 0; break; }
                so[k] = o; sl[k] = l; wt[k] = w; k++;
                last = w;
                a = b + 1;
            }
            if (!ok || !k) c->bn = bn0;
            else {
                for (int q = 0; q < k; q++) { c->so[q] = so[q]; c->sl[q] = sl[q]; c->weight[q] = wt[q]; }
                c->nsym = k;
                add_given = 1;
            }
        } else if (css_eq_ci(nm, nl, "negative")) {
            uint16_t o1, l1, o2, l2;
            uint16_t bn0 = c->bn;
            if (css_cs_symbol(c, t, ve, &i, &o1, &l1)) {
                int two = css_skip_ws(t, ve, i) < ve;
                if (two && (!css_cs_symbol(c, t, ve, &i, &o2, &l2) || css_skip_ws(t, ve, i) != ve)) c->bn = bn0;
                else { c->neg_o = o1; c->neg_l = l1; c->nsuf_o = two ? o2 : 0; c->nsuf_l = two ? l2 : 0; }
            }
        } else if (css_eq_ci(nm, nl, "prefix") || css_eq_ci(nm, nl, "suffix")) {
            uint16_t o, l;
            uint16_t bn0 = c->bn;
            if (css_cs_symbol(c, t, ve, &i, &o, &l) && css_skip_ws(t, ve, i) == ve) {
                if (css_lower(nm[0]) == 'p') { c->pre_o = o; c->pre_l = l; }
                else { c->suf_o = o; c->suf_l = l; }
            } else c->bn = bn0;
        } else if (css_eq_ci(nm, nl, "range")) {
            size_t a = css_skip_ws(t, ve, va);
            if (ve - a == 4 && css_eq_ci(t + a, 4, "auto")) { c->has_range = 0; c->nrange = 0; }
            else {
                long lo[CSS_CS_RANGES], hi[CSS_CS_RANGES];
                int k = 0, ok = 1;
                while (ok && a < ve) {
                    size_t b = css_comma(t, ve, a), p = a;
                    long x, y;
                    int i1, i2;
                    if (k == CSS_CS_RANGES || !css_cs_int(t, b, &p, &x, &i1) || !css_cs_int(t, b, &p, &y, &i2) || css_skip_ws(t, b, p) != b) { ok = 0; break; }
                    lo[k] = i1 ? -2147483647L - 1 : x;
                    hi[k] = i2 ? 2147483647L : y;
                    if (lo[k] > hi[k]) { ok = 0; break; }
                    k++;
                    a = b + 1;
                }
                if (ok && k) {
                    for (int q = 0; q < k; q++) { c->rlo[q] = lo[q]; c->rhi[q] = hi[q]; }
                    c->nrange = k;
                    c->has_range = 1;
                }
            }
        } else if (css_eq_ci(nm, nl, "pad")) {
            long w = -1;
            int inf, got_w = 0, got_s = 0;
            uint16_t o = 0, l = 0, bn0 = c->bn;
            size_t p = va;
            for (int part = 0; part < 2; part++) {
                size_t p0 = css_skip_ws(t, ve, p);
                if (p0 >= ve) break;
                if (!got_w && (css_is_digit(t[p0]) || t[p0] == '+') && css_cs_int(t, ve, &p0, &w, &inf) && !inf) got_w = 1;
                else if (!got_s && css_cs_symbol(c, t, ve, &p0, &o, &l)) got_s = 1;
                else break;
                p = p0;
            }
            if (got_w && got_s && w >= 0 && css_skip_ws(t, ve, p) == ve) { c->pad = w; c->pads_o = o; c->pads_l = l; }
            else c->bn = bn0;
        } else if (css_eq_ci(nm, nl, "fallback")) {
            size_t a = css_skip_ws(t, ve, va), b = a;
            while (b < ve && css_namechar(t[b])) b++;
            if (b > a && b == ve && b - a < sizeof c->fb && !css_eq_ci(t + a, b - a, "none")) { memcpy(c->fb, t + a, b - a); c->fb[b - a] = 0; }
        }
        d = e + 1;
    }
    (void)sys_given;
    /* the symbols the system needs (an extended one's are its own) */
    int sys = c->system;
    if (sys == CS_EXTENDS) return !sym_given && !add_given;
    if (sys == CS_CYCLIC || sys == CS_FIXED || sys == CS_SYMBOLIC) return sym_given && c->nsym >= 1;
    if (sys == CS_ALPHABETIC || sys == CS_NUMERIC) return sym_given && c->nsym >= 2;
    if (sys == CS_ADDITIVE) return add_given;
    return sys >= CS_HEBREW;
}

static void css_cs_init(css_cs *c) {
    memset(c, 0, sizeof *c);
    c->system = CS_SYMBOLIC;
    c->first = 1;
    c->neg_l = CSS_CS_UNSET;
    c->pre_l = CSS_CS_UNSET;
    c->suf_l = CSS_CS_UNSET;
    c->pads_l = CSS_CS_UNSET;
}

/* the predefined style named nm[0, nn), as an index of css_cs_ua's pairs, or -1 */
static int css_cs_ua_of(const char *nm, size_t nn) {
    for (size_t k = 0; k < CSS_CS_NUA; k++) if (css_eq_ci(nm, nn, css_cs_ua[2 * k])) return (int)k;
    return -1;
}
static int css_cs_symbol_code(const char *nm) {
    return strcmp(nm, "disc") == 0 ? 1 : strcmp(nm, "circle") == 0 ? 2 : strcmp(nm, "square") == 0 ? 3 :
           strcmp(nm, "disclosure-closed") == 0 ? 9 : strcmp(nm, "disclosure-open") == 0 ? 10 : 0;
}

/* the last @counter-style of the name nm[0, nn) in the sheets of the tree *tree (a shadow root, 0 the document), else of
   the tree its host is in, and so out to the document's: its record, *tree its tree; 0 when none is */
static uint32_t css_cs_rule(const css_style *s, const dom_document *d, uint32_t *tree, const char *nm, size_t nn) {
    for (uint32_t t = *tree;;) {
        for (uint32_t k = s->cstyle_len; k > 1; k--) {
            uint32_t q = k - 1;
            if (!s->cstyle[q].live || s->sheet[s->cstyle[q].sheet].tree.index != t) continue;
            amb_span sp = s->cstyle[q].name;
            if (sp.len == nn && memcmp(text_ptr(s, sp), nm, nn) == 0) { *tree = t; return q; }
        }
        uint32_t host = t ? dom_shadow_root_host(d, t) : 0;
        if (!host) return 0;
        t = dom_tree_root(d, host);
        if (!dom_is_shadow_root(d, t)) t = 0;
    }
}
/* the counter style named nm[0, nn) in the tree `tree` read into c, what it extends first: the page's last @counter-style
   of the name there or in the trees about it (css_cs_rule; names with case), else the predefined style of the name
   (without), its extends chain resolved, from its own tree (a cycle, or a name none defines, extends decimal). 0 when no
   style has the name */
static int css_cs_resolve(const css_style *s, const dom_document *d, uint32_t tree, const char *nm, size_t nn, css_cs *c, int depth) {
    if (depth > 16) return 0;
    uint32_t rec = css_cs_rule(s, d, &tree, nm, nn);
    int ua = rec ? -1 : css_cs_ua_of(nm, nn);
    if (!rec && ua < 0) return 0;
    /* the descriptors' text, and what they extend */
    vector<char> txt;
    if (rec) { amb_span sp = s->cstyle[rec].text; append_range(txt, text_ptr(s, sp), sp.len); }
    else append_range(txt, css_cs_ua[2 * ua + 1], strlen(css_cs_ua[2 * ua + 1]));
    css_cs_init(c);
    if (!css_cs_read(c, data(txt), len(txt), !rec)) return 0;
    c->tree = tree;
    if (!rec) c->symbol = css_cs_symbol_code(css_cs_ua[2 * ua]);
    if (c->system != CS_EXTENDS) return 1;
    /* extends: the other style's descriptors, its own given over them */
    char ext[64];
    snprintf(ext, sizeof ext, "%s", c->ext);
    if (!css_cs_resolve(s, d, tree, ext, strlen(ext), c, depth + 1) && !css_cs_resolve(s, d, 0, "decimal", 7, c, depth + 1)) return 0;
    if (c->system == CS_EXTENDS) return 0;
    int sys = c->system, symbol = c->symbol;
    long first = c->first;
    css_cs_read(c, data(txt), len(txt), !rec);
    c->system = sys;
    c->first = first;
    c->tree = tree;
    if (rec) c->symbol = symbol;
    return 1;
}

/* the count of a text's characters, its combining marks left out (the pad's grapheme clusters, near enough) */
static size_t css_cs_clusters(const char *t, size_t n) {
    size_t k = 0;
    for (size_t i = 0; i < n;) {
        unsigned char b = (unsigned char)t[i];
        uint32_t cp = b;
        size_t l = b < 0x80 ? 1 : b < 0xE0 ? 2 : b < 0xF0 ? 3 : 4;
        if (l > 1 && i + l <= n) {
            cp = b & (0xFF >> (l + 1));
            for (size_t q = 1; q < l; q++) cp = cp << 6 | ((unsigned char)t[i + q] & 0x3F);
        }
        if (!((cp >= 0x300 && cp <= 0x36F) || (cp >= 0x1AB0 && cp <= 0x1AFF) || (cp >= 0x20D0 && cp <= 0x20FF) || (cp >= 0xFE20 && cp <= 0xFE2F))) k++;
        i += l;
    }
    return k;
}


/* Chromium's CJK longhand algorithm (CJKIdeoGraphicAlgorithm): a number's groups of four digits, each digit with its
   marker, zeros as each language drops or keeps them. table: the language (1 Chinese, 2 Korean, 3 Japanese), the
   three group markers (two code points each), the three digit markers, the ten digits */
static void css_cs_cjk(unsigned long number, const uint32_t *table, int informal, vector<char> *out) {
    enum { LANG = 0, SECOND_GROUP = 1, THIRD_GROUP = 3, FOURTH_GROUP = 5, SECOND_DIGIT = 7, THIRD_DIGIT = 8, FOURTH_DIGIT = 9, DIGIT0 = 10 };
    if (number == 0) { css_put_cp(out, table[DIGIT0]); return; }
    int buffer[36];
    for (int k = 0; k < 36; k++) buffer[k] = 0;
    int chinese = table[LANG] == 1, korean = table[LANG] == 2;
    for (int i = 0; i < 4; i++) {
        unsigned long group_value = number % 10000;
        number /= 10000;
        int g = (3 - i) * 9;
        if (group_value && i) {
            buffer[g + 8] = SECOND_GROUP + i;
            buffer[g + 7] = SECOND_GROUP - 1 + i;
        }
        unsigned long digit = group_value % 10;
        int trailing_zero = chinese && !digit;
        if (digit) {
            int drop_one = korean && informal && digit == 1 && i > 0;
            if (!drop_one) buffer[g + 6] = DIGIT0 + (int)(group_value % 10);
        }
        if (number != 0 || group_value > 9) {
            digit = (group_value / 10) % 10;
            int drop_one = korean && informal && digit == 1;
            if ((digit && !drop_one) || (!digit && !trailing_zero)) buffer[g + 4] = DIGIT0 + (int)digit;
            trailing_zero &= !digit;
            if (digit) buffer[g + 5] = SECOND_DIGIT;
        }
        if (number != 0 || group_value > 99) {
            digit = (group_value / 100) % 10;
            int drop_one = korean && informal && digit == 1;
            if ((digit && !drop_one) || (!digit && !trailing_zero)) buffer[g + 2] = DIGIT0 + (int)digit;
            trailing_zero &= !digit;
            if (digit) buffer[g + 3] = THIRD_DIGIT;
        }
        if (number != 0 || group_value > 999) {
            digit = group_value / 1000;
            int drop_one = korean && informal && digit == 1;
            if ((digit && !drop_one) || (!digit && !trailing_zero)) buffer[g + 0] = DIGIT0 + (int)digit;
            if (digit) buffer[g + 1] = FOURTH_DIGIT;
        }
        if (trailing_zero && i > 0) {
            buffer[g + 6] = buffer[g + 7];
            buffer[g + 7] = buffer[g + 8];
            buffer[g + 8] = DIGIT0;
        }
        if (chinese && informal && group_value < 20) buffer[g + 4] = 0;
        if (number == 0) break;
    }
    uint32_t chars[48];
    int length = 0, last = 0;
    for (int k = 0; k < 36; k++) {
        int a = buffer[k];
        if (!a) continue;
        if (a != DIGIT0 || (chinese && last != DIGIT0)) {
            uint32_t ch = table[a];
            if (ch) {
                chars[length++] = ch;
                if (korean && (a == SECOND_GROUP || a == THIRD_GROUP || a == FOURTH_GROUP)) chars[length++] = ' ';
            }
        }
        last = a;
    }
    if (length > 0 && ((chinese && last == DIGIT0) || chars[length - 1] == ' ')) length--;
    for (int k = 0; k < length; k++) css_put_cp(out, chars[k]);
}

/* Chromium's Hebrew numbers under 1000 (HebrewAlgorithmUnder1000) */
static void css_cs_hebrew999(unsigned long number, vector<char> *out) {
    static const uint32_t tens[9] = { 1497, 1499, 1500, 1502, 1504, 1505, 1506, 1508, 1510 };
    for (unsigned long k = number / 400; k > 0; k--) css_put_cp(out, 1514);
    number %= 400;
    if (number / 100) css_put_cp(out, (uint32_t)(1511 + number / 100 - 1));
    number %= 100;
    if (number == 15 || number == 16) { css_put_cp(out, 1496); css_put_cp(out, (uint32_t)(1487 + number - 9)); return; }
    if (number / 10) css_put_cp(out, tens[number / 10 - 1]);
    if (number % 10) css_put_cp(out, (uint32_t)(1487 + number % 10));
}
/* Chromium's Armenian numbers under 10000 (ArmenianAlgorithmUnder10000), a circumflex after each letter of a ten
   thousands' group */
static void css_cs_armenian9999(unsigned long number, int upper, int circumflex, vector<char> *out) {
    uint32_t lo = upper ? 0 : 0x30;
    unsigned long th = number / 1000, hu = number / 100 % 10, te = number / 10 % 10, on = number % 10;
    if (th) { css_put_cp(out, th == 7 ? 0x552 + lo : 0x54C - 1 + lo + (uint32_t)th); if (circumflex) css_put_cp(out, 0x302); }
    if (hu) { css_put_cp(out, 0x543 - 1 + lo + (uint32_t)hu); if (circumflex) css_put_cp(out, 0x302); }
    if (te) { css_put_cp(out, 0x53A - 1 + lo + (uint32_t)te); if (circumflex) css_put_cp(out, 0x302); }
    if (on) { css_put_cp(out, 0x531 - 1 + lo + (uint32_t)on); if (circumflex) css_put_cp(out, 0x302); }
}
/* Chromium's Ethiopic numbers (EthiopicNumericAlgorithm) */
static void css_cs_ethiopic(unsigned long value, vector<char> *out) {
    if (value < 10) { css_put_cp(out, 0x1369 + (uint32_t)value - 1); return; }
    uint32_t r[64];
    int n = 0, odd = 0;
    while (value && n < 60) {
        unsigned long g = value % 100;
        value /= 100;
        if (!odd) r[n++] = 0x137C;
        else if (g) r[n++] = 0x137B;
        int most = !value, remove = !g || (g == 1 && most) || (g == 1 && odd);
        if (!remove) {
            if (g % 10) r[n++] = 0x1369 + (uint32_t)(g % 10) - 1;
            if (g / 10) r[n++] = 0x1372 + (uint32_t)(g / 10) - 1;
        }
        odd = !odd;
    }
    /* reversed, the extra mark of the lowest group gone */
    for (int k = n - 1; k >= 1; k--) css_put_cp(out, r[k]);
}

static const uint32_t css_cs_cjk_tables[7][21] = {
    { 1, 0x4E07, 0, 0x4EBF, 0, 0x4E07, 0x4EBF, 0x5341, 0x767E, 0x5343, 0x96F6, 0x4E00, 0x4E8C, 0x4E09, 0x56DB, 0x4E94, 0x516D, 0x4E03, 0x516B, 0x4E5D, 0 },
    { 1, 0x4E07, 0, 0x4EBF, 0, 0x4E07, 0x4EBF, 0x62FE, 0x4F70, 0x4EDF, 0x96F6, 0x58F9, 0x8D30, 0x53C1, 0x8086, 0x4F0D, 0x9646, 0x67D2, 0x634C, 0x7396, 0 },
    { 1, 0x842C, 0, 0x5104, 0, 0x5146, 0, 0x5341, 0x767E, 0x5343, 0x96F6, 0x4E00, 0x4E8C, 0x4E09, 0x56DB, 0x4E94, 0x516D, 0x4E03, 0x516B, 0x4E5D, 0 },
    { 1, 0x842C, 0, 0x5104, 0, 0x5146, 0, 0x62FE, 0x4F70, 0x4EDF, 0x96F6, 0x58F9, 0x8CB3, 0x53C3, 0x8086, 0x4F0D, 0x9678, 0x67D2, 0x634C, 0x7396, 0 },
    { 2, 0xB9CC, 0, 0xC5B5, 0, 0xC870, 0, 0xC2ED, 0xBC31, 0xCC9C, 0xC601, 0xC77C, 0xC774, 0xC0BC, 0xC0AC, 0xC624, 0xC721, 0xCE60, 0xD314, 0xAD6C, 0 },
    { 2, 0x842C, 0, 0x5104, 0, 0x5146, 0, 0x5341, 0x767E, 0x5343, 0x96F6, 0x4E00, 0x4E8C, 0x4E09, 0x56DB, 0x4E94, 0x516D, 0x4E03, 0x516B, 0x4E5D, 0 },
    { 2, 0x842C, 0, 0x5104, 0, 0x5146, 0, 0x62FE, 0x767E, 0x4EDF, 0x96F6, 0x58F9, 0x8CB3, 0x53C3, 0x56DB, 0x4E94, 0x516D, 0x4E03, 0x516B, 0x4E5D, 0 },
};

/* the value's range holds it: the style's, or its system's (auto) */
static int css_cs_in_range(const css_cs *c, long v) {
    if (c->has_range) {
        for (int k = 0; k < c->nrange; k++) if (v >= c->rlo[k] && v <= c->rhi[k]) return 1;
        return 0;
    }
    int s = c->system;
    if (s == CS_SYMBOLIC || s == CS_ALPHABETIC || s == CS_ETHIOPIC) return v >= 1;
    if (s == CS_ADDITIVE) return v >= 0;
    if (s == CS_HEBREW) return v >= 0 && v <= 999999;
    if (s == CS_UARMENIAN || s == CS_LARMENIAN) return v >= 1 && v <= 99999999;
    return 1;
}
static void css_cs_sym(const css_cs *c, int k, vector<char> *out) { if (k >= 0 && k < c->nsym) append_range(out, c->buf + c->so[k], c->sl[k]); }

/* the value's representation by the style's own algorithm (its range held, its negative sign and pad about it) into
   out: 0 when it gives none, and the fallback's is to be used */
static int css_cs_repr(const css_cs *c, long v, vector<char> *out) {
    if (c->pad > 120 || !css_cs_in_range(c, v)) return 0;
    unsigned long a = v < 0 ? (unsigned long)(-(v + 1)) + 1 : (unsigned long)v;
    vector<char> r;
    int s = c->system, ok = 1;
    if (s == CS_CYCLIC) {
        long k = c->nsym ? v % c->nsym - 1 : 0;
        if (k < 0) k += c->nsym;
        css_cs_sym(c, (int)k, &r);
    } else if (s == CS_FIXED) {
        if (v < c->first || v - c->first >= c->nsym) ok = 0;
        else css_cs_sym(c, (int)(v - c->first), &r);
    } else if (s == CS_NUMERIC) {
        int dig[64], n = 0;
        unsigned long x = a;
        if (!x) dig[n++] = 0;
        while (x && n < 64) { dig[n++] = (int)(x % (unsigned long)c->nsym); x /= (unsigned long)c->nsym; }
        for (int k = n - 1; k >= 0; k--) css_cs_sym(c, dig[k], &r);
    } else if (s == CS_ALPHABETIC) {
        int dig[64], n = 0;
        unsigned long x = a;
        if (!x) ok = 0;
        while (x && n < 64) { x--; dig[n++] = (int)(x % (unsigned long)c->nsym); x /= (unsigned long)c->nsym; }
        for (int k = n - 1; k >= 0 && ok; k--) css_cs_sym(c, dig[k], &r);
    } else if (s == CS_SYMBOLIC) {
        if (!a) ok = 0;
        else {
            unsigned long reps = (a + (unsigned long)c->nsym - 1) / (unsigned long)c->nsym;
            if (reps > 120) ok = 0;
            for (unsigned long q = 0; q < reps && ok; q++) css_cs_sym(c, (int)((a - 1) % (unsigned long)c->nsym), &r);
        }
    } else if (s == CS_ADDITIVE) {
        if (!a) {
            if (c->nsym && c->weight[c->nsym - 1] == 0) css_cs_sym(c, c->nsym - 1, &r);
            else ok = 0;
        } else {
            unsigned long x = a, count = 0;
            for (int k = 0; k < c->nsym && x && c->weight[k]; k++) {
                unsigned long reps = x / (unsigned long)c->weight[k];
                if (count + reps > 120) { ok = 0; break; }
                for (unsigned long q = 0; q < reps; q++) css_cs_sym(c, k, &r);
                count += reps;
                x %= (unsigned long)c->weight[k];
            }
            if (x) ok = 0;
        }
    } else if (s == CS_HEBREW) {
        if (a > 999999) ok = 0;
        else if (a == 0) { css_put_cp(&r, 0x5D0); css_put_cp(&r, 0x5E4); css_put_cp(&r, 0x5E1); }
        else if (a <= 999) css_cs_hebrew999(a, &r);
        else { css_cs_hebrew999(a / 1000, &r); css_put_cp(&r, 0x5F3); css_cs_hebrew999(a % 1000, &r); }
    } else if (s == CS_UARMENIAN || s == CS_LARMENIAN) {
        if (!a || a > 99999999) ok = 0;
        else { css_cs_armenian9999(a / 10000, s == CS_UARMENIAN, 1, &r); css_cs_armenian9999(a % 10000, s == CS_UARMENIAN, 0, &r); }
    } else if (s >= CS_SCH_INF && s <= CS_KO_HANJA_FORM) {
        int ti = s - CS_SCH_INF;
        int informal = s == CS_SCH_INF || s == CS_TCH_INF || s == CS_KO_HANJA_INF;
        css_cs_cjk(a, css_cs_cjk_tables[ti], informal, &r);
    } else if (s == CS_ETHIOPIC) {
        if (!a) ok = 0;
        else css_cs_ethiopic(a, &r);
    } else ok = 0;
    if (!ok || !len(r)) return 0;
    /* the negative sign (a system that takes one), and the pad */
    int neg = v < 0 && s != CS_CYCLIC && s != CS_FIXED;
    const char *np = c->neg_l == CSS_CS_UNSET ? "-" : c->buf + c->neg_o;
    size_t nl = c->neg_l == CSS_CS_UNSET ? 1 : c->neg_l;
    const char *ns = c->neg_l == CSS_CS_UNSET ? "" : c->buf + c->nsuf_o;
    size_t nsl = c->neg_l == CSS_CS_UNSET ? 0 : c->nsuf_l;
    size_t have = css_cs_clusters(data(r), len(r)) + (neg ? css_cs_clusters(np, nl) + css_cs_clusters(ns, nsl) : 0);
    if (neg) append_range(out, np, nl);
    if (c->pads_l != CSS_CS_UNSET && (size_t)c->pad > have)
        for (size_t q = have; q < (size_t)c->pad; q++) append_range(out, c->buf + c->pads_o, c->pads_l);
    append_range(out, data(r), len(r));
    if (neg) append_range(out, ns, nsl);
    return 1;
}

/* a cache of the styles read, by the store, its revision and the name: a list of markers asks one style many times */
enum { CSS_CS_CACHE = 8 };
static css_cs css_cs_kept[CSS_CS_CACHE];
static uintptr_t css_cs_kstore[CSS_CS_CACHE];
static uint32_t css_cs_krev[CSS_CS_CACHE], css_cs_kread[CSS_CS_CACHE], css_cs_ktree[CSS_CS_CACHE];
static char css_cs_kname[CSS_CS_CACHE][64];
static int css_cs_kok[CSS_CS_CACHE], css_cs_knext;

/* the style named nm, in the tree `tree`, read into the cache: its slot, or -1 when no style has the name */
static int css_cs_get(const css_style *s, const dom_document *d, uint32_t tree, const char *nm, size_t nn) {
    if (nn >= 64) return -1;
    uintptr_t id = (uintptr_t)(const void *)s;
    for (int k = 0; k < CSS_CS_CACHE; k++)
        if (css_cs_kstore[k] == id && css_cs_krev[k] == s->revision && css_cs_kread[k] == css_sheets_read && css_cs_ktree[k] == tree &&
            strlen(css_cs_kname[k]) == nn && memcmp(css_cs_kname[k], nm, nn) == 0)
            return css_cs_kok[k] ? k : -1;
    int k = css_cs_knext;
    css_cs_knext = (css_cs_knext + 1) % CSS_CS_CACHE;
    css_cs_kstore[k] = id;
    css_cs_krev[k] = s->revision;
    css_cs_kread[k] = css_sheets_read;
    css_cs_ktree[k] = tree;
    memcpy(css_cs_kname[k], nm, nn);
    css_cs_kname[k][nn] = 0;
    css_cs_kok[k] = css_cs_resolve(s, d, tree, nm, nn, &css_cs_kept[k], 0);
    return css_cs_kok[k] ? k : -1;
}

int css_counter_text(const css_style *s, const dom_document *d, uint32_t tree, const char *name, size_t nn, long v, int marker, vector<char> *out) {
    if (css_eq_ci(name, nn, "none")) return 0;
    if (v > 2147483647L) v = 2147483647L;
    if (v < -2147483647L - 1) v = -2147483647L - 1;
    if (css_eq_ci(name, nn, "decimal")) {
        /* decimal, which no sheet may define: its digits, a marker's ". " after them */
        char num[24];
        int k = snprintf(num, sizeof num, marker ? "%ld. " : "%ld", v);
        if (k > 0) append_range(out, num, (size_t)k);
        return 0;
    }
    int k = css_cs_get(s, d, tree, name, nn);
    if (k < 0) k = css_cs_get(s, d, 0, "decimal", 7);
    if (k < 0) return 0;
    /* the representation: the style's, else its fallback's (decimal's past a second fallback) */
    vector<char> r;
    int done = css_cs_repr(&css_cs_kept[k], v, &r);
    if (!done && css_cs_kept[k].fb[0]) {
        char fb[64];
        snprintf(fb, sizeof fb, "%s", css_cs_kept[k].fb);
        int f = css_cs_get(s, d, css_cs_kept[k].tree, fb, strlen(fb));
        if (f >= 0) done = css_cs_repr(&css_cs_kept[f], v, &r);
        k = css_cs_get(s, d, tree, name, nn);
        if (k < 0) k = css_cs_get(s, d, 0, "decimal", 7);
        if (k < 0) return 0;
    }
    if (!done) {
        int dk = css_cs_get(s, d, 0, "decimal", 7);
        if (dk >= 0) css_cs_repr(&css_cs_kept[dk], v, &r);
        k = css_cs_get(s, d, tree, name, nn);
        if (k < 0) k = css_cs_get(s, d, 0, "decimal", 7);
        if (k < 0) return 0;
    }
    const css_cs *c = &css_cs_kept[k];
    if (marker) {
        if (c->pre_l != CSS_CS_UNSET) append_range(out, c->buf + c->pre_o, c->pre_l);
        append_range(out, data(r), len(r));
        if (c->suf_l != CSS_CS_UNSET) append_range(out, c->buf + c->suf_o, c->suf_l);
        else append_range(out, ". ", 2);
    } else append_range(out, data(r), len(r));
    return c->symbol;
}

/* an @counter-style rule (CSS Counter Styles 3, 3): its name (an identifier, none of none, decimal, disc, square,
   circle, disclosure-open, disclosure-closed or a CSS-wide keyword) and its descriptors, kept when they make a style */
static int css_counter_style_rule(css_style *s, const css_pctx *cx, const char *pre, size_t pn, const char *blk, size_t bn) {
    size_t a = css_skip_ws(pre, pn, 0), b = pn;
    while (b > a && css_ws(pre[b - 1])) b--;
    const char *nm = pre + a;
    size_t nl = b - a;
    static const char *const bad[13] = { "none", "decimal", "disc", "square", "circle", "disclosure-open", "disclosure-closed", "initial",
                                         "inherit", "unset", "revert", "revert-layer", "default" };
    if (!nl || nl >= 64 || !css_is_ident(nm, nl)) return 0;
    for (int k = 0; k < 13; k++) if (css_eq_ci(nm, nl, bad[k])) return 0;
    css_cs c;
    css_cs_init(&c);
    if (!css_cs_read(&c, blk, bn, 0)) return 1;
    /* its descriptors as written, each `name: value;', white space one space */
    vector<char> t, sys;
    size_t d = 0;
    while (d < bn) {
        size_t e = d;
        while (e < bn && blk[e] != ';') {
            if (blk[e] == '"' || blk[e] == '\'') e = css_string_end(blk, bn, e);
            if (e < bn) e++;
        }
        size_t x = css_skip_ws(blk, e, d), y = e;
        while (y > x && css_ws(blk[y - 1])) y--;
        if (y > x) {
            if (len(t)) push(t, ' ');
            for (size_t q = x; q < y; q++) {
                if (blk[q] == '"' || blk[q] == '\'') {
                    size_t qe = css_string_end(blk, y, q);
                    size_t stop = qe < y ? qe + 1 : y;
                    append_range(t, blk + q, stop - q);
                    q = stop - 1;
                    continue;
                }
                if (css_ws(blk[q])) { if (back(t) != ' ') push(t, ' '); }
                else push(t, blk[q]);
            }
            push(t, ';');
            size_t colon = x;
            while (colon < y && blk[colon] != ':') colon++;
            size_t ne = colon;
            while (ne > x && css_ws(blk[ne - 1])) ne--;
            if (colon < y && css_eq_ci(blk + x, ne - x, "system")) {
                clear(sys);
                size_t va = css_skip_ws(blk, y, colon + 1);
                append_range(sys, blk + va, y - va);
            }
        }
        d = e + 1;
    }
    if (!len(sys)) append_range(sys, "symbolic", 8);
    css_cstyle_h h = cstyle_new(s);
    amb_span ns = text_add(s, nm, nl), ss = text_add(s, data(sys), len(sys)), ts = text_add(s, data(t), len(t));
    s->cstyle[h.index].name = ns;
    s->cstyle[h.index].system = ss;
    s->cstyle[h.index].text = ts;
    s->cstyle[h.index].sheet = cx->sheet;
    return 1;
}

/* an at-rule's statement, its prelude t: @import and @namespace, each where it may stand (CSS_AT_*); @layer's names, all of
   them ones, not in a style rule. The @namespace is read past, but that it lets the sheet's selectors have prefixes */
static void css_at_statement(css_style *s, net_loader *net, css_pctx *cx, const char *name, size_t nn, const char *t, size_t n) {
    if (css_eq_ci(name, nn, "import")) { if (!cx->level && cx->at <= CSS_AT_IMPORTS) css_import(s, net, cx, t, n); }
    else if (css_eq_ci(name, nn, "namespace")) { if (!cx->level && cx->at <= CSS_AT_NAMESPACES) { cx->at = CSS_AT_NAMESPACES; cx->prefixes = 1; } }
    else if (css_eq_ci(name, nn, "layer") && cx->where != CSS_NEST_RULE) {
        for (size_t a = 0, b; a <= n; a = b + 1) {
            b = css_comma(t, n, a);
            if (!css_layer_ok(t + a, b - a)) return;
        }
        for (size_t a = 0, b; a < n; a = b + 1) {
            b = css_comma(t, n, a);
            css_layer_path(s, cx->layer, t + a, b - a);
        }
        if (!cx->level && cx->at == CSS_AT_IMPORTS) cx->at = CSS_AT_NAMESPACES;
    }
}
/* a grouping at-rule and its block, its prelude pre, its rules (and in a style rule its declarations) read where it stands:
   @media whose query holds, @supports whose condition does, @layer name { } (or anonymous) in that layer, @scope below its
   roots, @container each knowing its query; of @starting-style, whose style rules hold at no time a page is at rest, the
   at-rules alone, which give their names as elsewhere (measured). 0 when it is no such rule, -1 when it is one by its name
   but not by its prelude. One may be in another a thousand deep: its stack frame is kept small (what takes room is
   css_at_rule's) */
static int css_at_group(css_style *s, net_loader *net, css_pctx *cx, const char *name, size_t nn, const char *pre, size_t pn, const char *blk, size_t bn) {
    if (css_eq_ci(name, nn, "media")) { if (css_media_matches(pre, pn)) css_group(s, net, cx, blk, bn); }
    else if (css_eq_ci(name, nn, "supports")) { if (css_supports(pre, pn, 0)) css_group(s, net, cx, blk, bn); }
    else if (css_eq_ci(name, nn, "layer")) {
        uint32_t outer = cx->layer;
        size_t a = css_skip_ws(pre, pn, 0);
        if (a < pn && !css_layer_ok(pre + a, pn - a)) return -1;
        cx->layer = a < pn ? css_layer_path(s, outer, pre + a, pn - a) : css_layer_anon(s, outer);
        css_group(s, net, cx, blk, bn);
        cx->layer = outer;
    }
    else if (css_eq_ci(name, nn, "scope")) return css_scope_rule(s, net, cx, pre, pn, blk, bn);
    else if (css_eq_ci(name, nn, "container")) return css_container_rule(s, net, cx, pre, pn, blk, bn);
    else if (css_eq_ci(name, nn, "starting-style")) {
        int outer = cx->idle;
        if (css_skip_ws(pre, pn, 0) < pn) return -1;
        cx->idle = 1;
        css_group(s, net, cx, blk, bn);
        cx->idle = outer;
    }
    else return 0;
    return 1;
}
/* an at-rule and its block that is no grouping rule's, outside style rules: @font-face's face is fetched, @keyframes'
   keyframes are rules of their own, @property registers its custom property (neither a shadow tree's face nor its property
   is one: Chromium takes the document's alone), @counter-style's style is kept; @page and the others Chromium has are not
   read. 0 when it is no rule: one with a name that is none, or an at-rule Chromium has not */
static int css_at_rule(css_style *s, net_loader *net, css_pctx *cx, const char *name, size_t nn, const char *pre, size_t pn, const char *blk, size_t bn) {
    static const char *const unread[] = { "page", "font-feature-values", "font-palette-values", "position-try", "view-transition", "function" };
    int there = css_read_tree.index != 0;
    if (css_eq_ci(name, nn, "keyframes") || css_eq_ci(name, nn, "-webkit-keyframes")) return css_keyframes_rule(s, cx, pre, pn, blk, bn);
    if (css_eq_ci(name, nn, "counter-style")) return css_counter_style_rule(s, cx, pre, pn, blk, bn);
    if (css_eq_ci(name, nn, "property")) return there ? 1 : css_property_rule(s, cx, pre, pn, blk, bn);
    if (css_eq_ci(name, nn, "font-face")) {
        if (css_skip_ws(pre, pn, 0) < pn) return 0;
        if (!there) css_font_face(s, net, cx, blk, bn);
        return 1;
    }
    for (size_t k = 0; k < sizeof unread / sizeof unread[0]; k++) if (css_eq_ci(name, nn, unread[k])) return 1;
    return 0;
}

/* a list of rules, their text's comments gone: a sheet's, or a grouping rule's outside a style rule */
static void css_rules(css_style *s, net_loader *net, css_pctx *cx, const char *t, size_t n) {
    size_t i = 0;
    while (i < n) {
        i = css_skip_ws(t, n, i);
        if (i >= n) break;
        if (n - i >= 4 && memcmp(t + i, "<!--", 4) == 0) { i += 4; continue; }
        if (n - i >= 3 && memcmp(t + i, "-->", 3) == 0) { i += 3; continue; }
        int at = t[i] == '@';
        size_t k = i;
        while (k < n && t[k] != '{' && !(at && t[k] == ';')) {
            if (t[k] == '"' || t[k] == '\'') k = css_string_end(t, n, k);
            else if (t[k] == '(') k = css_block_end(t, n, k, '(', ')');
            else if (t[k] == '[') k = css_block_end(t, n, k, '[', ']');
            else if (t[k] == '\\') k++;
            if (k < n) k++;
        }
        if (k > n) k = n;
        size_t j = i + 1;
        while (at && j < k && css_namechar(t[j])) j++;
        const char *name = t + i + 1;
        size_t nn = j - i - 1;
        if (k >= n || t[k] == ';') {
            size_t stop = k < n ? k : n;
            if (at) css_at_statement(s, net, cx, name, nn, t + j, stop - j);
            if (k >= n) break;
            i = k + 1;
            continue;
        }
        size_t end = css_block_end(t, n, k, '{', '}');
        size_t inner = end < n ? end - k - 1 : n - k - 1;
        int one = 0;                    /* it is a rule */
        if (at) {
            one = css_at_group(s, net, cx, name, nn, t + j, k - j, t + k + 1, inner);
            if (!one && !cx->nest1) one = css_at_rule(s, net, cx, name, nn, t + j, k - j, t + k + 1, inner);
        } else one = css_style_rule(s, net, cx, t + i, k - i, t + k + 1, inner);
        if (one > 0) cx->at = CSS_AT_RULES;
        i = end + 1;
    }
}

css_status css_parse_sheet(css_style *s, css_origin origin, const char *src, size_t src_len) {
    dom_node_h none = { 0, 0, 0 };
    css_sheet_read(s, 0, origin, src, src_len, 0, 0, 0, 0, 0, none, 0);
    return CSS_OK;
}

/* ---- matching (Selectors 4) ---- */

static int css_is_element(const dom_document *d, uint32_t x) { return x != 0 && d->node[x].kind == DOM_NODE_KIND_ELEMENT; }
/* the HTML element of that name (an SVG or MathML element of the name is none) */
static int css_is_named(const dom_document *d, uint32_t x, const char *name) {
    return css_is_element(d, x) && d->node[x].ns == DOM_NAMESPACE_HTML && names_is(d, d->node[x].name, name, strlen(name));
}
static int css_is_svg_named(const dom_document *d, uint32_t x, const char *name) {
    return css_is_element(d, x) && d->node[x].ns == DOM_NAMESPACE_SVG && names_is(d, d->node[x].name, name, strlen(name));
}
static uint32_t css_attr_of(const dom_document *d, uint32_t x, const char *name, size_t nn) {
    uint32_t a = names_find(d, name, nn);
    if (!a) return 0;
    for (uint32_t at = d->node[x].first_attr; at; at = d->attr[at].next) if (d->attr[at].name == a) return at;
    return 0;
}
static uint32_t css_prev_element(const dom_document *d, uint32_t x) {
    for (uint32_t p = d->node[x].prev_sibling; p; p = d->node[p].prev_sibling) if (d->node[p].kind == DOM_NODE_KIND_ELEMENT) return p;
    return 0;
}
static uint32_t css_next_element(const dom_document *d, uint32_t x) {
    for (uint32_t p = d->node[x].next_sibling; p; p = d->node[p].next_sibling) if (d->node[p].kind == DOM_NODE_KIND_ELEMENT) return p;
    return 0;
}
static uint32_t css_parent_element(const dom_document *d, uint32_t x) {
    uint32_t p = d->node[x].parent;
    return css_is_element(d, p) ? p : 0;
}
/* the sibling elements before x (or after it), of x's type only if of_type */
static int css_siblings(const dom_document *d, uint32_t x, int after, int of_type) {
    int k = 0;
    for (uint32_t y = after ? css_next_element(d, x) : css_prev_element(d, x); y; y = after ? css_next_element(d, y) : css_prev_element(d, y))
        if (!of_type || d->node[y].name == d->node[x].name) k++;
    return k;
}
/* the next node of the document in tree order, or 0 */
static uint32_t css_next_in_tree(const dom_document *d, uint32_t x) {
    if (d->node[x].first_child) return d->node[x].first_child;
    while (x != 1 && !d->node[x].next_sibling) x = d->node[x].parent;
    return x == 1 ? 0 : d->node[x].next_sibling;
}

/* the value v (vn bytes) holds the token w, which white space separates */
static int css_has_token(const char *v, size_t vn, const char *w, size_t wn, int ci) {
    size_t i = 0;
    if (wn == 0) return 0;
    while (i < vn) {
        while (i < vn && css_ws(v[i])) i++;
        size_t b = i;
        while (i < vn && !css_ws(v[i])) i++;
        if (i - b == wn && css_bytes_eq(v + b, w, wn, ci)) return 1;
    }
    return 0;
}

/* An+B (CSS Syntax 3, 6): odd, even, B, An, An+B */
static int css_anb(const char *s, size_t n, int *a, int *b) {
    size_t i = css_skip_ws(s, n, 0), e = n;
    while (e > i && css_ws(s[e - 1])) e--;
    if (css_eq_ci(s + i, e - i, "odd")) { *a = 2; *b = 1; return 1; }
    if (css_eq_ci(s + i, e - i, "even")) { *a = 2; *b = 0; return 1; }
    int sign = 1, num = 0, digits = 0;
    if (i < e && (s[i] == '+' || s[i] == '-')) { if (s[i] == '-') sign = -1; i++; }
    while (i < e && s[i] >= '0' && s[i] <= '9') { if (num < 100000000) num = num * 10 + (s[i] - '0'); digits++; i++; }
    if (i < e && css_lower(s[i]) == 'n') {
        *a = sign * (digits ? num : 1);
        *b = 0;
        i = css_skip_ws(s, e, i + 1);
        if (i < e) {
            int bs = s[i] == '-' ? -1 : 1, bn = 0, bd = 0;
            if (s[i] != '+' && s[i] != '-') return 0;
            i = css_skip_ws(s, e, i + 1);
            while (i < e && s[i] >= '0' && s[i] <= '9') { if (bn < 100000000) bn = bn * 10 + (s[i] - '0'); bd++; i++; }
            if (!bd) return 0;
            *b = bs * bn;
        }
    } else {
        if (!digits) return 0;
        *a = 0;
        *b = sign * num;
    }
    return i == e;
}
static int css_nth(const dom_document *d, uint32_t x, const char *s, size_t n, int from_end, int of_type) {
    int a, b;
    if (!css_anb(s, n, &a, &b)) return 0;
    int k = css_siblings(d, x, from_end, of_type) + 1 - b;
    if (a == 0) return k == 0;
    return k % a == 0 && k / a >= 0;
}

#define CSS_NO_SCOPE 0xffffffffu    /* a scope that no element is */
/* a combinator's way up and back in the rule's tree: an element's parent (the featureless host, above
   the shadow root's own elements), its previous sibling; none past the host */
static uint32_t css_up(const dom_document *d, uint32_t x, const css_mstate *ms) {
    if (ms->host && x == ms->host) return 0;
    uint32_t p = d->node[x].parent;
    if (css_is_element(d, p)) return p;
    return ms->tree && p == ms->tree ? ms->host : 0;
}
static uint32_t css_back(const dom_document *d, uint32_t x, const css_mstate *ms) {
    return ms->host && x == ms->host ? 0 : css_prev_element(d, x);
}

/* the document is in quirks mode (contracts/dom.pl: the document node's mode) */
static int css_doc_quirks(const dom_document *d) { return d->node_len > 1 && d->node[1].mode == DOM_DOCUMENT_MODE_QUIRKS; }
/* a compound of :hover and :active alone (and *), which in quirks mode holds of links alone
   (the Quirks Mode Standard 4.1): no type, id, class or attribute, no other pseudo-class */
static int css_bare_hover(const char *s, size_t n) {
    size_t i = 0;
    int any = 0;
    while (i < n) {
        if (s[i] == '*') { i++; continue; }
        if (s[i] != ':' || (i + 1 < n && s[i + 1] == ':')) return 0;
        size_t b = ++i;
        while (i < n && css_namechar(s[i])) i++;
        if (i < n && s[i] == '(') return 0;
        if (!css_eq_ci(s + b, i - b, "hover") && !css_eq_ci(s + b, i - b, "active")) return 0;
        any = 1;
    }
    return any;
}

static int css_complex_matches(const dom_document *d, uint32_t x, const css_mstate *ms, const char *s, size_t n, int depth, int *budget);

/* one of a selector list's complex selectors matches x (of a heavy match, as src/css/match.c keeps it) */
static int css_list_each(const dom_document *d, uint32_t x, const css_mstate *ms, const char *s, size_t n, int depth, int *budget);
static int css_list_matches(const dom_document *d, uint32_t x, const css_mstate *ms, const char *s, size_t n, int depth, int *budget) {
    return css_memo_on ? css_memo_list(d, x, ms, s, n, depth, budget) : css_list_each(d, x, ms, s, n, depth, budget);
}
static int css_list_each(const dom_document *d, uint32_t x, const css_mstate *ms, const char *s, size_t n, int depth, int *budget) {
    size_t a = 0;
    while (a < n) {
        size_t b = css_comma(s, n, a);
        if (css_complex_matches(d, x, ms, s + a, b - a, depth, budget)) return 1;
        a = b + 1;
    }
    return 0;
}

/* a script's selector list against the element x (querySelector, matches, closest:
   src/script/script.c), by the matcher the cascade uses: 1 when x matches. :scope and & are
   scope, when it is an element: the one the script asks from. Its comments are taken out of
   it as out of a style rule's */
int css_selector_matches(const dom_document *d, uint32_t x, uint32_t scope, const char *s, size_t n) {
    int budget = 100000;
    css_mstate from;
    vector<char> rule, bare;
    if (memchr(s, '/', n) && css_has_comment(s, n)) {
        append_range(rule, s, n);
        push(rule, '{');
        css_strip_comments(data(rule), len(rule), &bare);
        s = data(bare);
        n = len(bare) && back(bare) == '{' ? len(bare) - 1 : len(bare);
    }
    memset(&from, 0, sizeof from);
    if (scope && css_is_element(d, scope)) from.scope = scope;
    return css_list_matches(d, x, &from, s, n, 0, &budget) && budget >= 0;
}

static int css_form_control(const dom_document *d, uint32_t x) {
    return css_is_named(d, x, "button") || css_is_named(d, x, "input") || css_is_named(d, x, "select") ||
           css_is_named(d, x, "textarea") || css_is_named(d, x, "option") || css_is_named(d, x, "optgroup") || css_is_named(d, x, "fieldset");
}

/* x is disabled (HTML 4.10.18.5): a button, input, select, textarea or fieldset with the disabled attribute, or inside a
   fieldset with it and not in that fieldset's first legend; an optgroup with it; an option with it, or in an optgroup
   with it */
static int css_disabled(const dom_document *d, uint32_t x) {
    if (!css_form_control(d, x)) return 0;
    if (css_attr_of(d, x, "disabled", 8)) return 1;
    if (css_is_named(d, x, "option")) {
        uint32_t p = d->node[x].parent;
        return p && css_is_named(d, p, "optgroup") && css_attr_of(d, p, "disabled", 8);
    }
    if (css_is_named(d, x, "optgroup")) return 0;
    uint32_t child = x;
    for (uint32_t p = d->node[x].parent; p && p != 1; child = p, p = d->node[p].parent) {
        if (!css_is_named(d, p, "fieldset") || !css_attr_of(d, p, "disabled", 8)) continue;
        uint32_t legend = 0;
        for (uint32_t k = d->node[p].first_child; k && !legend; k = d->node[k].next_sibling)
            if (d->node[k].kind == DOM_NODE_KIND_ELEMENT && css_is_named(d, k, "legend")) legend = k;
        if (legend && child == legend) continue;
        return 1;
    }
    return 0;
}

/* a pseudo-class without arguments holds of x */
/* y is x or one of x's descendants */
static int css_within(const dom_document *d, uint32_t x, uint32_t y) {
    for (int k = 0; y && k < 4096; k++) {
        if (y == x) return 1;
        uint32_t up = dom_flat_parent(d, y);
        y = up ? up : d->node[y].parent;
    }
    return 0;
}

static int css_pseudo_holds(const dom_document *d, uint32_t x, const css_mstate *ms, const char *ps, size_t pn) {
    if (css_eq_ci(ps, pn, "first-child")) return css_siblings(d, x, 0, 0) == 0;
    if (css_eq_ci(ps, pn, "last-child")) return css_siblings(d, x, 1, 0) == 0;
    if (css_eq_ci(ps, pn, "only-child")) return css_siblings(d, x, 0, 0) == 0 && css_siblings(d, x, 1, 0) == 0;
    if (css_eq_ci(ps, pn, "first-of-type")) return css_siblings(d, x, 0, 1) == 0;
    if (css_eq_ci(ps, pn, "last-of-type")) return css_siblings(d, x, 1, 1) == 0;
    if (css_eq_ci(ps, pn, "only-of-type")) return css_siblings(d, x, 0, 1) == 0 && css_siblings(d, x, 1, 1) == 0;
    if (css_eq_ci(ps, pn, "root")) return d->node[x].parent == 1;
    if (css_eq_ci(ps, pn, "empty")) {
        for (uint32_t c = d->node[x].first_child; c; c = d->node[c].next_sibling)
            if (d->node[c].kind == DOM_NODE_KIND_ELEMENT || (d->node[c].kind == DOM_NODE_KIND_TEXT && d->node[c].data.len > 0)) return 0;
        return 1;
    }
    if (css_eq_ci(ps, pn, "link") || css_eq_ci(ps, pn, "any-link"))
        return (css_is_named(d, x, "a") || css_is_named(d, x, "area") || css_is_svg_named(d, x, "a")) && css_attr_of(d, x, "href", 4);
    if (css_eq_ci(ps, pn, "checked"))
        return (css_is_named(d, x, "input") && dom_checkedness(d, x, css_attr_of(d, x, "checked", 7) != 0)) ||
               (css_is_named(d, x, "option") && css_attr_of(d, x, "selected", 8));
    if (css_eq_ci(ps, pn, "disabled")) return css_disabled(d, x);
    if (css_eq_ci(ps, pn, "enabled")) return css_form_control(d, x) && !css_disabled(d, x);
    if (css_eq_ci(ps, pn, "scope")) return ms->scope ? x == ms->scope : d->node[x].parent == 1;
    /* the state the page is in: :hover and :active hold of the element and its ancestors,
       :focus-within of the focused one and its; :visited of none (no history is read). A
       page at rest: none of them holds */
    if (!ms->hover && !ms->active && !ms->focus && !ms->focus_visible && !ms->target) return 0;
    if (css_eq_ci(ps, pn, "hover")) return ms->hover && css_within(d, x, ms->hover);
    if (css_eq_ci(ps, pn, "active")) return ms->active && css_within(d, x, ms->active);
    if (css_eq_ci(ps, pn, "focus")) return ms->focus == x;
    if (css_eq_ci(ps, pn, "focus-visible")) return ms->focus_visible == x;
    if (css_eq_ci(ps, pn, "focus-within")) return ms->focus && css_within(d, x, ms->focus);
    if (css_eq_ci(ps, pn, "target")) return ms->target == x;
    return 0;   /* :visited and what else: no such state */
}

/* an attribute selector, [ to ] (e is the ]), holds of x */
static int css_attr_sel(const dom_document *d, uint32_t x, const char *s, size_t i, size_t e) {
    size_t a = css_skip_ws(s, e, i + 1), ae = a;
    while (ae < e && css_namechar(s[ae])) ae++;
    char an[64];
    size_t anl = ae - a;
    if (ae < e && s[ae] == '\\') {                                  /* a name with escapes: all of it read */
        ae = css_name_end(s, e, ae);
        anl = css_unescape(s + a, ae - a, an, sizeof an);
        if (anl >= sizeof an) return 0;
        for (size_t k = 0; k < anl; k++) an[k] = css_lower(an[k]);
    } else {
        if (anl == 0 || anl >= sizeof an) return 0;
        for (size_t k = 0; k < anl; k++) an[k] = css_lower(s[a + k]);
    }
    an[anl] = 0;
    uint32_t at = css_attr_of(d, x, an, anl);
    if (!at) return 0;
    size_t o = css_skip_ws(s, e, ae);
    if (o >= e) return 1;
    char op = s[o];
    if (op != '=') {
        if (o + 1 >= e || s[o + 1] != '=') return 0;
        o++;
    }
    o = css_skip_ws(s, e, o + 1);
    size_t vs, ve, after;
    if (o < e && (s[o] == '"' || s[o] == '\'')) {
        vs = o + 1;
        ve = css_memo_on ? css_memo_close(s, e, o) : css_string_end(s, e, o);
        after = ve < e ? ve + 1 : e;
    } else {
        vs = o;
        ve = css_name_end(s, e, o);
        after = ve;
    }
    after = css_skip_ws(s, e, after);
    /* the i flag; or, without the s flag, an attribute whose value HTML compares without case (HTML 4.2.6.3?) */
    int ci = after < e && css_lower(s[after]) == 'i';
    if (!ci && !(after < e && css_lower(s[after]) == 's') &&
        css_word_in(an, "accept accept-charset align alink axis bgcolor charset checked clear codetype color compact declare defer dir "
                        "direction disabled enctype face frame hreflang http-equiv lang language link media method multiple nohref "
                        "noresize noshade nowrap readonly rel rev rules scope scrolling selected shape target text type valign valuetype vlink")) ci = 1;
    amb_span v = d->attr[at].value;
    const char *vp = text_ptr(d, v);
    const char *w = s + vs;
    size_t wn = ve - vs;
    if (wn > v.len && !memchr(w, '\\', (size_t)v.len + 1)) return 0;       /* longer than the attribute's, by what is no escape */
    char un[512];
    if (wn && memchr(w, '\\', wn)) {
        wn = css_unescape(w, wn, un, sizeof un);
        if (wn >= sizeof un) return 0;
        w = un;
    }
    if (op == '=') return v.len == wn && css_bytes_eq(vp, w, wn, ci);
    if (op == '~') return css_has_token(vp, v.len, w, wn, ci);
    if (op == '|') return (v.len == wn && css_bytes_eq(vp, w, wn, ci)) || (v.len > wn && css_bytes_eq(vp, w, wn, ci) && vp[wn] == '-');
    if (op == '^') return wn > 0 && v.len >= wn && css_bytes_eq(vp, w, wn, ci);
    if (op == '$') return wn > 0 && v.len >= wn && css_bytes_eq(vp + v.len - wn, w, wn, ci);
    if (op == '*') {
        for (size_t k = 0; wn > 0 && k + wn <= v.len; k++) if (css_bytes_eq(vp + k, w, wn, ci)) return 1;
        return 0;
    }
    return 0;
}

/* :nth-child(An+B of S), :nth-last-child(An+B of S) (Selectors 4, 14.3.1): x is of the selector list s[of, n), and its
   place among its siblings that are is one of An+B's */
static int css_nth_among(const dom_document *d, uint32_t x, const css_mstate *ms, const char *s, size_t of, size_t n, int from_end, int depth, int *budget) {
    int a, b, k = 1;
    if (!css_anb(s, of - 2, &a, &b) || !css_list_matches(d, x, ms, s + of, n - of, depth, budget)) return 0;
    if (css_memo_on) k = css_memo_nth(d, x, ms, s + of, n - of, from_end, depth, budget);
    else for (uint32_t y = from_end ? css_next_element(d, x) : css_prev_element(d, x); y && *budget >= 0;
              y = from_end ? css_next_element(d, y) : css_prev_element(d, y))
        if (css_list_matches(d, y, ms, s + of, n - of, depth, budget)) k++;
    if (*budget < 0) return 0;
    k -= b;
    if (a == 0) return k == 0;
    return k % a == 0 && k / a >= 0;
}

/* a compound selector holds of the element x */
static int css_has(const dom_document *d, uint32_t x, const css_mstate *ms, const char *s, size_t n, int depth, int *budget);

/* :host(compound) and :host-context(compound) of the host x (CSS Scoping 1, 3.2): the compound matches x
   itself as its own tree sees it, or (:host-context) x or an ancestor of it in the flat tree, as Chromium
   walks them; to it no element is the :scope, nor the & that stands for it (measured) */
static int css_host_fn(const dom_document *d, uint32_t x, const css_mstate *ms, int context, const char *as, size_t an, int depth, int *budget) {
    css_mstate m2 = *ms;
    m2.tree = 0;
    m2.host = 0;
    m2.pe = 0;
    m2.scope = CSS_NO_SCOPE;
    for (uint32_t y = x; y && *budget >= 0; y = context ? dom_flat_element_parent(d, y) : 0)
        if (css_list_matches(d, y, &m2, as, an, depth, budget)) return 1;
    return 0;
}

/* past the * that begins a compound of more and says nothing in it; or 0. Before a :host pseudo-class it stays, and the
   compound is no host's (as Chromium's parser has it) */
static size_t css_star(const char *s, size_t n) {
    if (n < 2 || s[0] != '*') return 0;
    size_t e = 2;
    while (e < n && css_namechar(s[e])) e++;
    return s[1] == ':' && (css_eq_ci(s + 2, e - 2, "host") || css_eq_ci(s + 2, e - 2, "host-context")) ? 0 : 1;
}
/* what of a compound may be asked of a featureless host (CSS Scoping 1, 3.1; Selectors 4, 3.2.1): the :host pseudo-classes,
   :scope and &, :has(), and an :is(), :where() or :not() with an argument that is one compound of such (any other argument,
   one with a combinator among them, is as if it were not there). Any other simple selector, a * alone among them, and the
   compound matches no host */
static int css_host_allows(const char *s, size_t n, int depth);
static int css_host_allows_list(const char *s, size_t n, int depth) {
    for (size_t a = 0; a < n;) {
        size_t b = css_comma(s, n, a);
        css_part one[2];
        if (css_split(s + a, b - a, one, 2) == 1 && css_host_allows(s + a + one[0].start, one[0].len, depth)) return 1;
        a = b + 1;
    }
    return 0;
}
static int css_host_allows(const char *s, size_t n, int depth) {
    if (n == 0 || depth > CSS_MAX_NESTING) return 0;
    for (size_t i = css_star(s, n); i < n;) {
        if (s[i] == '&') { i++; continue; }
        if (s[i] != ':' || (i + 1 < n && s[i + 1] == ':')) return 0;
        size_t b = ++i;
        while (i < n && css_namechar(s[i])) i++;
        const char *ps = s + b;
        size_t pn = i - b;
        if (i < n && s[i] == '(') {
            size_t e = css_block_end(s, n, i, '(', ')');
            if (e >= n) return 0;
            if (css_eq_ci(ps, pn, "is") || css_eq_ci(ps, pn, "where") || css_eq_ci(ps, pn, "-webkit-any") || css_eq_ci(ps, pn, "not")) {
                if (!css_host_allows_list(s + i + 1, e - i - 1, depth + 1)) return 0;
            } else if (!css_eq_ci(ps, pn, "host") && !css_eq_ci(ps, pn, "host-context") && !css_eq_ci(ps, pn, "has")) return 0;
            i = e + 1;
        } else if (!css_eq_ci(ps, pn, "host") && !css_eq_ci(ps, pn, "scope")) return 0;
    }
    return 1;
}
/* a compound has a :host pseudo-class of its own (not in a function's argument) */
static int css_has_host(const char *s, size_t n) {
    for (size_t i = 0; i < n;) {
        if (s[i] == '(') { i = css_block_end(s, n, i, '(', ')'); if (i < n) i++; continue; }
        if (s[i] != ':') { i++; continue; }
        size_t b = ++i;
        while (i < n && css_namechar(s[i])) i++;
        if (css_eq_ci(s + b, i - b, "host") || css_eq_ci(s + b, i - b, "host-context")) return 1;
    }
    return 0;
}

static int css_featureless(const dom_document *d, uint32_t x, const css_mstate *ms, const char *s, size_t n, int argument, int depth, int *budget);
/* one of the selectors s[0, n), a function's argument, is a compound that is true of the featureless host x */
static int css_featureless_list(const dom_document *d, uint32_t x, const css_mstate *ms, const char *s, size_t n, int depth, int *budget) {
    for (size_t a = 0; a < n;) {
        size_t b = css_comma(s, n, a);
        css_part one[2];
        if (css_split(s + a, b - a, one, 2) == 1 && css_featureless(d, x, ms, s + a + one[0].start, one[0].len, 1, depth, budget)) return 1;
        a = b + 1;
    }
    return 0;
}
/* a compound against the featureless host of the rule's tree: each of its simple selectors one that may be asked of it, and
   true of it. :host, :host() and :host-context() as they say; :scope when it is the scoping root (an @scope without roots
   at the tree's top, or one of (:host)), an & so only where the compound is a function's whole argument; :has() of the
   tree's elements beside a :host pseudo-class, of the host's own tree's (its children, what comes after it) beside none; an
   :is() or a :where() when one of its arguments is, a :not() when none is and one may be asked (measured) */
static int css_featureless(const dom_document *d, uint32_t x, const css_mstate *ms, const char *s, size_t n, int argument, int depth, int *budget) {
    size_t i = css_star(s, n);
    if (n == 0 || depth > CSS_MAX_NESTING || --*budget < 0) return 0;
    while (i < n) {
        if (s[i] == '&' && argument && ms->scope == x) { i++; continue; }
        if (s[i] != ':' || (i + 1 < n && s[i + 1] == ':')) return 0;
        size_t b = ++i;
        while (i < n && css_namechar(s[i])) i++;
        const char *ps = s + b;
        size_t pn = i - b;
        if (i < n && s[i] == '(') {
            size_t e = css_block_end(s, n, i, '(', ')');
            if (e >= n) return 0;
            const char *as = s + i + 1;
            size_t an = e - i - 1;
            int hc = css_eq_ci(ps, pn, "host-context"), ok = 0;
            if (hc || css_eq_ci(ps, pn, "host")) ok = css_host_fn(d, x, ms, hc, as, an, depth + 1, budget);
            else if (css_eq_ci(ps, pn, "is") || css_eq_ci(ps, pn, "where") || css_eq_ci(ps, pn, "-webkit-any"))
                ok = css_featureless_list(d, x, ms, as, an, depth + 1, budget);
            else if (css_eq_ci(ps, pn, "not"))
                ok = css_host_allows_list(as, an, depth + 1) && !css_featureless_list(d, x, ms, as, an, depth + 1, budget) && *budget >= 0;
            else if (css_eq_ci(ps, pn, "has")) {
                css_mstate m2 = *ms;
                m2.light = !css_has_host(s, n);
                ok = css_has(d, x, &m2, as, an, depth + 1, budget);
            }
            if (!ok) return 0;
            i = e + 1;
            continue;
        }
        if (css_eq_ci(ps, pn, "scope") ? ms->scope != x : !css_eq_ci(ps, pn, "host")) return 0;
    }
    return 1;
}

static int css_compound(const dom_document *d, uint32_t x, const css_mstate *ms, const char *s, size_t n, int depth, int *budget) {
    size_t i = 0;
    if (depth > CSS_MAX_NESTING || --*budget < 0) return 0;
    if (ms->host && x == ms->host) return css_featureless(d, x, ms, s, n, 0, depth, budget);
    if (n == 0) return 1;                       /* nothing left of it but its pseudo-element: universal */
    while (i < n) {
        char c = s[i];
        if (c == '*') { i++; continue; }
        if (css_namechar(c) || c == '\\') {
            char lw[64];
            size_t k = 0;
            while (i < n && css_namechar(s[i])) { if (k == sizeof lw) return 0; lw[k++] = css_lower(s[i]); i++; }
            if (i < n && s[i] == '\\') {                      /* a name with escapes: all of it read */
                size_t b = i - k;
                i = css_name_end(s, n, i);
                k = css_unescape(s + b, i - b, lw, sizeof lw);
                if (k == sizeof lw) return 0;
                for (size_t q = 0; q < k; q++) lw[q] = css_lower(lw[q]);
            }
            /* in an HTML document a type selector names an element of any namespace, its
               case aside, as Chromium matches it: an SVG element keeps its mixed case */
            if (!names_is(d, d->node[x].name, lw, k) &&
                (d->node[x].ns == DOM_NAMESPACE_HTML || names_len(d, d->node[x].name) != k ||
                 !css_bytes_eq(names_ptr(d, d->node[x].name), lw, k, 1))) return 0;
            continue;
        }
        if (c == '#' || c == '.') {
            size_t b = ++i;
            while (i < n && css_namechar(s[i]) && i - b < CSS_NAME_LONG) i++;
            int whole = i - b < CSS_NAME_LONG && !(i < n && s[i] == '\\');
            if (!whole) i = css_memo_on ? css_memo_close(s, n, b) : css_name_end(s, n, b);
            const char *w = s + b;
            size_t wn = i - b;
            char un[256];
            if (!whole && memchr(w, '\\', wn)) {             /* a name with escapes: all of it read */
                wn = css_unescape(s + b, i - b, un, sizeof un);
                if (wn == sizeof un) return 0;
                w = un;
            }
            uint32_t at = css_attr_of(d, x, c == '#' ? "id" : "class", c == '#' ? 2 : 5);
            if (!at || i == b) return 0;
            amb_span v = d->attr[at].value;
            /* in quirks mode, without ASCII case (DOM 4.2.1, Selectors 4, 6.6) */
            int ci = css_doc_quirks(d);
            if (c == '#') { if (v.len != wn || !css_bytes_eq(text_ptr(d, v), w, wn, ci)) return 0; }
            else if (!css_has_token(text_ptr(d, v), v.len, w, wn, ci)) return 0;
            continue;
        }
        if (c == '[') {
            size_t e = css_memo_on ? css_memo_close(s, n, i) : css_block_end(s, n, i, '[', ']');
            if (e >= n || !css_attr_sel(d, x, s, i, e)) return 0;
            i = e + 1;
            continue;
        }
        if (c == ':') {
            if (i + 1 < n && s[i + 1] == ':') return 0;     /* a pseudo-element is no element */
            size_t b = ++i;
            while (i < n && css_namechar(s[i])) i++;
            const char *ps = s + b;
            size_t pn = i - b;
            if (i < n && s[i] == '(') {
                size_t e = css_memo_on ? css_memo_close(s, n, i) : css_block_end(s, n, i, '(', ')');
                if (e >= n) return 0;
                const char *as = s + i + 1;
                size_t an = e - i - 1;
                int ok;
                if (css_eq_ci(ps, pn, "not")) ok = !css_list_matches(d, x, ms, as, an, depth + 1, budget) && *budget >= 0;
                else if (css_eq_ci(ps, pn, "is") || css_eq_ci(ps, pn, "where") || css_eq_ci(ps, pn, "-webkit-any")) ok = css_list_matches(d, x, ms, as, an, depth + 1, budget);
                else if (css_eq_ci(ps, pn, "has")) ok = css_has(d, x, ms, as, an, depth + 1, budget);
                else if (css_eq_ci(ps, pn, "nth-child") || css_eq_ci(ps, pn, "nth-last-child")) {
                    size_t of = css_nth_of(as, an);
                    if (of < an) ok = css_nth_among(d, x, ms, as, of, an, pn == 14, depth + 1, budget);
                    else ok = css_nth(d, x, as, an, pn == 14, 0);
                }
                else if (css_eq_ci(ps, pn, "nth-of-type")) ok = css_nth(d, x, as, an, 0, 1);
                else if (css_eq_ci(ps, pn, "nth-last-of-type")) ok = css_nth(d, x, as, an, 1, 1);
                else ok = 0;
                if (!ok) return 0;
                i = e + 1;
                continue;
            }
            if (css_eq_ci(ps, pn, "before") || css_eq_ci(ps, pn, "after") || css_eq_ci(ps, pn, "first-line") || css_eq_ci(ps, pn, "first-letter")) return 0;
            if (!css_pseudo_holds(d, x, ms, ps, pn)) return 0;
            continue;
        }
        /* an & outside every style rule (one in a style rule is written out as what its parent matches): :scope, with no
           specificity (CSS Nesting 1, 3.1) */
        if (c == '&') {
            if (!css_pseudo_holds(d, x, ms, "scope", 5)) return 0;
            i++;
            continue;
        }
        return 0;
    }
    /* the :active and :hover quirk: a compound of them alone, not in a functional pseudo-class's
       argument and with no pseudo-element, holds of a link alone in quirks mode */
    if (depth == 0 && !ms->pe && (ms->hover || ms->active) && css_doc_quirks(d) && css_bare_hover(s, n) && !css_pseudo_holds(d, x, ms, "any-link", 8))
        return 0;
    return 1;
}

/* the compounds parts[0..k) hold, parts[k-1] of x and the rest through their combinators */
static int css_parts_match(const dom_document *d, uint32_t x, const css_mstate *ms, const char *s, const css_part *parts, size_t k, int depth,
                           int *budget) {
    if (!css_compound(d, x, ms, s + parts[k - 1].start, parts[k - 1].len, depth, budget)) return 0;
    if (k == 1) return 1;
    /* the subject's pseudo-element is none of the compounds before it */
    css_mstate m2 = *ms;
    m2.pe = 0;
    char comb = parts[k - 1].comb;
    if (css_memo_on) return css_memo_before(d, x, &m2, s, parts, k - 1, comb, depth, budget);
    if (comb == '>') { uint32_t y = css_up(d, x, ms); return y && css_parts_match(d, y, &m2, s, parts, k - 1, depth, budget); }
    if (comb == '+') { uint32_t y = css_back(d, x, ms); return y && css_parts_match(d, y, &m2, s, parts, k - 1, depth, budget); }
    if (comb == '~') {
        for (uint32_t y = css_back(d, x, ms); y && *budget >= 0; y = css_back(d, y, ms))
            if (css_parts_match(d, y, &m2, s, parts, k - 1, depth, budget)) return 1;
        return 0;
    }
    for (uint32_t y = css_up(d, x, ms); y && *budget >= 0; y = css_up(d, y, ms))
        if (css_parts_match(d, y, &m2, s, parts, k - 1, depth, budget)) return 1;
    return 0;
}

static int css_complex_matches(const dom_document *d, uint32_t x, const css_mstate *ms, const char *s, size_t n, int depth, int *budget) {
    css_part parts[CSS_MAXPARTS];
    size_t k = css_split(s, n, parts, CSS_MAXPARTS);
    return k > 0 && css_parts_match(d, x, ms, s, parts, k, depth, budget);
}

/* the relative selector parts[0..k) (after its leading combinator lead) holds of y,
   anchored at x: parts[k-1] of y, the rest through their combinators, and the first
   compound in the relation lead names with x */
static int css_rel_match(const dom_document *d, uint32_t y, uint32_t x, char lead, const css_mstate *ms, const char *s, const css_part *parts,
                         size_t k, int depth, int *budget) {
    if (!css_compound(d, y, ms, s + parts[k - 1].start, parts[k - 1].len, depth, budget)) return 0;
    if (k == 1) {
        if (lead == '>') return css_up(d, y, ms) == x;
        if (lead == '+') return css_prev_element(d, y) == x;
        if (lead == '~') { for (uint32_t z = css_prev_element(d, y); z; z = css_prev_element(d, z)) if (z == x) return 1; return 0; }
        for (uint32_t z = css_up(d, y, ms); z; z = css_up(d, z, ms)) if (z == x) return 1;
        return 0;
    }
    char comb = parts[k - 1].comb;
    if (comb == '>') { uint32_t z = css_up(d, y, ms); return z && css_rel_match(d, z, x, lead, ms, s, parts, k - 1, depth, budget); }
    if (comb == '+') { uint32_t z = css_prev_element(d, y); return z && css_rel_match(d, z, x, lead, ms, s, parts, k - 1, depth, budget); }
    if (comb == '~') {
        for (uint32_t z = css_prev_element(d, y); z && *budget >= 0; z = css_prev_element(d, z))
            if (css_rel_match(d, z, x, lead, ms, s, parts, k - 1, depth, budget)) return 1;
        return 0;
    }
    for (uint32_t z = css_up(d, y, ms); z && z != x && *budget >= 0; z = css_up(d, z, ms))
        if (css_rel_match(d, z, x, lead, ms, s, parts, k - 1, depth, budget)) return 1;
    return 0;
}

/* the next node after y in tree order inside top's subtree (top not counted), or 0 */
static uint32_t css_next_under(const dom_document *d, uint32_t y, uint32_t top) {
    if (d->node[y].first_child) return d->node[y].first_child;
    while (y != top && !d->node[y].next_sibling) y = d->node[y].parent;
    return y == top ? 0 : d->node[y].next_sibling;
}

/* the relative selector s[a, b) (a :has()'s): its compounds in parts, each one's start from s, and the combinator it begins with
   (a space for none) in *lead; how many they are */
size_t css_sel_relative(const char *s, size_t a, size_t b, css_part *parts, char *lead) {
    size_t i = css_skip_ws(s, b, a);
    *lead = ' ';
    if (i < b && (s[i] == '>' || s[i] == '+' || s[i] == '~')) *lead = s[i++];
    size_t k = css_split(s + i, b - i, parts, CSS_MAXPARTS);
    for (size_t q = 0; q < k; q++) parts[q].start += (uint32_t)i;
    return k;
}
/* :has(): one of its relative selectors holds of an element of its scope -- x's
   descendants (no combinator, or >; a featureless host's, its shadow tree's elements, or its
   own tree's: ms->light), or x's later siblings and their descendants (+, ~; a host has none in
   the tree it hosts), as far as the match's tests go */
static int css_has_any(const dom_document *d, uint32_t x, const css_mstate *ms, const char *s, size_t n, int depth, int *budget);
static int css_has(const dom_document *d, uint32_t x, const css_mstate *ms, const char *s, size_t n, int depth, int *budget) {
    if (ms->has) return 0;
    int got = css_memo_on ? css_memo_has(x, ms, s, n, depth) : -1;
    if (got >= 0) return got;
    got = css_has_any(d, x, ms, s, n, depth, budget);
    if (css_memo_on && *budget >= 0) css_memo_had(x, ms, s, n, depth, got);
    return got;
}
static int css_has_any(const dom_document *d, uint32_t x, const css_mstate *ms, const char *s, size_t n, int depth, int *budget) {
    uint32_t first = 0, kept = css_memo_on ? css_memo_args(s, n, depth, &first) : 0;
    uint32_t top = ms->host && x == ms->host && !ms->light ? ms->tree : x;
    css_mstate in = *ms;
    in.has = 1;
    in.light = 0;
    size_t a = 0;
    for (uint32_t q = 0; kept ? q < kept : a < n; q++) {
        css_part parts[CSS_MAXPARTS];
        char lead;
        size_t k;
        if (kept) k = css_memo_arg(first + q, parts, &lead);
        else {
            size_t b = css_comma(s, n, a);
            k = css_sel_relative(s, a, b, parts, &lead);
            a = b + 1;
        }
        /* + leads to the next element alone, unless a sibling of that one is meant */
        int all = lead == '~' || (k > 1 && (parts[1].comb == '+' || parts[1].comb == '~'));
        if (k > 0 && (lead == ' ' || lead == '>')) {
            for (uint32_t y = d->node[top].first_child; y && *budget >= 0; y = css_next_under(d, y, top))
                if (d->node[y].kind == DOM_NODE_KIND_ELEMENT && css_rel_match(d, y, x, lead, &in, s, parts, k, depth, budget)) return 1;
        } else if (k > 0 && top == x) {
            for (uint32_t z = css_next_element(d, x); z && *budget >= 0; z = all ? css_next_element(d, z) : 0) {
                if (css_rel_match(d, z, x, lead, &in, s, parts, k, depth, budget)) return 1;
                for (uint32_t y = d->node[z].first_child; y && *budget >= 0; y = css_next_under(d, y, z))
                    if (d->node[y].kind == DOM_NODE_KIND_ELEMENT && css_rel_match(d, y, x, lead, &in, s, parts, k, depth, budget)) return 1;
            }
        }
    }
    return 0;
}

/* ---- the rules' index (PLAN.md §11) ----

   Matching is the matcher above, unchanged; the index only spares it the pairs that
   cannot match. Each rule's selector is split once. Each rule sits in one bucket,
   keyed by its rightmost compound's id, else its first class, else its type, else
   universal, so an element meets the rules of its own buckets alone, merged back into
   the rules' order. A rule also carries the keys its ancestors must have -- those of
   each compound joined to the next by a descendant or child combinator -- as a 256-bit
   Bloom filter, and an element the filter of its ancestors' keys: a rule whose keys are
   not all in the element's filter is not tried. Buckets are told apart by kind, length
   and hash alone; two keys that collide share a bucket, which the matcher then sorts. */

enum { CSS_KEY_UNIVERSAL, CSS_KEY_TYPE, CSS_KEY_ID, CSS_KEY_CLASS, CSS_KEY_ATTR };
#define CSS_MAX_ALTS 256

typedef struct css_key { uint32_t kind, start, len; } css_key;
typedef struct css_bucket { uint32_t kind, len, hash, head, tail; } css_bucket;
typedef struct css_bent { uint32_t rule, next; } css_bent;                    /* a bucket's rule */
/* a rule as the index holds it: its parts (nparts: their count, and its pseudo-element above
   the low 8 bits), its ancestors' keys */
typedef struct css_rx { uint32_t parts, nparts; uint64_t anc[4]; } css_rx;

/* the pseudo-element a subject compound ends with (::before, ...; :before, :after,
   :first-line and :first-letter as CSS 2 wrote them): its css_pseudo, and *n made the
   compound's length without it; CSS_PSEUDO_ELEMENT when it has none */
static css_pseudo css_pseudo_of(const char *s, size_t *n) {
    if (!memchr(s, ':', *n)) return CSS_PSEUDO_ELEMENT;
    size_t j = 0;
    while (j < *n) {
        if (s[j] == '(') { j = css_block_end(s, *n, j, '(', ')'); if (j < *n) j++; continue; }
        if (s[j] == '[') { j = css_block_end(s, *n, j, '[', ']'); if (j < *n) j++; continue; }
        if (s[j] != ':') { j++; continue; }
        size_t c0 = j;
        int dbl = j + 1 < *n && s[j + 1] == ':';
        j += dbl ? 2 : 1;
        size_t b = j;
        while (j < *n && css_namechar(s[j])) j++;
        if (j != *n) continue;
        const char *w = s + b;
        size_t wn = j - b;
        css_pseudo k = CSS_PSEUDO_ELEMENT;
        if (css_eq_ci(w, wn, "before")) k = CSS_PSEUDO_BEFORE;
        else if (css_eq_ci(w, wn, "after")) k = CSS_PSEUDO_AFTER;
        else if (css_eq_ci(w, wn, "first-line")) k = CSS_PSEUDO_FIRST_LINE;
        else if (css_eq_ci(w, wn, "first-letter")) k = CSS_PSEUDO_FIRST_LETTER;
        else if (dbl && css_eq_ci(w, wn, "marker")) k = CSS_PSEUDO_MARKER;
        else if (dbl && css_eq_ci(w, wn, "placeholder")) k = CSS_PSEUDO_PLACEHOLDER;
        if (k != CSS_PSEUDO_ELEMENT) *n = c0;
        return k;
    }
    return CSS_PSEUDO_ELEMENT;
}

/* a key's hash: its kind, then its bytes (a type's and an attribute name's lowered; in quirks
   mode an id's and a class's too, which match without case there) */
static uint32_t css_key_hash(uint32_t kind, const char *s, size_t n) {
    uint32_t h = 2166136261u ^ kind;
    h *= 16777619u;
    int lower = kind == CSS_KEY_TYPE || kind == CSS_KEY_ATTR || (css_quirks && (kind == CSS_KEY_ID || kind == CSS_KEY_CLASS));
    for (size_t i = 0; i < n; i++) {
        uint8_t c = (uint8_t)(lower ? css_lower(s[i]) : s[i]);
        h ^= c;
        h *= 16777619u;
    }
    return h;
}

static void css_bloom_add(uint64_t *m, uint32_t h) {
    m[(h >> 6) & 3] |= 1ull << (h & 63);
    m[(h >> 14) & 3] |= 1ull << ((h >> 8) & 63);
}

/* a compound's own keys, outside its parentheses: its type (only first, as the matcher
   reads one), each id, each class, and each attribute selector's name */
static size_t css_compound_keys(const char *s, size_t n, css_key *k, size_t max) {
    size_t i = 0, c = 0;
    if (n > 0 && (css_namechar(s[0]) || s[0] == '\\')) {
        i = css_name_end(s, n, 0);
        k[c].kind = CSS_KEY_TYPE;
        k[c].start = 0;
        k[c].len = (uint32_t)i;
        c++;
    }
    while (i < n) {
        char ch = s[i];
        if (ch == '#' || ch == '.') {
            size_t b = ++i;
            i = css_name_end(s, n, i);
            if (i > b && c < max) {
                k[c].kind = ch == '#' ? CSS_KEY_ID : CSS_KEY_CLASS;
                k[c].start = (uint32_t)b;
                k[c].len = (uint32_t)(i - b);
                c++;
            }
            continue;
        }
        if (ch == '[') {
            size_t e = css_block_end(s, n, i, '[', ']');
            size_t b = css_skip_ws(s, e, i + 1), ae = css_name_end(s, e, b);
            if (ae > b && c < max) {
                k[c].kind = CSS_KEY_ATTR;
                k[c].start = (uint32_t)b;
                k[c].len = (uint32_t)(ae - b);
                c++;
            }
            i = e < n ? e + 1 : n;
            continue;
        }
        if (ch == '(') { i = css_block_end(s, n, i, '(', ')'); if (i < n) i++; continue; }
        i++;
    }
    return c;
}
/* a key's hash and its length, k's of the text t: those of the name its escapes spell */
static uint32_t css_key_at(const char *t, const css_key *k, uint32_t *kl) {
    const char *p = t + k->start;
    *kl = k->len;
    if (!memchr(p, '\\', k->len)) return css_key_hash(k->kind, p, k->len);
    char un[256];
    size_t m = css_unescape(p, k->len, un, sizeof un);
    *kl = (uint32_t)m;
    return css_key_hash(k->kind, un, m);
}

/* the compound s[0, n)'s own best key: an id, else a class, else an attribute, else its type; 0: it has none */
static int css_best_key(const char *s, size_t n, css_key *out) {
    css_key keys[CSS_MAX_KEYS];
    size_t nk = css_compound_keys(s, n, keys, CSS_MAX_KEYS);
    for (int pi = 0; pi < 4; pi++) {
        uint32_t pick = pi == 0 ? CSS_KEY_ID : pi == 1 ? CSS_KEY_CLASS : pi == 2 ? CSS_KEY_ATTR : CSS_KEY_TYPE;
        for (size_t q = 0; q < nk; q++) if (keys[q].kind == pick) { *out = keys[q]; return 1; }
    }
    return 0;
}

/* the keys a rule is bucketed under, from its subject compound t[cs, cs+cn): the
   compound's own best key (an id, else a class, else an attribute, else its type); or,
   for a compound without one, each alternative's of its first :is() or :where() all of
   whose alternatives have one (a nested rule's &, of a list); or none, universal. Offsets
   are into t. */
static size_t css_bucket_keys(const char *t, size_t cs, size_t cn, css_key *out, size_t max, int depth) {
    css_key best;
    if (css_best_key(t + cs, cn, &best)) {
        if (max == 0) return 0;
        out[0].kind = best.kind;
        out[0].start = (uint32_t)cs + best.start;
        out[0].len = best.len;
        return 1;
    }
    if (depth > 3) return 0;
    size_t i = cs, e = cs + cn;
    while (i < e) {
        if (t[i] != ':') { i++; continue; }
        size_t nb = ++i;
        while (i < e && css_namechar(t[i])) i++;
        size_t ne = i;
        if (i >= e || t[i] != '(') continue;
        size_t close = css_block_end(t, e, i, '(', ')');
        if (close >= e) return 0;
        size_t alt = i + 1, n = 0;
        int all = css_eq_ci(t + nb, ne - nb, "is") || css_eq_ci(t + nb, ne - nb, "where");
        while (all && alt < close) {
            size_t end = css_comma(t, close, alt);
            css_part ps[CSS_MAXPARTS];
            size_t k = css_split(t + alt, end - alt, ps, CSS_MAXPARTS), got = 0;
            if (k > 0 && n < max) got = css_bucket_keys(t, alt + ps[k - 1].start, ps[k - 1].len, out + n, max - n, depth + 1);
            if (got == 0) all = 0;
            n += got;
            alt = end + 1;
        }
        if (all && n) return n;
        i = close + 1;
    }
    return 0;
}

/* the bucket of a key: its number from 1, or 0 */
static uint32_t css_bucket_find(const vector<css_bucket> *bk, const vector<uint32_t> *slots, uint32_t kind, uint32_t kl, uint32_t h) {
    size_t mask = len(*slots) - 1;
    for (size_t i = h & mask;; i = (i + 1) & mask) {
        uint32_t b = at(*slots, i);
        if (!b) return 0;
        css_bucket e = at(*bk, b - 1);
        if (e.hash == h && e.kind == kind && e.len == kl) return b;
    }
}

/* the table of the buckets twice as large: a rule of a list has a bucket for each of its selectors */
static void css_bucket_room(const vector<css_bucket> *bk, vector<uint32_t> *slots) {
    vector<uint32_t> to;
    resize(to, 2 * len(*slots));
    size_t mask = len(to) - 1;
    for (size_t b = 0; b < len(*bk); b++) {
        size_t i = at(*bk, b).hash & mask;
        while (at(to, i)) i = (i + 1) & mask;
        to[i] = (uint32_t)b + 1;
    }
    swap(slots, &to);
}
/* the rule r put in the bucket of a key, made if need be (once, if a rule names it twice) */
static void css_bucket_put(vector<css_bucket> *bk, vector<uint32_t> *slots, vector<css_bent> *be, uint32_t kind, uint32_t kl, uint32_t h,
                           uint32_t r) {
    if (2 * len(*bk) >= len(*slots)) css_bucket_room(bk, slots);
    size_t mask = len(*slots) - 1;
    uint32_t b = 0;
    for (size_t i = h & mask;; i = (i + 1) & mask) {
        uint32_t x = at(*slots, i);
        if (!x) {
            css_bucket e = { kind, kl, h, 0, 0 };
            push(bk, e);
            (*slots)[i] = (uint32_t)len(*bk);
            b = (uint32_t)len(*bk);
            break;
        }
        css_bucket e = at(*bk, x - 1);
        if (e.hash == h && e.kind == kind && e.len == kl) { b = x; break; }
    }
    css_bucket e = at(*bk, b - 1);
    if (e.tail && at(*be, e.tail).rule == r) return;
    css_bent en = { r, 0 };
    push(be, en);
    uint32_t ei = (uint32_t)(len(*be) - 1);
    if (e.tail) (*be)[e.tail].next = ei;
    else e.head = ei;
    e.tail = ei;
    (*bk)[b - 1] = e;
}

/* the rules that are heavy: their matches are made with what they find kept (src/css/match.c) */
static vector<uint8_t> css_heavy;
static void css_set_heavy(uint32_t r) {
    if (r >= len(css_heavy)) resize(css_heavy, (size_t)r + 1);
    css_heavy[r] = 1;
}
/* the longest of the roots' and limits' texts of the @scope sc and those it is in */
static size_t css_scope_text(const css_style *s, uint32_t sc) {
    size_t most = 0;
    for (; sc; sc = s->cscope[sc].parent) {
        if (s->cscope[sc].start.len > most) most = s->cscope[sc].start.len;
        if (s->cscope[sc].limits.len > most) most = s->cscope[sc].limits.len;
    }
    return most;
}

/* the index of the rules 1 .. n-1: each split once, bucketed, with its ancestors' keys */
static void css_index_rules(const css_style *s, uint32_t n, vector<css_part> *parts, vector<css_rx> *rxs, vector<css_bucket> *bk,
                            vector<uint32_t> *slots, vector<css_bent> *be) {
    size_t cap = 16;
    while (cap < 8 * (size_t)n + 8) cap *= 2;
    resize(slots, cap);
    resize(rxs, (size_t)n);
    css_bent none = { 0, 0 };
    css_key alts[CSS_MAX_ALTS];                    /* the keys a rule is bucketed under */
    push(be, none);                                /* entry 0: the end of a bucket */
    uint32_t sc = 0;
    size_t sct = 0;                                /* the @scope of the rule before, and its texts' length */
    for (uint32_t r = 1; r < n; r++) {
        if (s->rule[r].keyframes) continue;                /* a keyframe: matched by no element */
        amb_span sel = s->rule[r].selector;
        if (s->rule[r].scope != sc) { sc = s->rule[r].scope; sct = css_scope_text(s, sc); }
        if (sel.len > CSS_MATCH_LONG || sct > CSS_MATCH_LONG) css_set_heavy(r);
        const char *t = text_ptr(s, sel);
        css_part ps[CSS_MAXPARTS];
        size_t k = css_split(t, sel.len, ps, CSS_MAXPARTS);
        css_rx rx;
        memset(&rx, 0, sizeof rx);
        uint32_t pseudo = 0;
        if (k > 0) {
            /* a pseudo-element: the rule matches its element, the pseudo-element cut from its subject */
            size_t ln = ps[k - 1].len;
            pseudo = (uint32_t)css_pseudo_of(t + ps[k - 1].start, &ln);
            ps[k - 1].len = (uint32_t)ln;
        }
        rx.parts = (uint32_t)len(*parts);
        rx.nparts = (uint32_t)k | pseudo << 8;
        for (size_t j = 0; j < k; j++) push(parts, ps[j]);
        if (k == 0) { (*rxs)[r] = rx; continue; }        /* not a selector this reads: it matches nothing */
        css_key keys[CSS_MAX_KEYS];
        /* the ancestors' keys: each compound followed by a descendant or child combinator */
        for (size_t j = 0; j + 1 < k; j++) {
            if (ps[j + 1].comb != ' ' && ps[j + 1].comb != '>') continue;
            size_t nk = css_compound_keys(t + ps[j].start, ps[j].len, keys, CSS_MAX_KEYS);
            uint32_t kl;
            for (size_t q = 0; q < nk; q++) css_bloom_add(rx.anc, css_key_at(t + ps[j].start, &keys[q], &kl));
        }
        (*rxs)[r] = rx;
        size_t nb = css_bucket_keys(t, ps[k - 1].start, ps[k - 1].len, alts, CSS_MAX_ALTS, 0);
        if (nb == 0) { css_bucket_put(bk, slots, be, CSS_KEY_UNIVERSAL, 0, css_key_hash(CSS_KEY_UNIVERSAL, "", 0), r); continue; }
        for (size_t q = 0; q < nb; q++) {
            uint32_t kl, h = css_key_at(t, &alts[q], &kl);
            css_bucket_put(bk, slots, be, alts[q].kind, kl, h, r);
        }
    }
}

/* the keys of the element x: its type, its id, its classes, its attributes' names (at
   most max; past that, -1) */
static int css_element_keys(const dom_document *d, uint32_t x, uint32_t id_atom, uint32_t class_atom, uint32_t *kind, uint32_t *kl,
                            uint32_t *h, int max) {
    int c = 0;
    size_t nl = names_len(d, d->node[x].name);
    kind[c] = CSS_KEY_TYPE;
    kl[c] = (uint32_t)nl;
    h[c] = css_key_hash(CSS_KEY_TYPE, names_ptr(d, d->node[x].name), nl);
    c++;
    for (uint32_t at = d->node[x].first_attr; at; at = d->attr[at].next) {
        uint32_t an = d->attr[at].name;
        if (an == 0) continue;
        size_t anl = names_len(d, an);
        if (c == max) return -1;
        kind[c] = CSS_KEY_ATTR;
        kl[c] = (uint32_t)anl;
        h[c] = css_key_hash(CSS_KEY_ATTR, names_ptr(d, an), anl);
        c++;
        if (an != id_atom && an != class_atom) continue;
        amb_span v = d->attr[at].value;
        const char *vp = text_ptr(d, v);
        if (an == id_atom) {
            if (c == max) return -1;
            kind[c] = CSS_KEY_ID;
            kl[c] = (uint32_t)v.len;
            h[c] = css_key_hash(CSS_KEY_ID, vp, v.len);
            c++;
            continue;
        }
        size_t i = 0;
        while (i < v.len) {
            while (i < v.len && css_ws(vp[i])) i++;
            size_t b = i;
            while (i < v.len && !css_ws(vp[i])) i++;
            if (i == b) continue;
            if (c == max) return -1;
            kind[c] = CSS_KEY_CLASS;
            kl[c] = (uint32_t)(i - b);
            h[c] = css_key_hash(CSS_KEY_CLASS, vp + b, i - b);
            c++;
        }
    }
    return c;
}

/* the compounds ps of the rule r, which is in an @scope, hold of x: below the nearest of the scoping roots x is in the scope
   of (css_scope_roots) under which they do; *prox the generations up to that root, plus one. Of a ::slotted() rule they hold of
   the slot sl (0 for another), as its tree sees it (mt), and the root is x, the element assigned, or an ancestor of it as ms
   has them */
static int css_scoped_match(const css_style *s, const dom_document *d, uint32_t x, const css_mstate *ms, uint32_t sl, const css_mstate *mt, uint32_t r,
                            const css_part *ps, uint32_t np, uint32_t *prox, int *budget) {
    uint32_t roots = css_scope_roots(s, d, x, s->rule[r].scope, ms, budget);
    while (roots && *budget >= 0) {
        css_mstate m2 = *mt;
        roots = css_scope_next(roots, &m2.scope);
        if (css_parts_match(d, sl ? sl : x, &m2, text_ptr(s, s->rule[r].selector), ps, np, 0, budget)) {
            *prox = css_scope_far(d, x, m2.scope, ms);
            return 1;
        }
    }
    return 0;
}

/* THE TESTS A MATCH HAS. budget: those it has left; heavy: what it finds is kept. A rule one of whose matches needed more than
   css_light is heavy from there on in its cascade (css_heavy); css_match_more: what a cascade has left for the heavy
   matches that run out of their own (CSS_MATCH_MORE at its start) */
typedef struct css_trial { int budget, heavy; } css_trial;
static int css_match_more, css_light = CSS_MATCH_LIGHT;
void css_set_light(int tests) { css_light = tests < 0 ? CSS_MATCH_LIGHT : tests; }
static css_trial css_trial_of(const css_style *s, uint32_t r) {
    css_trial t = { css_light, r < len(css_heavy) && at(css_heavy, r) };
    if (!t.heavy) return t;
    amb_span all = { 0, 0 };
    css_memo_open(text_ptr(s, all));
    t.budget = CSS_MATCH_BUDGET + css_match_more;
    return t;
}
/* a match of the rule r has ended, ok or not: 1 when it ran out of its tests and is to be made again, as a heavy one */
static int css_trial_again(css_trial *t, const css_style *s, uint32_t r, int ok) {
    if (t->heavy) {
        css_memo_shut();
        if (t->budget < css_match_more) css_match_more = t->budget > 0 ? t->budget : 0;
        return 0;
    }
    if (ok || t->budget >= 0) return 0;
    css_set_heavy(r);
    *t = css_trial_of(s, r);
    return 1;
}

/* the rule r matches x (its ancestors' keys in x's filter am, then the matcher): 1, or 1
   and its pseudo-element (shifted 8 up); 0 when it does not. *prox: a scoped rule's proximity
   (Cascade 6, 6.1), 0 for another */
static uint32_t css_rule_matches(const css_style *s, const dom_document *d, uint32_t x, const css_mstate *ms, uint32_t r,
                            const vector<css_part> *parts, const vector<css_rx> *rxs, const uint64_t *am, uint32_t *prox) {
    css_rx rx = at(*rxs, r);
    uint32_t np = rx.nparts & 0xff;
    *prox = 0;
    if (np == 0) return 0;
    if ((rx.anc[0] & ~am[0]) | (rx.anc[1] & ~am[1]) | (rx.anc[2] & ~am[2]) | (rx.anc[3] & ~am[3])) return 0;
    css_part ps[CSS_MAXPARTS];
    for (uint32_t j = 0; j < np; j++) ps[j] = at(*parts, rx.parts + j);
    amb_span sel = s->rule[r].selector;
    /* whether the subject compound had a pseudo-element (the :hover quirk spares it) */
    css_mstate mp = *ms;
    mp.pe = (rx.nparts >> 8) != 0;
    css_trial t = css_trial_of(s, r);
    int ok;
    do ok = s->rule[r].scope ? css_scoped_match(s, d, x, &mp, 0, &mp, r, ps, np, prox, &t.budget) : css_parts_match(d, x, &mp, text_ptr(s, sel), ps, np, 0, &t.budget);
    while (css_trial_again(&t, s, r, ok));
    return ok ? 1 | (rx.nparts & ~0xffu) : 0;
}

/* ---- what the matcher gives src/css/match.c (src/css/match.h) ---- */

size_t css_sel_comma(const char *s, size_t n, size_t i) { return css_comma(s, n, i); }
size_t css_sel_split(const char *s, size_t n, css_part *parts) { return css_split(s, n, parts, CSS_MAXPARTS); }
size_t css_sel_close(const char *s, size_t n, size_t i) {
    if (s[i] == '(' || s[i] == '[') return css_block_end(s, n, i, s[i], s[i] == '[' ? ']' : ')');
    if (s[i] == '"' || s[i] == '\'') return css_string_end(s, n, i);
    return css_name_end(s, n, i);
}
uint32_t css_sel_up(const dom_document *d, uint32_t x, const css_mstate *ms) { return css_up(d, x, ms); }
uint32_t css_sel_back(const dom_document *d, uint32_t x, const css_mstate *ms) { return css_back(d, x, ms); }
uint32_t css_sel_key(const char *s, size_t n, uint32_t *kl, uint32_t *h) {
    css_key k;
    *kl = *h = 0;
    if (!css_best_key(s, n, &k)) return CSS_KEY_UNIVERSAL;
    *h = css_key_at(s, &k, kl);
    return k.kind;
}
int css_sel_keys(const dom_document *d, uint32_t x, uint32_t *kind, uint32_t *kl, uint32_t *h) {
    return css_element_keys(d, x, names_find(d, "id", 2), names_find(d, "class", 5), kind, kl, h, CSS_MAX_KEYS);
}
int css_sel_parts(const dom_document *d, uint32_t x, const css_mstate *ms, const char *s, const css_part *parts, size_t k, int depth, int *budget) {
    return css_parts_match(d, x, ms, s, parts, k, depth, budget);
}
int css_sel_list(const dom_document *d, uint32_t x, const css_mstate *ms, const char *s, size_t n, int depth, int *budget) {
    return css_list_matches(d, x, ms, s, n, depth, budget);
}
int css_sel_each(const dom_document *d, uint32_t x, const css_mstate *ms, const char *s, size_t n, int depth, int *budget) {
    return css_list_each(d, x, ms, s, n, depth, budget);
}

/* ---- the cascade ---- */

/* the computed value, as CSS serializes it (a value kept as text is its text, not this) */
static size_t css_value_text(const css_val *v, char *buf, size_t cap) {
    int n;
    if (v->unit == CSS_UNIT_PX) n = snprintf(buf, cap, "%gpx", v->num);
    else if (v->unit == CSS_UNIT_PERCENT) n = snprintf(buf, cap, "%g%%", v->num);
    else if (v->unit == CSS_UNIT_NUMBER) n = snprintf(buf, cap, "%g", v->num);
    else if (v->unit == CSS_UNIT_EM) n = snprintf(buf, cap, "%gem", v->num);
    else if (v->unit == CSS_UNIT_REM) n = snprintf(buf, cap, "%grem", v->num);
    else if (v->unit == CSS_UNIT_AUTO) n = snprintf(buf, cap, "auto");
    else if (v->unit == CSS_UNIT_CALC) n = snprintf(buf, cap, "calc(%g%% %c %gpx)", v->pct, v->num < 0 ? '-' : '+', v->num < 0 ? -v->num : v->num);
    else if (v->unit == CSS_UNIT_COLOR) {
        uint32_t c = v->color;
        if ((c & 0xff) == 0xff) n = snprintf(buf, cap, "rgb(%u, %u, %u)", c >> 24, (c >> 16) & 0xff, (c >> 8) & 0xff);
        else {
            /* alpha as the fewest decimals that come back to its byte (CSS Color 4, 15) */
            uint32_t a = c & 0xff;
            double x = a / 255.0;
            int d = 1;
            for (; d < 6; d++) {
                double k = d == 1 ? 10 : d == 2 ? 100 : d == 3 ? 1000 : d == 4 ? 10000 : 100000;
                double r = (double)(long)(x * k + 0.5) / k;
                if ((uint32_t)(r * 255 + 0.5) == a) { x = r; break; }
            }
            n = snprintf(buf, cap, "rgba(%u, %u, %u, %g)", c >> 24, (c >> 16) & 0xff, (c >> 8) & 0xff, x);
        }
    } else n = snprintf(buf, cap, "%s", v->word);
    if (n < 0) return 0;
    return (size_t)n < cap ? (size_t)n : cap - 1;
}

/* font-size's absolute keywords against the default font size, as Chromium has them
   (read from it under each default, in standards mode and quirks mode alike): a default
   of 9 to 16 px through its table, another by CSS Fonts 4's scaling factors, at least
   its minimum logical font size (6 px) */
static const int css_size_table[8][8] = {
    { 9, 9, 9, 9, 11, 14, 18, 27 }, { 9, 9, 9, 10, 12, 15, 20, 30 }, { 9, 9, 10, 11, 13, 17, 22, 33 },
    { 9, 9, 10, 12, 14, 18, 24, 36 }, { 9, 10, 12, 13, 16, 20, 26, 39 }, { 9, 10, 12, 14, 17, 21, 28, 42 },
    { 9, 10, 13, 15, 18, 23, 30, 45 }, { 9, 10, 13, 16, 18, 24, 32, 48 } };
static double css_size_at(int k, double medium) {
    static const double factor[8] = { 0.6, 0.75, 0.89, 1.0, 1.2, 1.5, 2.0, 3.0 };
    int row = (int)(medium + 0.5);
    if (medium == (double)row && row >= 9 && row <= 16) return css_size_table[row - 9][k];
    double x = medium * factor[k];
    return x < 6 ? 6 : x;
}
/* Chromium's default fixed font size: the medium of a family that is monospace alone */
#define CSS_FIXED_PX 13.0
/* the absolute keyword w's column (0 xx-small to 7 xxx-large), or -1 */
static int css_size_column(const char *w) {
    static const char *const kws[8] = { "xx-small", "x-small", "small", "medium", "large", "x-large", "xx-large", "xxx-large" };
    for (int k = 0; k < 8; k++) if (strcmp(w, kws[k]) == 0) return k;
    return -1;
}
/* font-size's keywords (CSS Fonts 4, 2.5): the absolute ones against the default font
   size, or the fixed one under a family that is monospace alone (as Chromium's
   FontSizeForKeyword has them); smaller and larger against the parent's size */
static double css_size_keyword(const char *w, double parent, int mono) {
    if (strcmp(w, "smaller") == 0) return parent / 1.2;
    if (strcmp(w, "larger") == 0) return parent * 1.2;
    int k = css_size_column(w);
    return css_size_at(k < 0 ? 3 : k, mono ? CSS_FIXED_PX : css_font_px);
}

/* the text t with every font- and viewport-relative length made px, currentcolor made the
   colour cur, and the system colours and light-dark() made colours in the dark scheme or
   the light, into out (strings and url()s as they are): what a value kept as text
   computes to. 1 when it changed anything */
static int css_absolutize(const char *t, size_t n, double em, double rem, uint32_t cur, int dark, vector<char> *out) {
    int changed = 0;
    size_t i = 0;
    while (i < n) {
        char c = t[i];
        if (c == '"' || c == '\'') {
            size_t e = css_string_end(t, n, i);
            size_t stop = e < n ? e + 1 : n;
            append_range(out, t + i, stop - i);
            i = stop;
            continue;
        }
        int word_start = i == 0 || !css_namechar(t[i - 1]);
        if (word_start && i + 4 <= n && css_bytes_eq(t + i, "url(", 4, 1)) {
            size_t e = css_block_end(t, n, i + 3, '(', ')');
            size_t stop = e < n ? e + 1 : n;
            append_range(out, t + i, stop - i);
            i = stop;
            continue;
        }
        if (word_start && css_is_alpha(c)) {
            size_t e = i;
            while (e < n && css_namechar(t[e])) e++;
            uint32_t sc = cur;
            int is_cur = css_eq_ci(t + i, e - i, "currentcolor"), is_sys = !is_cur && css_system_color(t + i, e - i, dark, &sc);
            if (!is_cur && !is_sys && e < n && t[e] == '(' && css_eq_ci(t + i, e - i, "light-dark")) {
                size_t close = css_block_end(t, n, e, '(', ')');
                if (close < n && css_scheme_color(t + i, close + 1 - i, dark, &sc)) { is_sys = 1; e = close + 1; }
            }
            if (is_cur || is_sys) {
                char buf[48];
                css_val cv;
                memset(&cv, 0, sizeof cv);
                cv.unit = CSS_UNIT_COLOR;
                cv.color = sc;
                size_t bn = css_value_text(&cv, buf, sizeof buf);
                append_range(out, buf, bn);
                changed = 1;
            } else append_range(out, t + i, e - i);
            i = e;
            continue;
        }
        double x;
        size_t used = word_start && (css_is_digit(c) || c == '.' || c == '+' || c == '-') ? css_number(t + i, n - i, &x) : 0;
        if (used) {
            size_t ub = i + used, ue = ub;
            while (ue < n && css_is_alpha(t[ue])) ue++;
            double k = 0;
            if (ue > ub && !css_eq_ci(t + ub, ue - ub, "px") && css_unit_px(t + ub, ue - ub, em, rem, &k) == 1) {
                char buf[48];
                int bn = snprintf(buf, sizeof buf, "%gpx", x * k);
                if (bn > 0) append_range(out, buf, (size_t)bn);
                changed = 1;
            } else append_range(out, t + i, ue - i);
            i = ue;
            continue;
        }
        push(out, c);
        i++;
    }
    return changed;
}

/* a filter's drop-shadow()s without a colour given currentcolor, which css_text_computed
   makes the element's colour, as Chromium computes them */
static void css_filter_colours(css_style *s, css_val *v) {
    vector<char> src, out;
    append_range(src, text_ptr(s, v->tx), v->tx.len);
    const char *t = data(src);
    size_t n = len(src), i = 0, st, ln;
    int changed = 0;
    while (css_next_part(t, n, &i, &st, &ln)) {
        if (len(out)) push(out, ' ');
        const char *p = t + st;
        if (css_is_fn(p, ln, "drop-shadow")) {
            const char *a = p + 12;
            size_t an = ln - 13, j = 0, xs, xl;
            int coloured = 0;
            while (css_next_part(a, an, &j, &xs, &xl)) if (css_is_color(a + xs, xl)) coloured = 1;
            if (!coloured) {
                append_range(out, "drop-shadow(currentcolor ", 25);
                append_range(out, a, an);
                push(out, ')');
                changed = 1;
                continue;
            }
        }
        append_range(out, p, ln);
    }
    if (changed) v->tx = text_add(s, data(out), len(out));
}

/* an animation's or a transition's times and easings as Chromium computes them: each
   time in seconds; linear() with each stop's place given; steps() without its default
   position (end, jump-end) */
static void css_anim_computed(css_style *s, css_val *v) {
    vector<char> src, out;
    append_range(src, text_ptr(s, v->tx), v->tx.len);
    const char *t = data(src);
    size_t n = len(src), a = 0;
    while (a <= n) {
        size_t b = css_comma(t, n, a), sa = css_skip_ws(t, b, a), sb = b;
        while (sb > sa && css_ws(t[sb - 1])) sb--;
        if (len(out)) append_range(out, ", ", 2);
        const char *x = t + sa;
        size_t xl = sb - sa, open = 0;
        while (open < xl && x[open] != '(') open++;
        double ms;
        char buf[64];
        if (css_time_ms(x, xl, &ms)) {
            int bn = snprintf(buf, sizeof buf, "%gs", ms / 1000);
            if (bn > 0) append_range(out, buf, (size_t)bn);
        } else if (open < xl && css_eq_ci(x, open, "steps")) {
            /* its count, and its position unless it is the default */
            const char *ar = x + open + 1;
            size_t an = xl >= open + 2 ? xl - open - 2 : 0, j = 0, ps, pl;
            append_range(out, "steps(", 6);
            if (css_next_part(ar, an, &j, &ps, &pl)) append_range(out, ar + ps, pl);
            if (css_next_part(ar, an, &j, &ps, &pl) && !css_eq_ci(ar + ps, pl, "end") && !css_eq_ci(ar + ps, pl, "jump-end")) {
                append_range(out, ", ", 2);
                append_range(out, ar + ps, pl);
            }
            push(out, ')');
        } else if (open < xl && css_eq_ci(x, open, "linear")) {
            /* its stops, each output at its input (css_ease_at's places) */
            const char *ar = x + open + 1;
            size_t an = xl >= open + 2 ? xl - open - 2 : 0, c0 = 0;
            double o[64], in[64];
            int given[64], m = 0;
            while (c0 <= an && m < 62) {
                size_t e = css_comma(ar, an, c0), k = 0, ps, pl;
                int nums = 0, pcts = 0;
                double ov = 0, p1 = 0, p2 = 0;
                while (css_next_part(ar + c0, e - c0, &k, &ps, &pl)) {
                    double val;
                    css_number(ar + c0 + ps, pl, &val);
                    if (!nums) { ov = val; nums = 1; }
                    else if (!pcts) { p1 = val; pcts = 1; }
                    else { p2 = val; pcts = 2; }
                }
                o[m] = ov; in[m] = p1; given[m] = pcts > 0; m++;
                if (pcts == 2) { o[m] = ov; in[m] = p2; given[m] = 1; m++; }
                if (e >= an) break;
                c0 = e + 1;
            }
            if (m >= 2) {
                if (!given[0]) { in[0] = 0; given[0] = 1; }
                if (!given[m - 1]) { in[m - 1] = 100; given[m - 1] = 1; }
                double hi = in[0];
                for (int k = 1; k < m; k++) if (given[k]) { if (in[k] < hi) in[k] = hi; hi = in[k]; }
                for (int k = 1; k < m; k++) {
                    if (given[k]) continue;
                    int e = k;
                    while (!given[e]) e++;
                    for (int q = k; q < e; q++) in[q] = in[k - 1] + (in[e] - in[k - 1]) * (q - k + 1) / (e - k + 1);
                    k = e;
                }
                append_range(out, "linear(", 7);
                for (int k = 0; k < m; k++) {
                    int bn = snprintf(buf, sizeof buf, "%s%g %g%%", k ? ", " : "", o[k], in[k]);
                    if (bn > 0) append_range(out, buf, (size_t)bn);
                }
                push(out, ')');
            } else append_range(out, x, xl);
        } else append_range(out, x, xl);
        if (b >= n) break;
        a = b + 1;
    }
    if (len(out) != len(src) || memcmp(data(out), data(src), len(src)) != 0) v->tx = text_add(s, data(out), len(out));
}

/* a value kept as text made computed: its span, or a new one when it changed */
static void css_text_computed(css_style *s, css_val *v, double em, double rem, uint32_t cur, int dark) {
    vector<char> src, out;
    append_range(src, text_ptr(s, v->tx), v->tx.len);
    if (css_absolutize(data(src), len(src), em, rem, cur, dark, &out)) v->tx = text_add(s, data(out), len(out));
}

/* a calc() made computed: px, a percentage, px and a percentage, a number, or (over
   percentages, not such a sum) its text with its lengths made px */
static int css_calc_computed(css_style *s, css_prop p, css_val *v, double em, double rem, double basis, uint32_t cur) {
    vector<char> src;
    append_range(src, text_ptr(s, v->tx), v->tx.len);
    css_cenv e = { em, rem, basis };
    css_lin l;
    size_t i = 0;
    if (!css_calc_value(data(src), len(src), &i, &e, 0, &l)) return 0;
    if (l.kind == CSS_CK_NUM && !l.nonlin) { v->unit = CSS_UNIT_NUMBER; v->num = l.num; if (p != CSS_PROP_LINE_HEIGHT && p != CSS_PROP_TAB_SIZE && css_pdefs[p].gram == G_LEN) v->unit = CSS_UNIT_PX; return 1; }
    if (l.nonlin) {
        vector<char> out;
        css_absolutize(data(src), len(src), em, rem, cur, 0, &out);
        v->unit = CSS_UNIT_EXPR;
        v->tx = text_add(s, data(out), len(out));
        return 1;
    }
    if (!(l.kind & CSS_CK_PCT) || l.pct == 0) { v->unit = CSS_UNIT_PX; v->num = l.px; return 1; }
    if (l.px == 0) { v->unit = CSS_UNIT_PERCENT; v->num = l.pct; return 1; }
    v->unit = CSS_UNIT_CALC;
    v->num = l.px;
    v->pct = l.pct;
    return 1;
}

/* the web fonts' families the page declared (src/css: @font-face), and the font sizes the
   cascade is at: the root's, for rem */
/* quirk_color: what -internal-quirk-inherit computes to (the quirks sheet's table colour): the
   document's body element's colour once it has one, else color's initial value */
/* root0: the root element's first computed value, once it has them, whose font and lines rex and its kin are of */
typedef struct css_env { double rem; int page_dark; uint32_t quirk_color, root0; char faces[1024]; } css_env;

/* a declared value made computed: pv the parent's computed values, cur the element's
   computed so far (its font size and colour come first) */
/* what a value made computed needs of the parent's: its font size, weight and colour */
typedef struct css_par { double fs, weight; uint32_t color; } css_par;

static void css_compute(css_style *s, const css_env *env, css_prop p, css_val *v, const css_par *pv, const css_val *cur) {
    double pfs = pv->fs, fs = cur[CSS_PROP_FONT_SIZE].num;
    uint32_t color = cur[CSS_PROP_COLOR].color;
    int g = css_pdefs[p].gram;
    css_uf_prop = (int)p;
    if (p == CSS_PROP_FONT_SIZE) {
        if (v->unit == CSS_UNIT_EM) v->num *= pfs;
        else if (v->unit == CSS_UNIT_REM) v->num *= env->rem;
        else if (v->unit == CSS_UNIT_PERCENT) v->num = pfs * v->num / 100;
        else if (v->unit == CSS_UNIT_KEYWORD) v->num = css_size_keyword(v->word, pfs, css_is_word(&cur[CSS_PROP_FONT_FAMILY], "monospace"));
        else if (v->unit == CSS_UNIT_CALC || v->unit == CSS_UNIT_EXPR) {
            css_val c = *v;
            if (css_calc_computed(s, p, &c, pfs, env->rem, pfs, color) && c.unit == CSS_UNIT_PX) v->num = c.num;
            else v->num = pfs;
        }
        v->unit = CSS_UNIT_PX;
        memset(v->word, 0, sizeof v->word);
        return;
    }
    if (p == CSS_PROP_FONT_WEIGHT) {
        if (v->unit == CSS_UNIT_CALC) { css_calc_computed(s, p, v, fs, env->rem, -1, color); if (v->unit != CSS_UNIT_NUMBER) v->num = 400; v->unit = CSS_UNIT_NUMBER; return; }
        if (v->unit != CSS_UNIT_KEYWORD) return;
        double w = pv->weight, r = 400;
        if (strcmp(v->word, "bold") == 0) r = 700;
        else if (strcmp(v->word, "bolder") == 0) r = w < 350 ? 400 : w < 550 ? 700 : w < 900 ? 900 : w;
        else if (strcmp(v->word, "lighter") == 0) r = w < 100 ? w : w < 550 ? 100 : w < 750 ? 400 : 700;
        memset(v, 0, sizeof *v);
        v->unit = CSS_UNIT_NUMBER;
        v->num = r;
        return;
    }
    if (g == G_COLOR) {
        if (css_is_word(v, "-internal-quirk-inherit")) {
            /* the quirks sheet's table colour (the Quirks Mode Standard 3.12): the body's */
            memset(v, 0, sizeof *v);
            v->unit = CSS_UNIT_COLOR;
            v->color = env->quirk_color;
        } else if (css_is_word(v, "currentcolor")) {
            /* color's currentcolor is its parent's colour; another property's is the element's.
               An inherited property keeps the word (CSS Color 4: currentcolor is its own
               computed value), so that a child takes its own colour */
            memset(v, 0, sizeof *v);
            v->unit = CSS_UNIT_COLOR;
            v->color = p == CSS_PROP_COLOR ? pv->color : color;
            if (p != CSS_PROP_COLOR && css_pdefs[p].inh) memcpy(v->word, "currentcolor", 13);
        } else if (v->unit == CSS_UNIT_KEYWORD || v->unit == CSS_UNIT_TEXT) {
            /* a system colour or light-dark(), in the scheme the element is used in */
            int dark = cur[CSS_PROP_COLOR_SCHEME].color == CSS_CANVAS_DARK;
            uint32_t c;
            int ok = v->unit == CSS_UNIT_KEYWORD ? css_system_color(v->word, strlen(v->word), dark, &c)
                                                  : css_scheme_color(text_ptr(s, v->tx), v->tx.len, dark, &c);
            if (ok) { memset(v, 0, sizeof *v); v->unit = CSS_UNIT_COLOR; v->color = c; }
        }
        return;
    }
    if (p == CSS_PROP_COLOR_SCHEME) {
        /* as specified; its colour the Canvas of the scheme it is used in */
        int dark = v->unit == CSS_UNIT_TEXT ? css_scheme_of(text_ptr(s, v->tx), v->tx.len, env->page_dark) : env->page_dark;
        v->color = dark ? CSS_CANVAS_DARK : CSS_CANVAS_LIGHT;
        return;
    }
    if (p == CSS_PROP_CLIP_PATH && v->unit == CSS_UNIT_TEXT) {
        /* a basic shape or a geometry box as Chromium serializes it (lengths px, a position's axes as
           object-position's, inset()'s lists their shortest); url() as it was */
        vector<char> src, out;
        append_range(src, text_ptr(s, v->tx), v->tx.len);
        css_cenv e = { fs, env->rem, -1 };
        if (len(src) > 5 && css_eq_ci(data(src), 4, "url(") && at(src, len(src) - 1) == ')') {
            /* url() with its URL in double quotes, as Chromium serializes it */
            size_t a = css_skip_ws(data(src), len(src) - 1, 4), b = len(src) - 1;
            while (b > a && css_ws(at(src, b - 1))) b--;
            if (b > a + 1 && (at(src, a) == '"' || at(src, a) == '\'') && at(src, b - 1) == at(src, a)) { a++; b--; }
            append_range(out, "url(\"", 5);
            for (size_t k = a; k < b; k++) {
                if (at(src, k) == '"' || at(src, k) == '\\') push(out, '\\');
                push(out, at(src, k));
            }
            append_range(out, "\")", 2);
            v->tx = text_add(s, data(out), len(out));
            return;
        }
        if (css_clip_text(data(src), len(src), &e, &out)) {
            v->tx = text_add(s, data(out), len(out));
            return;
        }
    }
    if (p == CSS_PROP_MASK_IMAGE && v->unit == CSS_UNIT_TEXT) {
        /* a mask element's url(#id) with its URL in double quotes, as Chromium serializes it; other layers as they were */
        vector<char> src, out;
        append_range(src, text_ptr(s, v->tx), v->tx.len);
        size_t a = 0, n = len(src);
        while (a <= n) {
            size_t b = css_comma(data(src), n, a), i0 = css_skip_ws(data(src), b, a), i1 = b;
            while (i1 > i0 && css_ws(at(src, i1 - 1))) i1--;
            if (len(out)) append_range(out, ", ", 2);
            size_t u0 = i1 > i0 + 5 && css_eq_ci(data(src) + i0, 4, "url(") ? css_skip_ws(data(src), i1 - 1, i0 + 4) : i1, u1 = i1 > i0 ? i1 - 1 : i0;
            while (u1 > u0 && css_ws(at(src, u1 - 1))) u1--;
            if (u1 > u0 + 1 && (at(src, u0) == '"' || at(src, u0) == '\'') && at(src, u1 - 1) == at(src, u0)) { u0++; u1--; }
            if (u0 < u1 && at(src, u0) == '#') {
                append_range(out, "url(\"", 5);
                append_range(out, data(src) + u0, u1 - u0);
                append_range(out, "\")", 2);
            } else append_range(out, data(src) + i0, i1 - i0);
            a = b + 1;
        }
        v->tx = text_add(s, data(out), len(out));
        return;
    }
    if (p >= CSS_PROP_MASK_MODE && p <= CSS_PROP_MASK_COMPOSITE && (v->unit == CSS_UNIT_TEXT || v->unit == CSS_UNIT_KEYWORD)) {
        /* a mask's list as Chromium computes it: an item for each of mask-image's layers (the list repeated, or cut short),
           a position's axes as object-position's, a repeat's two keywords its one where they make one */
        size_t layers = 1;
        const css_val *im = &cur[CSS_PROP_MASK_IMAGE];
        if (im->unit == CSS_UNIT_TEXT) {
            vector<char> it;
            append_range(it, text_ptr(s, im->tx), im->tx.len);
            for (size_t a = 0; (a = css_comma(data(it), len(it), a)) < len(it); a++) layers++;
        }
        vector<char> src, out;
        if (v->unit == CSS_UNIT_TEXT) append_range(src, text_ptr(s, v->tx), v->tx.len);
        else append_range(src, v->word, strlen(v->word));
        vector<size_t> items;
        size_t a = 0, n = len(src);
        while (a <= n) {
            size_t b = css_comma(data(src), n, a), i0 = css_skip_ws(data(src), b, a), i1 = b;
            while (i1 > i0 && css_ws(at(src, i1 - 1))) i1--;
            push(items, i0);
            push(items, i1);
            a = b + 1;
        }
        size_t ni = len(items) / 2;
        for (size_t k = 0; k < layers && ni; k++) {
            size_t i0 = at(items, 2 * (k % ni)), i1 = at(items, 2 * (k % ni) + 1);
            const char *q = data(src) + i0;
            size_t qn = i1 - i0;
            if (k) append_range(out, ", ", 2);
            css_cenv e = { fs, env->rem, -1 };
            css_lin x, y;
            size_t pst[4], pln[4];
            size_t np = css_parts(q, qn, pst, pln, 4);
            vector<char> four;
            if (p == CSS_PROP_MASK_POSITION && np == 3) {
                /* three values (background-position's syntax): the side without an offset given 0% */
                int off1 = !(css_eq_ci(q + pst[1], pln[1], "left") || css_eq_ci(q + pst[1], pln[1], "right") ||
                             css_eq_ci(q + pst[1], pln[1], "top") || css_eq_ci(q + pst[1], pln[1], "bottom") || css_eq_ci(q + pst[1], pln[1], "center"));
                for (size_t j = 0; j < 3; j++) {
                    if (j) push(four, ' ');
                    append_range(four, q + pst[j], pln[j]);
                    if (j == 0 && !off1) append_range(four, " 0%", 3);
                }
                if (off1) append_range(four, " 0%", 3);
                q = data(four);
                qn = len(four);
            }
            if (p == CSS_PROP_MASK_POSITION && css_position_axes(q, qn, &e, &x, &y)) {
                css_pos_text(&x, &out);
                push(out, ' ');
                css_pos_text(&y, &out);
                continue;
            }
            if (p == CSS_PROP_MASK_SIZE && np == 1 && !css_eq_ci(q, qn, "cover") && !css_eq_ci(q, qn, "contain") && !css_eq_ci(q, qn, "auto")) {
                /* one size: its height auto, as Chromium writes it */
                append_range(out, q, qn);
                append_range(out, " auto", 5);
                continue;
            }
            if (p == CSS_PROP_MASK_REPEAT && np == 2) {
                int r0 = css_eq_ci(q + pst[0], pln[0], "repeat"), n0 = css_eq_ci(q + pst[0], pln[0], "no-repeat");
                int r1 = css_eq_ci(q + pst[1], pln[1], "repeat"), n1 = css_eq_ci(q + pst[1], pln[1], "no-repeat");
                if (r0 && n1) { append_range(out, "repeat-x", 8); continue; }
                if (n0 && r1) { append_range(out, "repeat-y", 8); continue; }
                if (pln[0] == pln[1] && memcmp(q + pst[0], q + pst[1], pln[0]) == 0) {
                    append_range(out, q + pst[0], pln[0]);
                    continue;
                }
            }
            append_range(out, q, qn);
        }
        memset(v, 0, sizeof *v);
        v->unit = CSS_UNIT_TEXT;
        v->tx = text_add(s, data(out), len(out));
        return;
    }
    if (p == CSS_PROP_BACKGROUND_POSITION && v->unit == CSS_UNIT_TEXT) {
        /* as Chromium computes it: an item for each of background-image's layers (the list repeated, or cut short), each
           its two axes as object-position's (px, a percentage, or a calc() of both); a number px (a quirky declaration's,
           the parse took no other, or 0) */
        size_t layers = 1;
        const css_val *im = &cur[CSS_PROP_BACKGROUND_IMAGE];
        if (im->unit == CSS_UNIT_TEXT) {
            vector<char> it;
            append_range(it, text_ptr(s, im->tx), im->tx.len);
            for (size_t a = 0; (a = css_comma(data(it), len(it), a)) < len(it); a++) layers++;
        }
        vector<char> src, out;
        append_range(src, text_ptr(s, v->tx), v->tx.len);
        vector<size_t> items;
        size_t a = 0, n = len(src);
        while (a <= n) {
            size_t b = css_comma(data(src), n, a), i0 = css_skip_ws(data(src), b, a), i1 = b;
            while (i1 > i0 && css_ws(at(src, i1 - 1))) i1--;
            push(items, i0);
            push(items, i1);
            a = b + 1;
        }
        size_t ni = len(items) / 2;
        for (size_t k = 0; k < layers && ni; k++) {
            size_t i0 = at(items, 2 * (k % ni)), i1 = at(items, 2 * (k % ni) + 1);
            if (k) append_range(out, ", ", 2);
            css_cenv e = { fs, env->rem, -1 };
            css_lin x, y;
            if (css_bg_position_axes(data(src) + i0, i1 - i0, &e, 1, &x, &y)) {
                css_pos_text(&x, &out);
                push(out, ' ');
                css_pos_text(&y, &out);
            } else append_range(out, data(src) + i0, i1 - i0);
        }
        v->tx = text_add(s, data(out), len(out));
        return;
    }
    if (p == CSS_PROP_CLIP && v->unit == CSS_UNIT_TEXT) {
        /* rect() with its lengths px and its autos kept, a comma and a space apart, as Chromium serializes it (a number
           is px: a quirky declaration's, as the parse took no other) */
        vector<char> src, out;
        append_range(src, text_ptr(s, v->tx), v->tx.len);
        css_cenv e = { fs, env->rem, -1 };
        double r[4];
        int au[4];
        if (css_clip_rect(data(src), len(src), &e, 1, r, au)) {
            append_range(out, "rect(", 5);
            for (int q = 0; q < 4; q++) {
                if (q) append_range(out, ", ", 2);
                if (au[q]) { append_range(out, "auto", 4); continue; }
                css_lin l;
                memset(&l, 0, sizeof l);
                l.kind = CSS_CK_LEN;
                l.px = r[q];
                css_pos_text(&l, &out);
            }
            push(out, ')');
            v->tx = text_add(s, data(out), len(out));
        }
        return;
    }
    if (p == CSS_PROP_OBJECT_POSITION && v->unit == CSS_UNIT_TEXT) {
        /* each axis as Chromium computes it: a keyword its percentage, a length px, an offset from the right or the
           bottom 100% less it */
        vector<char> src, out;
        append_range(src, text_ptr(s, v->tx), v->tx.len);
        css_cenv e = { fs, env->rem, -1 };
        css_lin x, y;
        if (css_position_axes(data(src), len(src), &e, &x, &y)) {
            css_pos_text(&x, &out);
            push(out, ' ');
            css_pos_text(&y, &out);
            v->tx = text_add(s, data(out), len(out));
        }
        return;
    }
    if (p == CSS_PROP_ASPECT_RATIO) {
        /* its two numbers (num and pct, which layout reads; color 1 where auto stands with them) and its text, auto first */
        if (v->unit != CSS_UNIT_TEXT) return;
        vector<char> src;
        append_range(src, text_ptr(s, v->tx), v->tx.len);
        double r[2];
        int k = css_ratio_read(data(src), len(src), r);
        if (!k) return;
        char buf[80];
        /* a number under a millionth computes to 0, as Chromium's does */
        for (int q = 0; q < 2; q++) if (r[q] < 1e-6) r[q] = 0;
        int bn = snprintf(buf, sizeof buf, "%s%g / %g", k == 2 ? "auto " : "", r[0], r[1]);
        v->num = r[0];
        v->pct = r[1];
        v->color = k == 2;
        v->tx = text_add(s, buf, bn > 0 ? (size_t)bn : 0);
        return;
    }
    if (p == CSS_PROP_TEXT_INDENT && v->unit == CSS_UNIT_TEXT) {
        /* with keywords: its length made computed, its text the length's and then hanging and each-line; its px and its
           percentage in num and pct and its keywords (css_indent_read's) in color, which layout reads */
        vector<char> src, out;
        append_range(src, text_ptr(s, v->tx), v->tx.len);
        css_val l;
        size_t a, an;
        int k = css_indent_read(data(src), len(src), &l, &a, &an);
        if (!k) return;
        l.tx = text_add(s, data(src) + a, an);
        css_compute(s, env, p, &l, pv, cur);
        if (l.unit == CSS_UNIT_EXPR) append_range(out, text_ptr(s, l.tx), l.tx.len);
        else {
            char buf[96];
            size_t bn = css_value_text(&l, buf, sizeof buf);
            append_range(out, buf, bn);
        }
        if (k & 1) append_range(out, " hanging", 8);
        if (k & 2) append_range(out, " each-line", 10);
        v->num = l.unit == CSS_UNIT_PX || l.unit == CSS_UNIT_CALC ? l.num : 0;
        v->pct = l.unit == CSS_UNIT_PERCENT ? l.num : l.unit == CSS_UNIT_CALC ? l.pct : 0;
        v->color = (uint32_t)k;
        v->tx = text_add(s, data(out), len(out));
        return;
    }
    if (g == G_FAMILY) {
        if (v->unit != CSS_UNIT_TEXT) return;
        vector<char> t;
        append_range(t, text_ptr(s, v->tx), v->tx.len);
        if (!css_family_of(data(t), len(t), env->faces, v)) css_word_val(v, "serif");
        v->tx = css_family_text(s, data(t), len(t));    /* its text as Chromium serializes the list; its word the face */
        return;
    }
    if ((p == CSS_PROP_COUNTER_RESET || p == CSS_PROP_COUNTER_INCREMENT) && v->unit == CSS_UNIT_TEXT) {
        /* each counter with its value: a name alone is reset to 0, incremented by 1 */
        vector<char> src, out;
        append_range(src, text_ptr(s, v->tx), v->tx.len);
        size_t i = 0, st, ln, pend = 0;
        int k;
        while (css_next_part(data(src), len(src), &i, &st, &ln)) {
            if (css_is_int(data(src) + st, ln, &k)) { pend = 0; push(out, ' '); append_range(out, data(src) + st, ln); continue; }
            if (pend) append_range(out, p == CSS_PROP_COUNTER_RESET ? " 0" : " 1", 2);
            if (len(out)) push(out, ' ');
            append_range(out, data(src) + st, ln);
            pend = 1;
        }
        if (pend) append_range(out, p == CSS_PROP_COUNTER_RESET ? " 0" : " 1", 2);
        v->tx = text_add(s, data(out), len(out));
        return;
    }
    if ((p == CSS_PROP_LIST_STYLE_TYPE || p == CSS_PROP_CONTAINER_TYPE || p == CSS_PROP_CONTAINER_NAME) && v->unit == CSS_UNIT_TEXT) {
        vector<char> src, out;
        append_range(src, text_ptr(s, v->tx), v->tx.len);
        const char *t = data(src);
        size_t n = len(src), i = 0, st, ln;
        if (p == CSS_PROP_LIST_STYLE_TYPE && css_is_string(t, n)) {
            /* a string as Chromium serializes it: in double quotes, its escapes made characters */
            vector<char> sv;
            css_string_text(t, n, &sv);
            push(out, '"');
            for (size_t k = 0; k < len(sv); k++) {
                char ch = at(sv, k);
                if (ch == '"' || ch == '\\') push(out, '\\');
                push(out, ch);
            }
            push(out, '"');
        } else if (p == CSS_PROP_CONTAINER_TYPE) {
            int inl = 0;
            while (css_next_part(t, n, &i, &st, &ln)) if (css_eq_ci(t + st, ln, "inline-size")) inl = 1;
            if (inl) append_range(out, "inline-size scroll-state", 24);
            else append_range(out, "size scroll-state", 17);
        } else
            while (css_next_part(t, n, &i, &st, &ln)) { if (len(out)) push(out, ' '); append_range(out, t + st, ln); }
        v->tx = text_add(s, data(out), len(out));
        return;
    }
    if (g == G_TEXT || g == G_RADIUS) {
        if (v->unit == CSS_UNIT_TEXT) {
            if (p == CSS_PROP_FILTER || p == CSS_PROP_BACKDROP_FILTER) css_filter_colours(s, v);
            css_text_computed(s, v, fs, env->rem, color, cur[CSS_PROP_COLOR_SCHEME].color == CSS_CANVAS_DARK);
            if (p == CSS_PROP_ANIMATION_DURATION || p == CSS_PROP_ANIMATION_DELAY || p == CSS_PROP_TRANSITION_DURATION ||
                p == CSS_PROP_TRANSITION_DELAY || p == CSS_PROP_ANIMATION_TIMING_FUNCTION || p == CSS_PROP_TRANSITION_TIMING_FUNCTION)
                css_anim_computed(s, v);
        } else if (v->unit == CSS_UNIT_EM) { v->unit = CSS_UNIT_PX; v->num *= fs; }
        else if (v->unit == CSS_UNIT_REM) { v->unit = CSS_UNIT_PX; v->num *= env->rem; }
        else if (v->unit == CSS_UNIT_NUMBER) v->unit = CSS_UNIT_PX;
        else if (v->unit == CSS_UNIT_CALC) css_calc_computed(s, p, v, fs, env->rem, -1, color);
        return;
    }
    if (g == G_NUM) {
        if (v->unit == CSS_UNIT_CALC) css_calc_computed(s, p, v, fs, env->rem, -1, color);
        if (v->unit == CSS_UNIT_PERCENT) { v->unit = CSS_UNIT_NUMBER; v->num /= 100; }
        if ((p == CSS_PROP_OPACITY || p == CSS_PROP_FILL_OPACITY || p == CSS_PROP_STROKE_OPACITY || p == CSS_PROP_STOP_OPACITY) &&
            v->unit == CSS_UNIT_NUMBER) v->num = v->num < 0 ? 0 : v->num > 1 ? 1 : v->num;
        return;
    }
    if (g != G_LEN) return;
    if (p == CSS_PROP_LINE_HEIGHT) {
        if (v->unit == CSS_UNIT_EM) { v->unit = CSS_UNIT_PX; v->num *= fs; }
        else if (v->unit == CSS_UNIT_REM) { v->unit = CSS_UNIT_PX; v->num *= env->rem; }
        else if (v->unit == CSS_UNIT_PERCENT) { v->unit = CSS_UNIT_PX; v->num = fs * v->num / 100; }
        else if (v->unit == CSS_UNIT_CALC) css_calc_computed(s, p, v, fs, env->rem, fs, color);
        return;
    }
    if (v->unit == CSS_UNIT_KEYWORD && (css_word_in(v->word, "thin medium thick"))) {
        v->num = strcmp(v->word, "thin") == 0 ? 1 : strcmp(v->word, "thick") == 0 ? 5 : 3;
        v->unit = CSS_UNIT_PX;
        memset(v->word, 0, sizeof v->word);
        return;
    }
    if (v->unit == CSS_UNIT_EM) { v->unit = CSS_UNIT_PX; v->num *= fs; }
    else if (v->unit == CSS_UNIT_REM) { v->unit = CSS_UNIT_PX; v->num *= env->rem; }
    else if (v->unit == CSS_UNIT_NUMBER) { if (p != CSS_PROP_TAB_SIZE) v->unit = CSS_UNIT_PX; }
    else if (v->unit == CSS_UNIT_CALC) {
        css_calc_computed(s, p, v, fs, env->rem, -1, color);
        if (v->unit == CSS_UNIT_PX && v->num < 0 && !(css_pdefs[p].flags & F_NEG)) v->num = 0;
    }
}

/* a declaration's place in the cascade, larger winning: origin and importance with
   element-attached style above rules, then specificity, then order of appearance */
#define CSS_LAYER_LAST 8191
/* a declaration's encapsulation context (Cascade 5, 6.1), compared after its origin and importance and
   before the rest: the class of those (normal user agent, normal author, important author, important user
   agent), then, for normal declarations the outer context winning, for important ones the inner, by the
   depth of its sheet's tree (0 the document's); but the tree that the element whose style is made hosts,
   css_hosted, is the innermost, those of the slots it is assigned to being before it in the tree's order */
#define CSS_CTX_DEPTHS 16
static uint32_t css_hosted;
static uint32_t css_ctx(const css_style *s, uint32_t dc) {
    uint32_t r = s->decl[dc].rule, sh = s->rule[r].sheet;
    css_origin o = s->sheet[sh].origin;
    int imp = s->decl[dc].important;
    uint32_t oi = o == CSS_ORIGIN_USER_AGENT ? (imp ? 3u : 0u) : (imp ? 2u : 1u);
    uint32_t dp = s->sheet[sh].depth < CSS_CTX_DEPTHS - 1 ? s->sheet[sh].depth : CSS_CTX_DEPTHS - 2;
    if (css_hosted && s->sheet[sh].tree.index == css_hosted) dp = CSS_CTX_DEPTHS - 1;
    return oi << 4 | (imp ? dp : CSS_CTX_DEPTHS - 1 - dp);
}
static uint64_t css_rank(const css_style *s, uint32_t dc) {
    uint32_t r = s->decl[dc].rule;
    css_origin o = s->sheet[s->rule[r].sheet].origin;
    int imp = s->decl[dc].important;
    uint64_t cls = o == CSS_ORIGIN_USER_AGENT ? (imp ? 6 : 1) : (uint64_t)((imp ? 4 : 2) + (o == CSS_ORIGIN_INLINE));
    /* the cascade layer: the unlayered rules after every layer; for !important, the order
       reversed (Cascade 5, 6.4) */
    uint32_t ly = s->rule[r].layer;
    uint64_t lr = ly ? s->layer[ly].rank : CSS_LAYER_LAST;
    if (lr > CSS_LAYER_LAST) lr = CSS_LAYER_LAST;
    if (imp) lr = CSS_LAYER_LAST - lr;
    return cls << 61 | lr << 48 | (uint64_t)(s->rule[r].spec & 0xffffff) << 24 | (s->rule[r].order & 0xffffff);
}

static void css_decl_value(const css_style *s, uint32_t dc, css_val *v) {
    memset(v, 0, sizeof *v);
    v->unit = s->decl[dc].unit;
    v->num = s->decl[dc].num;
    v->color = s->decl[dc].color;
    v->tx = s->decl[dc].text;
    if (s->decl[dc].word && v->unit == CSS_UNIT_KEYWORD) snprintf(v->word, sizeof v->word, "%s", names_ptr(s, s->decl[dc].word));
}

/* a computed value's text, kept for the values met before: a page's values repeat, so
   most are written once (PLAN.md §11) */
typedef struct css_vtext { uint32_t used; css_unit unit; uint32_t color, word; uint64_t num, pct; amb_span text; } css_vtext;
#define CSS_VTEXT 1024

/* what a computed value records beside its value: its word's atom, its text, how it was
   found and the declaration that won */
typedef struct css_rec { uint32_t word; amb_span text; css_how how; uint32_t winner; } css_rec;

static css_rec css_value_rec(css_style *s, const css_val *v, css_how how, uint32_t winner, vector<css_vtext> *vc) {
    css_rec r;
    /* a keyword's word; and an inherited colour's currentcolor, which its children follow */
    r.word = v->unit == CSS_UNIT_KEYWORD || (v->unit == CSS_UNIT_COLOR && v->word[0]) ? names_intern(s, v->word, strlen(v->word)) : 0;
    r.how = how;
    r.winner = winner;
    if (v->unit == CSS_UNIT_TEXT || v->unit == CSS_UNIT_EXPR) { r.text = v->tx; return r; }
    uint64_t nb, pb;
    memcpy(&nb, &v->num, sizeof nb);
    memcpy(&pb, &v->pct, sizeof pb);
    uint32_t hh = ((uint32_t)(nb ^ (nb >> 29) ^ (pb * 31)) * 2654435761u) ^ (v->color * 40503u) ^ (r.word * 9973u) ^ (uint32_t)v->unit;
    size_t slot = (hh ^ (hh >> 15)) & (CSS_VTEXT - 1);
    css_vtext e = at(*vc, slot);
    if (e.used && e.unit == v->unit && e.color == v->color && e.word == r.word && e.num == nb && e.pct == pb) { r.text = e.text; return r; }
    char buf[96];
    size_t bn = css_value_text(v, buf, sizeof buf);
    r.text = text_add(s, buf, bn);
    e.used = 1;
    e.unit = v->unit;
    e.color = v->color;
    e.word = r.word;
    e.num = nb;
    e.pct = pb;
    e.text = r.text;
    (*vc)[slot] = e;
    return r;
}

static css_cval_h css_put(css_style *s, uint32_t style, css_prop p, const css_val *v, css_rec r) {
    css_cval_h h = cval_new(s);
    s->cval[h.index].style = style;
    s->cval[h.index].prop = p;
    s->cval[h.index].unit = v->unit;
    s->cval[h.index].num = v->num;
    s->cval[h.index].pct = v->pct;
    s->cval[h.index].color = v->color;
    s->cval[h.index].word = r.word;
    s->cval[h.index].text = r.text;
    s->cval[h.index].how = r.how;
    s->cval[h.index].winner = r.winner;
    return h;
}

/* ---- custom properties and var() (CSS Variables 1) ----
   An element's custom properties are its parent's, then its own declarations' (the
   cascade's winner a name). A value's var()s are replaced at computed-value time; a
   cycle of references makes every property in it invalid, and a var() of an invalid or
   missing property takes its fallback, or makes the whole value invalid. */

/* a custom property of a style: its name's atom, its value (var() replaced once state is
   2), how and by which declaration; state 0 to replace, 1 replacing, 2 done, 3 invalid */
typedef struct css_cust { uint32_t name; amb_span value; css_how how; uint32_t winner; uint8_t state, cyc; } css_cust;

static int css_subst(css_style *s, const char *t, size_t n, vector<css_cust> *cur, int depth, vector<char> *out);

/* the custom property cur[k] made computed: 1 when its value is valid */
static int css_resolve_custom(css_style *s, vector<css_cust> *cur, uint32_t k, int depth) {
    css_cust c = at(*cur, k);
    if (c.state == 2) return 1;
    if (c.state == 3) return 0;
    if (c.state == 1 || depth > 32) {
        /* a cycle: every property being replaced is in it */
        for (size_t q = 0; q < len(*cur); q++) if (at(*cur, q).state == 1) (*cur)[q].cyc = 1;
        return 0;
    }
    (*cur)[k].state = 1;
    vector<char> src, out;
    append_range(src, text_ptr(s, c.value), c.value.len);
    int ok = css_subst(s, data(src), len(src), cur, depth + 1, &out) && !at(*cur, k).cyc;
    if (ok) {
        /* trimmed, as a custom property's value is */
        size_t a = 0, b = len(out);
        while (a < b && css_ws(at(out, a))) a++;
        while (b > a && css_ws(at(out, b - 1))) b--;
        amb_span sp = text_add(s, data(out) + a, b - a);
        (*cur)[k].value = sp;
        (*cur)[k].state = 2;
    } else {
        (*cur)[k].state = 3;
        (*cur)[k].how = CSS_HOW_INITIAL;
        (*cur)[k].value = text_add(s, "", 0);
    }
    return ok;
}

/* the text t (the caller's copy, n bytes) with each var() replaced by its custom
   property's value, or by its fallback: 0 when one has neither */
static int css_subst(css_style *s, const char *t, size_t n, vector<css_cust> *cur, int depth, vector<char> *out) {
    size_t i = 0;
    if (depth > 64) return 0;
    while (i < n) {
        int at_var = i + 4 <= n && css_lower(t[i]) == 'v' && css_lower(t[i + 1]) == 'a' && css_lower(t[i + 2]) == 'r' && t[i + 3] == '(' &&
                     (i == 0 || !css_namechar(t[i - 1]));
        if (!at_var) {
            if (t[i] == '"' || t[i] == '\'') {
                size_t e = css_string_end(t, n, i);
                size_t stop = e < n ? e + 1 : n;
                append_range(out, t + i, stop - i);
                i = stop;
                continue;
            }
            push(out, t[i]);
            i++;
            continue;
        }
        size_t close = css_block_end(t, n, i + 3, '(', ')');
        if (close >= n) return 0;
        size_t a = css_skip_ws(t, close, i + 4), ne = a;
        while (ne < close && css_namechar(t[ne])) ne++;
        if (ne - a < 3 || t[a] != '-' || t[a + 1] != '-') return 0;
        uint32_t name = names_find(s, t + a, ne - a);
        size_t comma = css_skip_ws(t, close, ne);
        int has_fb = comma < close && t[comma] == ',';
        if (!has_fb && comma != close) return 0;
        int done = 0;
        for (uint32_t k = 0; name && k < (uint32_t)len(*cur) && !done; k++) {
            if (at(*cur, k).name != name) continue;
            if (css_resolve_custom(s, cur, k, depth)) {
                amb_span v = at(*cur, k).value;
                append_range(out, text_ptr(s, v), v.len);
                done = 1;
            } else k = (uint32_t)len(*cur);
        }
        if (!done) {
            if (!has_fb) return 0;
            if (!css_subst(s, t + comma + 1, close - comma - 1, cur, depth + 1, out)) return 0;
        }
        i = close + 1;
    }
    return 1;
}

/* a declared value with var() in it: replaced, then read as its declaration was (its
   shorthand's, the declaration's word); 0 when it is invalid at computed-value time */
static int css_var_value(css_style *s, uint32_t dc, css_prop p, vector<css_cust> *cur, css_val *v) {
    vector<char> src, out;
    amb_span sp = s->decl[dc].text;
    append_range(src, text_ptr(s, sp), sp.len);
    if (!css_subst(s, data(src), len(src), cur, 0, &out)) return 0;
    size_t a = 0, b = len(out);
    while (a < b && css_ws(at(out, a))) a++;
    while (b > a && css_ws(at(out, b - 1))) b--;
    char name[48];
    uint32_t w = s->decl[dc].word;
    css_prop dp = s->decl[dc].prop;     /* a flow-relative declaration's own property, which p is the physical one of */
    if (w) snprintf(name, sizeof name, "%.*s", (int)names_len(s, w), names_ptr(s, w));
    else snprintf(name, sizeof name, "%s", css_pname(dp));
    css_items it;
    if (b == a || !css_expand(name, strlen(name), data(out) + a, b - a, &it)) return 0;
    for (int k = 0; k < it.n; k++) {
        css_item x = it.it[k];
        if (x.prop != p && x.prop != dp) continue;
        *v = x.v;
        if (v->unit == CSS_UNIT_TEXT || v->unit == CSS_UNIT_CALC) {
            if (x.mine) v->tx = text_add(s, it.buf + x.ts, x.tn);
            else v->tx = text_add(s, data(out) + a + x.ts, x.tn);
        }
        return 1;
    }
    return 0;
}

/* what each property is to the cascade, made once: inherited, its initial value
   currentcolor, a border's width (its style the property 4 on) */
enum { CSS_PF_INH = 1, CSS_PF_CC = 2, CSS_PF_BW = 4 };
static uint8_t css_pf[CSS_NPROPS];

/* the order values are computed in: color-scheme (the scheme the colours are taken in),
   font-family, the font's weight, style and orientation (whose units ch and vi are of),
   then font-size (the em of the others, whose defaults the family reads) and line-height
   (their lh), then color (their currentcolor), position and float before display (which
   they blockify), the border and outline styles before their widths (none makes a width 0) */
static int css_order[CSS_NPROPS];
static void css_order_make(void) {
    css_ready = 1;
    for (int p = 0; p < CSS_NPROPS; p++) css_name_put(css_pdefs[p].name, p + 1);
    for (int p = 0; p < CSS_NLOGICAL; p++) css_name_put(css_ldefs[p].name, CSS_LFIRST + p + 1);
    for (int i = 0; i < CSS_NSHORTS; i++) css_name_put(css_shorts[i].name, -(i + 1));
    for (int p = 0; p < CSS_NPROPS; p++) {
        int k = 0;
        size_t i = 0, n = css_pdefs[p].words ? strlen(css_pdefs[p].words) : 0;
        while (i < n) {
            size_t b = i;
            while (i < n && css_pdefs[p].words[i] != ' ') i++;
            if (k < CSS_MAXKW) {
                css_kwh[p][k] = css_hash_ci(css_pdefs[p].words + b, i - b);
                css_kwo[p][k] = (uint16_t)b;
                css_kwl[p][k] = (uint8_t)(i - b);
            }
            k++;
            i++;
        }
        css_kwn[p] = (uint8_t)(k > CSS_MAXKW ? CSS_MAXKW + 1 : k);
    }
    static const int first[] = { CSS_PROP_COLOR_SCHEME, CSS_PROP_FONT_FAMILY, CSS_PROP_FONT_WEIGHT, CSS_PROP_FONT_STYLE, CSS_PROP_WRITING_MODE,
                                 CSS_PROP_TEXT_ORIENTATION, CSS_PROP_FONT_SIZE, CSS_PROP_LINE_HEIGHT, CSS_PROP_COLOR, CSS_PROP_POSITION,
                                 CSS_PROP_FLOAT, CSS_PROP_DISPLAY,
                                 CSS_PROP_BORDER_TOP_STYLE, CSS_PROP_BORDER_RIGHT_STYLE, CSS_PROP_BORDER_BOTTOM_STYLE,
                                 CSS_PROP_BORDER_LEFT_STYLE, CSS_PROP_OUTLINE_STYLE };
    int n = 0, nf = (int)(sizeof first / sizeof first[0]);
    for (int i = 0; i < nf; i++) css_order[n++] = first[i];
    for (int p = 0; p < CSS_NPROPS; p++) {
        int seen = 0;
        for (int i = 0; i < nf; i++) if (first[i] == p) seen = 1;
        if (!seen) css_order[n++] = p;
    }
    for (int p = 0; p < CSS_NPROPS; p++)
        css_pf[p] = (uint8_t)((css_pdefs[p].inh ? CSS_PF_INH : 0) | (css_init_cc((css_prop)p) ? CSS_PF_CC : 0) |
                              (p >= CSS_PROP_BORDER_TOP_WIDTH && p <= CSS_PROP_BORDER_LEFT_WIDTH ? CSS_PF_BW : 0));
}

/* display blockified (CSS Display 3, 2.7): a float's, an absolutely positioned box's, the
   root's, a flex or grid item's. Its num 2 records that it was inline-level (Chromium's
   IsOriginalDisplayInlineType): layout has a positioned one's static position by it */
static void css_blockify(css_val *v) {
    if (v->unit != CSS_UNIT_KEYWORD) return;
    const char *w = v->word;
    int inl = strncmp(w, "inline", 6) == 0;
    if (strcmp(w, "inline-table") == 0) css_word_val(v, "table");
    else if (strcmp(w, "inline-flex") == 0) css_word_val(v, "flex");
    else if (strcmp(w, "inline-grid") == 0) css_word_val(v, "grid");
    else if (strcmp(w, "-webkit-inline-box") == 0) { css_word_val(v, "-webkit-box"); inl = 1; }
    else if (strcmp(w, "inline") == 0 || strcmp(w, "inline-block") == 0 || strncmp(w, "table-", 6) == 0) css_word_val(v, "block");
    if (inl) v->num = 2;
}

/* the per-style arrays the cascade keeps: values, what they record, custom properties;
   each parent style's template (tmpl_of: its index from 1 in tv and tr); where each
   style's font size came from (fsx: CSS_FS_*), which its children's read; and whether the
   box its elements' children are laid out in is a flex or grid container (lflex: its own
   display's, or under display: contents its parent style's -- a style is made under one
   parent style, so it is the style's), which blockifies them */
typedef struct css_styles { vector<uint32_t> first; vector<css_cust> cpool; vector<uint32_t> cfirst; vector<uint32_t> ccount;
                            vector<uint32_t> tmpl_of; vector<css_val> tv; vector<css_rec> tr; vector<uint8_t> fsx; vector<uint8_t> lflex; } css_styles;
/* a font size's origin, as Chromium's FontDescription keeps it: the absolute keyword it
   is (its column + 1; 0 for another), whether it is absolute (a length that is not
   relative to the parent's size, or relative to an absolute one), whether its family is
   monospace alone. The root's parent's: medium */
enum { CSS_FS_KW = 0x0f, CSS_FS_ABS = 0x10, CSS_FS_MONO = 0x20, CSS_FS_MEDIUM = 4 };

/* a style's value of p (its cvals from c0), or the initial one under no style, and its record */
static void css_val_of(const css_style *s, uint32_t c0, css_prop p, const css_val *initial, css_val *v) {
    if (!c0) { *v = initial[p]; return; }
    uint32_t c = c0 + (uint32_t)p;
    memset(v, 0, sizeof *v);
    v->unit = s->cval[c].unit;
    v->num = s->cval[c].num;
    v->pct = s->cval[c].pct;
    v->color = s->cval[c].color;
    v->tx = s->cval[c].text;
    if (v->unit == CSS_UNIT_KEYWORD || (v->unit == CSS_UNIT_COLOR && names_len(s, s->cval[c].word)))
        snprintf(v->word, sizeof v->word, "%.*s", (int)names_len(s, s->cval[c].word), names_ptr(s, s->cval[c].word));
}
static css_rec css_rec_of(const css_style *s, uint32_t c) {
    css_rec r;
    r.word = s->cval[c].word;
    r.text = s->cval[c].text;
    r.how = s->cval[c].how;
    r.winner = s->cval[c].winner;
    return r;
}
static void css_par_of(const css_style *s, uint32_t c0, const css_val *initial, css_par *pv) {
    pv->fs = c0 ? s->cval[c0 + CSS_PROP_FONT_SIZE].num : initial[CSS_PROP_FONT_SIZE].num;
    pv->weight = c0 ? s->cval[c0 + CSS_PROP_FONT_WEIGHT].num : initial[CSS_PROP_FONT_WEIGHT].num;
    pv->color = c0 ? s->cval[c0 + CSS_PROP_COLOR].color : initial[CSS_PROP_COLOR].color;
}

static int css_word_is(const css_val *v, const char *w) { return v->unit == CSS_UNIT_KEYWORD && v->word[0] == w[0] && strcmp(v->word, w) == 0; }
/* a writing-mode value's mode (CSS_WM_*): tb and tb-rl, SVG 1.1's, vertical-rl's */
static int css_wm_of(const css_val *v) {
    if (v->unit != CSS_UNIT_KEYWORD) return CSS_WM_HTB;
    if (css_word_is(v, "vertical-rl") || css_word_is(v, "tb") || css_word_is(v, "tb-rl")) return CSS_WM_VRL;
    if (css_word_is(v, "vertical-lr")) return CSS_WM_VLR;
    if (css_word_is(v, "sideways-rl")) return CSS_WM_SRL;
    if (css_word_is(v, "sideways-lr")) return CSS_WM_SLR;
    return CSS_WM_HTB;
}

/* ---- the fonts units are of, asked (css_uf_px) ---- */

/* the font of a style and its lines' height in px (-1: line-height: normal), from its computed values: those at c0, or
   vals where there are none there; *vert whether its writing mode is vertical */
static void css_uf_font(const css_style *s, uint32_t c0, const css_val *vals, css_fontof *f, double *lh, int *vert) {
    static const int props[7] = { CSS_PROP_FONT_FAMILY, CSS_PROP_FONT_SIZE, CSS_PROP_FONT_WEIGHT, CSS_PROP_FONT_STYLE, CSS_PROP_WRITING_MODE,
                                  CSS_PROP_TEXT_ORIENTATION, CSS_PROP_LINE_HEIGHT };
    css_val v[7];
    for (int k = 0; k < 7; k++) css_val_of(s, c0, (css_prop)props[k], vals, &v[k]);
    memset(f, 0, sizeof *f);
    memcpy(f->fam, v[0].word, sizeof f->fam);
    f->size = v[1].num;
    f->weight = v[2].num;
    f->italic = v[3].unit == CSS_UNIT_KEYWORD && !css_word_is(&v[3], "normal");
    int wm = css_wm_of(&v[4]);
    f->upright = (wm == CSS_WM_VRL || wm == CSS_WM_VLR) && css_word_is(&v[5], "upright");
    *lh = v[6].unit == CSS_UNIT_NUMBER ? v[6].num * f->size : v[6].unit == CSS_UNIT_PX ? v[6].num : -1;
    *vert = wm != CSS_WM_HTB;
}
/* what the value read last wanted and had not been asked (css_uf_want), asked: 1 when there was any, so that the value is
   read again. The element's own values are at self0, or self where it is 0; its parent's at par0 and the root's at root0,
   initial where there are none */
static int css_uf_ask(const css_style *s, const net_loader *net, uint32_t self0, const css_val *self, uint32_t par0, uint32_t root0,
                      const css_val *initial) {
    uint32_t want = css_uf_want;
    if (!want) return 0;
    css_uf_want = 0;
    for (int k = 0; k < CSS_UF_N; k++) {
        if (!(want & (9u << k)) && !(k == CSS_UF_OWN && (want & 64))) continue;
        css_fontof f;
        double lh;
        int vert;
        css_uf_font(s, k == CSS_UF_OWN ? self0 : k == CSS_UF_PARENT ? par0 : root0, k == CSS_UF_OWN ? self : initial, &f, &lh, &vert);
        if (k == CSS_UF_OWN) css_uf_vert = vert;
        if (want & (8u << k)) { css_uf[k].lh = lh; css_uf[k].line = 1; }
        if (!(want & (1u << k))) continue;
        css_measures m;
        if (!css_uf_fn || !css_uf_fn(s, net, &f, &m)) css_uf_guess(f.size, &m);
        css_uf[k].m = m;
        css_uf[k].font = 1;
    }
    return 1;
}
/* a style is made, the root element's when is_root, or (on 0) no more */
static void css_uf_start(int on, int is_root) {
    css_uf_on = on ? 1 + is_root : 0;
    css_uf_prop = CSS_PROP_CUSTOM;
    css_uf_vert = -1;
    css_uf_want = 0;
    for (int k = 0; k < (is_root ? CSS_UF_N : CSS_UF_ROOT); k++) css_uf[k].font = css_uf[k].line = 0;
}
/* the fonts of a root element not yet made, or of another document's, are none that was asked */
static void css_uf_new_root(void) { css_uf[CSS_UF_ROOT].font = css_uf[CSS_UF_ROOT].line = 0; }

int css_element_length(const css_style *s, uint32_t c0, uint32_t root0, const char *t, size_t n, double basis, double *out) {
    css_cenv e = { css_font_px, css_font_px, basis };
    css_lin l;
    int ok;
    if (c0) {
        e.em = s->cval[c0 + CSS_PROP_FONT_SIZE].num;
        if (root0) e.rem = s->cval[root0 + CSS_PROP_FONT_SIZE].num;
        css_uf_start(1, 0);
        css_uf_new_root();
    }
    double w = css_cqw, h = css_cqh;
    css_cqw = CSS_VIEWPORT_W;
    css_cqh = CSS_VIEWPORT_H;
    do {
        size_t i = 0;
        ok = css_calc_value(t, n, &i, &e, 0, &l) && css_skip_ws(t, n, i) == n && (l.kind == CSS_CK_LEN || l.kind == CSS_CK_NUM) && !l.open;
    } while (c0 && css_uf_ask(s, 0, c0, 0, 0, root0 ? root0 : c0, 0));
    css_cqw = w;
    css_cqh = h;
    if (c0) {
        css_uf_start(0, 0);
        css_uf_new_root();
    }
    if (ok) *out = l.kind == CSS_CK_NUM ? l.num : l.px;
    return ok;
}

/* a border width made computed by its style: 0 under none or hidden, else a whole px (a
   thin one 1); an outline's is only snapped */
static void css_snap_width(css_val *v, const css_val *style, int border) {
    if (border && (css_word_is(style, "none") || css_word_is(style, "hidden"))) { v->unit = CSS_UNIT_PX; v->num = 0; return; }
    if (v->unit == CSS_UNIT_PX && v->num > 0 && v->num < 1) v->num = 1;
    else if (v->unit == CSS_UNIT_PX && v->num >= 1) v->num = (double)(long)v->num;
}

/* display blockified where the element's position, float, root or parent ask it; then the
   legacy line clamp's (CSS Overflow 4, 4.2): a -webkit-box or -webkit-inline-box whose
   -webkit-box-orient is vertical and whose -webkit-line-clamp is a number computes to
   flow-root or inline-block, as Chromium's does. Its num 1 records that the old box was
   specified (Chromium's IsSpecifiedDisplayWebkitBox): layout clamps such a box alone, not
   one specified flow-root */
static int css_display_fix(css_val *v, const css_val *out, int pflex, int is_root) {
    pflex = pflex && !is_root;
    css_val b = *v;
    if (is_root && css_word_is(v, "contents")) css_word_val(v, "block");
    if (is_root || pflex || !css_word_is(&out[CSS_PROP_FLOAT], "none") || css_word_is(&out[CSS_PROP_POSITION], "absolute") ||
        css_word_is(&out[CSS_PROP_POSITION], "fixed")) css_blockify(v);
    int box = css_word_is(v, "-webkit-box"), ibox = css_word_is(v, "-webkit-inline-box");
    if ((box || ibox) && css_word_is(&out[CSS_PROP_WEBKIT_BOX_ORIENT], "vertical") &&
        out[CSS_PROP_WEBKIT_LINE_CLAMP].unit == CSS_UNIT_NUMBER) {
        css_word_val(v, box ? "flow-root" : "inline-block");
        v->num = 1;
    }
    return strcmp(b.word, v->word) != 0;
}

/* the template of a parent style ps (0: none, the root's): the values an element under it
   takes before its own declarations -- an inherited property's the parent's, any other's
   its initial value -- with what each records. Made once a parent style */
static uint32_t css_template(css_style *s, css_styles *ss, uint32_t ps, const css_val *initial, const css_rec *irec, vector<css_vtext> *vc) {
    if (ps < len(ss->tmpl_of) && at(ss->tmpl_of, ps)) return at(ss->tmpl_of, ps);
    if (ps >= len(ss->tmpl_of)) resize(&ss->tmpl_of, (size_t)ps + 1);
    uint32_t ti = (uint32_t)(len(ss->tv) / CSS_NPROPS) + 1;
    uint32_t pc0 = ps ? at(ss->first, ps) : 0;
    css_val pcolor;
    css_val_of(s, pc0, CSS_PROP_COLOR, initial, &pcolor);
    int pflex = ps && ps < len(ss->lflex) ? at(ss->lflex, ps) : 0;
    css_val out[CSS_NPROPS];
    css_rec rec[CSS_NPROPS];
    for (int k = 0; k < CSS_NPROPS; k++) {
        if ((css_pf[k] & CSS_PF_INH) && ps) {
            css_val_of(s, pc0, (css_prop)k, initial, &out[k]);
            rec[k] = css_rec_of(s, pc0 + (uint32_t)k);
            rec[k].how = CSS_HOW_INHERITED;
            rec[k].winner = 0;
            continue;
        }
        out[k] = initial[k];
        rec[k] = irec[k];
    }
    for (int k = 0; k < CSS_NPROPS; k++) {
        int fix = 0;
        if ((css_pf[k] & CSS_PF_CC) && (!(css_pf[k] & CSS_PF_INH) || !ps || strcmp(out[k].word, "currentcolor") == 0)) {
            out[k].color = pcolor.color;
            if (css_pf[k] & CSS_PF_INH) memcpy(out[k].word, "currentcolor", 13);
            fix = 1;
        }
        if (css_pf[k] & CSS_PF_BW) { css_snap_width(&out[k], &out[k + 4], 1); fix = 1; }
        if (k == CSS_PROP_DISPLAY) fix = css_display_fix(&out[k], out, pflex, ps == 0);
        if (fix) rec[k] = css_value_rec(s, &out[k], CSS_HOW_INITIAL, 0, vc);
    }
    for (int k = 0; k < CSS_NPROPS; k++) { push(ss->tv, out[k]); push(ss->tr, rec[k]); }
    ss->tmpl_of[ps] = ti;
    return ti;
}

/* whether a size is relative to the parent's, as Blink has it (ConvertFontSize): larger and smaller, a percentage, and one
   length in a font's or a line's unit, the root's too, but rem; a math function is not (measured) */
static int css_size_relative(const css_style *s, const css_val *v) {
    if (v->unit == CSS_UNIT_KEYWORD || v->unit == CSS_UNIT_EM || v->unit == CSS_UNIT_PERCENT) return 1;
    if (v->unit != CSS_UNIT_CALC || !(v->ck & CSS_CK_LIT)) return 0;
    const char *t = text_ptr(s, v->tx);
    double x;
    size_t n = v->tx.len, a = css_skip_ws(t, n, 0), used = css_number(t + a, n - a, &x), e = a + used;
    while (e < n && css_is_alpha(t[e])) e++;
    int u = css_mu_of(t + a + used, e - a - used);
    return u > 0 && !css_u_view(u) && !css_u_box(u);
}

/* an element's font size: its winning declaration's (w), made computed as any value is,
   or its parent's; then Chromium's rule for a family that is monospace alone
   (FontBuilder's CheckForGenericFamilyChange): when the element's is and its parent's
   is not, or the reverse, a size that is not absolute takes the other default -- a
   keyword's from its table, another scaled by the fixed default over the standard one.
   A size that rule changes, which no declaration of its own gave, is recorded as its
   family's declaration gave it (the reasoner's derived values read the declared ones).
   *fso: the size's origin, for the element's children */
static void css_font_size(css_style *s, const css_env *env, uint32_t w, uint32_t wfam, vector<css_cust> *cust, uint32_t pc0,
                          const css_val *initial, const css_par *pv, uint8_t pfso, int is_root, css_val *out, css_rec *rec,
                          vector<css_vtext> *vc, uint8_t *fso) {
    css_prop p = CSS_PROP_FONT_SIZE;
    int mono = css_word_is(&out[CSS_PROP_FONT_FAMILY], "monospace"), pmono = (pfso & CSS_FS_MONO) != 0;
    uint8_t o = (uint8_t)(pfso & (CSS_FS_KW | CSS_FS_ABS));
    css_val v = out[p];
    css_how how = CSS_HOW_INHERITED;
    if (w) {
        css_decl_value(s, w, &v);
        int valid = v.unit != CSS_UNIT_VAR || css_var_value(s, w, p, cust, &v);
        int unset = !valid || css_is_word(&v, "unset") || css_is_word(&v, "revert") || css_is_word(&v, "revert-layer");
        if ((css_is_word(&v, "inherit") || unset) && !is_root) { css_val_of(s, pc0, p, initial, &v); how = CSS_HOW_INHERITED; }
        else if (css_is_word(&v, "inherit") || unset || css_is_word(&v, "initial")) {
            v = initial[p];
            v.num = css_size_at(3, mono ? CSS_FIXED_PX : css_font_px);
            o = CSS_FS_MEDIUM;
            how = CSS_HOW_INITIAL;
        } else {
            int k = v.unit == CSS_UNIT_KEYWORD ? css_size_column(v.word) : -1;
            if (k >= 0) o = (uint8_t)(k + 1);
            else if (css_size_relative(s, &v)) o = (uint8_t)(pfso & CSS_FS_ABS);
            else o = CSS_FS_ABS;
            css_compute(s, env, p, &v, pv, out);
            how = CSS_HOW_DECLARED;
        }
    }
    int changed = 0;
    if (!(o & CSS_FS_ABS) && mono != pmono) {
        int kw = o & CSS_FS_KW;
        v.num = kw ? css_size_at(kw - 1, mono ? CSS_FIXED_PX : css_font_px) :
                pmono ? v.num * css_font_px / CSS_FIXED_PX : v.num * CSS_FIXED_PX / css_font_px;
        changed = 1;
    }
    *fso = (uint8_t)(o | (mono ? CSS_FS_MONO : 0));
    if (!w && !changed) return;
    if (!w) { w = wfam; how = CSS_HOW_DECLARED; }
    out[p] = v;
    rec[p] = css_value_rec(s, &v, how, w, vc);
    if (p == CSS_PROP_FONT_FAMILY && v.tx.len) rec[p].text = v.tx;
}

/* the tree of the sheet the declaration dc is in: a shadow root, 0 the document */
static uint32_t css_decl_tree(const css_style *s, uint32_t dc) { return s->sheet[s->rule[s->decl[dc].rule].sheet].tree.index; }
/* the value declaration dc gives property p of an element (its parent's values pv, its
   own computed so far out): var() substituted, a CSS-wide keyword taken, computed, a
   border's width snapped; how it came */
static css_how css_decl_computed(css_style *s, const css_env *env, css_prop p, uint32_t dc, vector<css_cust> *cust, uint32_t pc0,
                                 const css_val *initial, const css_par *pv, css_val *out, int is_root, css_val *v) {
    css_how how;
    css_decl_value(s, dc, v);
    int valid = v->unit != CSS_UNIT_VAR || css_var_value(s, dc, p, cust, v);
    int unset = !valid || css_is_word(v, "unset") || css_is_word(v, "revert") || css_is_word(v, "revert-layer");
    int inherit = css_is_word(v, "inherit") || (unset && (css_pf[p] & CSS_PF_INH));
    int initial_kw = css_is_word(v, "initial") || (unset && !(css_pf[p] & CSS_PF_INH));
    if (inherit && !is_root) { css_val_of(s, pc0, p, initial, v); how = CSS_HOW_INHERITED; }
    else if (inherit || initial_kw) { *v = initial[p]; how = CSS_HOW_INITIAL; }
    else {
        css_compute(s, env, p, v, pv, out);
        how = CSS_HOW_DECLARED;
        /* a value that may name what a sheet's @keyframes or @counter-style gives keeps, in its num, the tree it was
           declared in, whose names those are (CSS Scoping 1, 3.4 and 3.5); it is inherited with it */
        if (p == CSS_PROP_LIST_STYLE_TYPE || p == CSS_PROP_CONTENT || p == CSS_PROP_ANIMATION_NAME) v->num = css_decl_tree(s, dc);
    }
    if (how == CSS_HOW_INITIAL && (css_pf[p] & CSS_PF_CC)) v->color = out[CSS_PROP_COLOR].color;
    if (css_pf[p] & CSS_PF_BW) { if (v->unit == CSS_UNIT_KEYWORD) css_compute(s, env, p, v, pv, out); css_snap_width(v, &out[p + 4], 1); }
    if (p == CSS_PROP_OUTLINE_WIDTH) { if (v->unit == CSS_UNIT_KEYWORD) css_compute(s, env, p, v, pv, out); css_snap_width(v, 0, 0); }
    /* border-spacing's lengths as Blink keeps them, a short each (RoundForImpreciseConversion): a hundredth added and
       the px truncated, one past a short's range 0 (measured: 2.7px is 2px, 3.99px 4px, 40000px 0px) */
    if ((p == CSS_PROP_WEBKIT_BORDER_HORIZONTAL_SPACING || p == CSS_PROP_WEBKIT_BORDER_VERTICAL_SPACING) && v->unit == CSS_UNIT_PX) {
        /* (a billionth more: the number as this module reads it, digit by digit, may fall a bit short of Blink's) */
        double x = v->num + 0.01 + 1e-9;
        v->num = x > 32767 ? 0 : floor(x);
    }
    return how;
}

/* ---- animations at rest (CSS Animations 1, Web Animations 1, CSS Easing 2) ---- */

/* the time a page is drawn at rest at, ms after it was loaded: what the shell's scripts
   run to (src/shell/main.c, SCRIPT_HORIZON); each animation is evaluated then */
#define CSS_REST_MS 10000.0

/* a cubic Bézier easing's output at x (its x solved for t: Newton's steps, then halving);
   past 0 and 1 the line its end's tangent makes (CSS Easing 2, 3.1) */
static double css_bezier(double x1, double y1, double x2, double y2, double x) {
    if (x <= 0) return (x1 > 0 ? y1 / x1 : x2 > 0 ? y2 / x2 : 0) * x;
    if (x >= 1) return 1 + (x2 < 1 ? (y2 - 1) / (x2 - 1) : x1 < 1 ? (y1 - 1) / (x1 - 1) : 0) * (x - 1);
    double cx = 3 * x1, bx = 3 * (x2 - x1) - cx, ax = 1 - cx - bx;
    double cy = 3 * y1, by = 3 * (y2 - y1) - cy, ay = 1 - cy - by;
    double t = x;
    for (int i = 0; i < 8; i++) {
        double e = ((ax * t + bx) * t + cx) * t - x;
        if (fabs(e) < 1e-7) return ((ay * t + by) * t + cy) * t;
        double d = (3 * ax * t + 2 * bx) * t + cx;
        if (fabs(d) < 1e-6) break;
        t -= e / d;
    }
    double lo = 0, hi = 1;
    t = x;
    for (int i = 0; i < 64; i++) {
        double xt = ((ax * t + bx) * t + cx) * t;
        if (fabs(xt - x) < 1e-7) break;
        if (xt < x) lo = t;
        else hi = t;
        t = (lo + hi) / 2;
    }
    return ((ay * t + by) * t + cy) * t;
}

/* an easing function's output at x (its text s): the keywords, cubic-bezier(), steps()
   and its positions, linear() and its stops (CSS Easing 2) */
static double css_ease_at(const char *s, size_t n, double x) {
    if (n == 0 || css_eq_ci(s, n, "linear")) return x;
    if (css_eq_ci(s, n, "ease")) return css_bezier(0.25, 0.1, 0.25, 1, x);
    if (css_eq_ci(s, n, "ease-in")) return css_bezier(0.42, 0, 1, 1, x);
    if (css_eq_ci(s, n, "ease-out")) return css_bezier(0, 0, 0.58, 1, x);
    if (css_eq_ci(s, n, "ease-in-out")) return css_bezier(0.42, 0, 0.58, 1, x);
    /* steps: their count; their position: 0 jump-end, 1 jump-start, 2 jump-none, 3 jump-both */
    int steps = 0, pos = 0;
    if (css_eq_ci(s, n, "step-start")) { steps = 1; pos = 1; }
    else if (css_eq_ci(s, n, "step-end")) steps = 1;
    size_t open = 0;
    while (open < n && s[open] != '(') open++;
    const char *a = s + (open < n ? open + 1 : n);
    size_t an = open + 2 <= n ? n - open - 2 : 0, j = 0, xs, xl;
    if (!steps && open < n && css_eq_ci(s, open, "cubic-bezier")) {
        double v[4] = { 0, 0, 1, 1 };
        int k = 0;
        while (k < 4 && css_next_part(a, an, &j, &xs, &xl)) { css_number(a + xs, xl, &v[k]); k++; }
        return css_bezier(v[0], v[1], v[2], v[3], x);
    }
    if (!steps && open < n && css_eq_ci(s, open, "steps")) {
        double c = 1;
        if (css_next_part(a, an, &j, &xs, &xl)) css_number(a + xs, xl, &c);
        steps = c < 1 ? 1 : (int)c;
        if (css_next_part(a, an, &j, &xs, &xl)) {
            const char *q = a + xs;
            if (css_eq_ci(q, xl, "jump-start") || css_eq_ci(q, xl, "start")) pos = 1;
            else if (css_eq_ci(q, xl, "jump-none")) pos = 2;
            else if (css_eq_ci(q, xl, "jump-both")) pos = 3;
        }
    }
    if (steps) {
        double step = floor(x * steps);
        if (pos == 1 || pos == 3) step += 1;
        int jumps = steps + (pos == 3) - (pos == 2);
        if (x >= 0 && step < 0) step = 0;
        if (x <= 1 && step > jumps) step = jumps;
        return jumps > 0 ? step / jumps : 0;
    }
    if (open < n && css_eq_ci(s, open, "linear")) {
        /* its stops: an output each, at the input given, or spread evenly between those given */
        double out[64], in[64];
        int given[64], m = 0;
        size_t b = 0;
        while (b <= an && m < 62) {
            size_t e = css_comma(a, an, b);
            size_t k = 0, ps, pl;
            int nums = 0, pcts = 0;
            double o = 0, p1 = 0, p2 = 0;
            while (css_next_part(a + b, e - b, &k, &ps, &pl)) {
                double v;
                css_number(a + b + ps, pl, &v);
                if (!nums) { o = v; nums = 1; }
                else if (!pcts) { p1 = v / 100; pcts = 1; }
                else { p2 = v / 100; pcts = 2; }
            }
            out[m] = o; in[m] = p1; given[m] = pcts > 0; m++;
            if (pcts == 2) { out[m] = o; in[m] = p2; given[m] = 1; m++; }
            if (e >= an) break;
            b = e + 1;
        }
        if (m < 2) return x;
        if (!given[0]) { in[0] = 0; given[0] = 1; }
        if (!given[m - 1]) { in[m - 1] = 1; given[m - 1] = 1; }
        double hi = in[0];
        for (int k = 1; k < m; k++) if (given[k]) { if (in[k] < hi) in[k] = hi; hi = in[k]; }
        for (int k = 1; k < m; k++) {
            if (given[k]) continue;
            int e = k;
            while (!given[e]) e++;
            for (int q = k; q < e; q++) in[q] = in[k - 1] + (in[e] - in[k - 1]) * (q - k + 1) / (e - k + 1);
            k = e;
        }
        if (x <= in[0]) return out[0];
        for (int k = 1; k < m; k++)
            if (x <= in[k]) return in[k] > in[k - 1] ? out[k - 1] + (out[k] - out[k - 1]) * (x - in[k - 1]) / (in[k] - in[k - 1]) : out[k];
        return out[m - 1];
    }
    return x;
}

/* the i-th item of a comma-separated list, trimmed (the list repeated as far as it must
   be): its start and length */
static void css_list_nth(const char *s, size_t n, size_t i, size_t *st, size_t *ln) {
    size_t count = 1, a = 0, c;
    while ((c = css_comma(s, n, a)) < n) { count++; a = c + 1; }
    i %= count;
    a = 0;
    for (size_t k = 0; k < i; k++) a = css_comma(s, n, a) + 1;
    size_t b = css_comma(s, n, a), sa = css_skip_ws(s, b, a), sb = b;
    while (sb > sa && css_ws(s[sb - 1])) sb--;
    *st = sa;
    *ln = sb - sa;
}

/* an animation's iteration progress at time t (ms from its start): its duration D, delay
   d, iteration count it (INFINITY for infinite), direction (0 normal, 1 reverse, 2
   alternate, 3 alternate-reverse) and fill (1 backwards, 2 forwards, both 3); 0 when it
   has no effect then (Web Animations 1, 4.8 to 4.10) */
static int css_anim_progress(double t, double D, double d, double it, int dir, int fill, double *out) {
    double ad = D <= 0 || it <= 0 ? 0 : it == INFINITY ? INFINITY : D * it;
    double end = d + ad > 0 ? d + ad : 0;
    double bab = fmax(fmin(d, end), 0), aab = fmax(fmin(d + ad, end), 0);
    int phase = t < bab ? 0 : t >= aab ? 2 : 1;
    double act;
    if (phase == 0) { if (!(fill & 1)) return 0; act = fmax(t - d, 0); }
    else if (phase == 2) { if (!(fill & 2)) return 0; act = fmax(fmin(t - d, ad), 0); }
    else act = t - d;
    double op = D <= 0 ? (phase == 0 ? 0 : it) : act / D;
    double sip = 0;
    if (op != INFINITY) {
        sip = op - floor(op);
        if (sip == 0 && phase != 0 && act == ad && it != 0) sip = 1;
    }
    double ci = phase == 2 && it == INFINITY ? 0 : sip == 1 ? floor(op) - 1 : floor(op);
    int fwd = dir != 1;
    if (dir >= 2) fwd = fmod(ci + (dir == 3), 2) == 0;
    *out = fwd ? sip : 1 - sip;
    return 1;
}

/* the tree an element's animation-name names @keyframes of: its winner w's; an inherited one's, that of the parent's
   value, whose values are at pc0 */
static uint32_t css_anim_tree(const css_style *s, uint32_t w, uint32_t pc0) {
    css_val v;
    css_decl_value(s, w, &v);
    return css_is_word(&v, "inherit") && pc0 ? (uint32_t)s->cval[pc0 + CSS_PROP_ANIMATION_NAME].num : css_decl_tree(s, w);
}
/* the @keyframes an animation's name names: of those so named in the tree tree's sheets, the
   one in the cascade layer that comes last (the unlayered after every layer), the last of
   them in the sheets' order (CSS Animations 1, 4; Cascade 5, 6.4.3) */
static uint32_t css_find_keyframes(const css_style *s, uint32_t tree, const char *nm, size_t nl) {
    uint32_t best = 0;
    uint64_t bk = 0;
    for (uint32_t k = 1; k < s->keyframes_len; k++) {
        if (!s->keyframes[k].live || s->sheet[s->keyframes[k].sheet].tree.index != tree) continue;
        amb_span sp = s->keyframes[k].name;
        if (sp.len != nl || memcmp(text_ptr(s, sp), nm, nl) != 0) continue;
        uint32_t ly = s->keyframes[k].layer;
        uint64_t lr = ly ? s->layer[ly].rank : CSS_LAYER_LAST;
        uint64_t key = lr << 32 | k;
        if (key >= bk) { bk = key; best = k; }
    }
    return best;
}

/* the text of an element's animation longhand p: its winner's (var() substituted,
   inherit the parent's, the other CSS-wide keywords its initial value's) */
static void css_list_text(css_style *s, css_prop p, uint32_t w, vector<css_cust> *cust, uint32_t pc0, const css_val *initial,
                          int is_root, vector<char> *out) {
    css_val v = initial[p];
    if (w) {
        css_decl_value(s, w, &v);
        if (v.unit == CSS_UNIT_VAR && !css_var_value(s, w, p, cust, &v)) v = initial[p];
        if (css_is_word(&v, "inherit") && !is_root) css_val_of(s, pc0, p, initial, &v);
        else if (css_is_global(&v)) v = initial[p];
    }
    clear(*out);
    if (v.unit == CSS_UNIT_TEXT || v.unit == CSS_UNIT_EXPR) append_range(*out, text_ptr(s, v.tx), v.tx.len);
    else {
        char buf[96];
        size_t bn = css_value_text(&v, buf, sizeof buf);
        append_range(*out, buf, bn);
    }
}

/* a longhand an animation leaves alone in its keyframes: the animations' and the
   transitions' own (a keyframe's animation-timing-function is its easing) */
static int css_anim_own(css_prop p) { return p >= CSS_PROP_ANIMATION_NAME && p <= CSS_PROP_TRANSITION_BEHAVIOR; }

/* of an animation's keyframes kr (rules, by place), the two that property p's value (a
   custom property's, cname its name) at progress x lies between and the progress between them, eased (CSS Animations 1, 4;
   Web Animations 1, 5.3): each place's last declaration of p; at places 0 and 1 the
   element's own value (0) when no keyframe there gives one; a stretch eased by its first
   keyframe's animation-timing-function, else by the animation's (ease) */
static void css_anim_prop(const css_style *s, const vector<uint32_t> *kr, css_prop p, uint32_t cname, double x, const char *ease, size_t en,
                          uint32_t *k0, uint32_t *k1, double *f) {
    double off[66];
    uint32_t dec[66], er[66];
    int m = 0;
    for (size_t q = 0; q < len(*kr) && m < 64; q++) {
        uint32_t r = at(*kr, q), last = 0;
        for (uint32_t dc = s->rule[r].first_decl; dc; dc = s->decl[dc].next)
            if (s->decl[dc].prop == p && !s->decl[dc].important && (!cname || s->decl[dc].word == cname)) last = dc;
        if (!last) continue;
        double o = s->rule[r].offset;
        if (m && off[m - 1] == o) { dec[m - 1] = last; er[m - 1] = r; continue; }
        off[m] = o; dec[m] = last; er[m] = r; m++;
    }
    if (m == 0 || off[0] > 0) {
        for (int q = m; q > 0; q--) { off[q] = off[q - 1]; dec[q] = dec[q - 1]; er[q] = er[q - 1]; }
        off[0] = 0; dec[0] = 0; er[0] = 0; m++;
    }
    if (off[m - 1] < 1) { off[m] = 1; dec[m] = 0; er[m] = 0; m++; }
    int i = 0;
    if (x >= 1) i = m - 2;
    else if (x >= 0) while (i + 2 < m && off[i + 1] <= x) i++;
    double a = off[i], b = off[i + 1];
    double local = b > a ? (x - a) / (b - a) : 1;
    /* the stretch's easing */
    const char *et = ease;
    size_t etn = en;
    vector<char> kease;
    uint32_t tdc = 0;
    if (er[i]) {
        for (uint32_t dc = s->rule[er[i]].first_decl; dc; dc = s->decl[dc].next)
            if (s->decl[dc].prop == CSS_PROP_ANIMATION_TIMING_FUNCTION) tdc = dc;
    }
    if (tdc) append_range(kease, text_ptr(s, s->decl[tdc].text), s->decl[tdc].text.len);
    if (len(kease)) {
        size_t st, ln;
        css_list_nth(data(kease), len(kease), 0, &st, &ln);
        et = data(kease) + st;
        etn = ln;
    }
    *f = local == 0 ? 0 : local == 1 ? 1 : css_ease_at(et, etn, local);
    *k0 = dec[i];
    *k1 = dec[i + 1];
}

/* an element's animations at the page's rest time (CSS Animations 1): for each property a
   keyframe of one of them gives, the declarations its value lies between (0 for the
   element's own value) and the eased progress between them, in ak0, ak1 and af, with aon
   set; a later animation of the list over an earlier one. A property an !important
   declaration gives is left alone: animations come under the important declarations and
   over every other (Cascade 5, 6.1) */
static void css_anim_custom(css_style *s, const vector<uint32_t> *kr, uint32_t name, double x, const char *ease, size_t en,
                            vector<css_cust> *cust, double pem, double rem);
static void css_animate(css_style *s, const uint32_t *win, vector<css_cust> *cust, uint32_t pc0, const css_val *initial, int is_root,
                        double pem, double rem, uint32_t *ak0, uint32_t *ak1, double *af, uint8_t *aon) {
    vector<char> names, durs, eases, dels, its, dirs, fills, plays;
    css_list_text(s, CSS_PROP_ANIMATION_NAME, win[CSS_PROP_ANIMATION_NAME], cust, pc0, initial, is_root, &names);
    css_list_text(s, CSS_PROP_ANIMATION_DURATION, win[CSS_PROP_ANIMATION_DURATION], cust, pc0, initial, is_root, &durs);
    css_list_text(s, CSS_PROP_ANIMATION_TIMING_FUNCTION, win[CSS_PROP_ANIMATION_TIMING_FUNCTION], cust, pc0, initial, is_root, &eases);
    css_list_text(s, CSS_PROP_ANIMATION_DELAY, win[CSS_PROP_ANIMATION_DELAY], cust, pc0, initial, is_root, &dels);
    css_list_text(s, CSS_PROP_ANIMATION_ITERATION_COUNT, win[CSS_PROP_ANIMATION_ITERATION_COUNT], cust, pc0, initial, is_root, &its);
    css_list_text(s, CSS_PROP_ANIMATION_DIRECTION, win[CSS_PROP_ANIMATION_DIRECTION], cust, pc0, initial, is_root, &dirs);
    css_list_text(s, CSS_PROP_ANIMATION_FILL_MODE, win[CSS_PROP_ANIMATION_FILL_MODE], cust, pc0, initial, is_root, &fills);
    css_list_text(s, CSS_PROP_ANIMATION_PLAY_STATE, win[CSS_PROP_ANIMATION_PLAY_STATE], cust, pc0, initial, is_root, &plays);
    size_t count = 1, a = 0, c;
    uint32_t tree = css_anim_tree(s, win[CSS_PROP_ANIMATION_NAME], is_root ? 0 : pc0);
    while ((c = css_comma(data(names), len(names), a)) < len(names)) { count++; a = c + 1; }
    for (size_t i = 0; i < count; i++) {
        size_t st, ln;
        css_list_nth(data(names), len(names), i, &st, &ln);
        vector<char> nm;
        append_range(nm, data(names) + st, ln);
        if (css_eq_ci(data(nm), len(nm), "none")) continue;
        size_t ns = 0, nl = len(nm);
        if (css_is_string(data(nm), nl)) { ns = 1; nl -= 2; }
        uint32_t kf = css_find_keyframes(s, tree, data(nm) + ns, nl);
        if (!kf) continue;
        double D = 0, d = 0, itc = 1, x;
        int dir = 0, fill = 0, paused = 0;
        css_list_nth(data(durs), len(durs), i, &st, &ln);
        if (!css_time_ms(data(durs) + st, ln, &D)) D = 0;
        css_list_nth(data(dels), len(dels), i, &st, &ln);
        if (!css_time_ms(data(dels) + st, ln, &d)) d = 0;
        css_list_nth(data(its), len(its), i, &st, &ln);
        if (css_eq_ci(data(its) + st, ln, "infinite")) itc = INFINITY;
        else if (css_number(data(its) + st, ln, &x) == ln && x >= 0) itc = x;
        css_list_nth(data(dirs), len(dirs), i, &st, &ln);
        if (css_eq_ci(data(dirs) + st, ln, "reverse")) dir = 1;
        else if (css_eq_ci(data(dirs) + st, ln, "alternate")) dir = 2;
        else if (css_eq_ci(data(dirs) + st, ln, "alternate-reverse")) dir = 3;
        css_list_nth(data(fills), len(fills), i, &st, &ln);
        if (css_eq_ci(data(fills) + st, ln, "backwards")) fill = 1;
        else if (css_eq_ci(data(fills) + st, ln, "forwards")) fill = 2;
        else if (css_eq_ci(data(fills) + st, ln, "both")) fill = 3;
        css_list_nth(data(plays), len(plays), i, &st, &ln);
        paused = css_eq_ci(data(plays) + st, ln, "paused");
        vector<char> ease;
        css_list_nth(data(eases), len(eases), i, &st, &ln);
        append_range(ease, data(eases) + st, ln);
        double prog;
        /* a paused animation stays at its start */
        if (!css_anim_progress(paused ? 0 : CSS_REST_MS, D, d, itc, dir, fill, &prog)) continue;
        /* its keyframes, by their places (the sheets' order among equals) */
        vector<uint32_t> kr;
        for (uint32_t r = 1; r < s->rule_len; r++) {
            if (!s->rule[r].live || s->rule[r].keyframes != kf) continue;
            push(kr, r);
            size_t q = len(kr) - 1;
            while (q > 0 && s->rule[at(kr, q - 1)].offset > s->rule[r].offset) { kr[q] = at(kr, q - 1); q--; }
            kr[q] = r;
        }
        uint8_t seen[CSS_NPROPS];
        memset(seen, 0, sizeof seen);
        for (size_t q = 0; q < len(kr); q++)
            for (uint32_t dc = s->rule[at(kr, q)].first_decl; dc; dc = s->decl[dc].next) {
                css_prop p = s->decl[dc].prop;
                if (p >= CSS_NPROPS || seen[p] || s->decl[dc].important || p == CSS_PROP_CUSTOM || css_anim_own(p)) continue;
                seen[p] = 1;
                if (win[p] && s->decl[win[p]].important) continue;
                css_anim_prop(s, &kr, p, 0, prog, data(ease), len(ease), &ak0[p], &ak1[p], &af[p]);
                aon[p] = 1;
            }
        /* its custom properties: a registered one's ends mixed by its syntax where they pair
           up, the rest discrete (the first value until halfway) */
        vector<uint32_t> cseen;
        for (size_t q = 0; q < len(kr); q++)
            for (uint32_t dc = s->rule[at(kr, q)].first_decl; dc; dc = s->decl[dc].next) {
                if (s->decl[dc].prop != CSS_PROP_CUSTOM || s->decl[dc].important) continue;
                uint32_t name = s->decl[dc].word;
                int done = 0;
                for (size_t z = 0; z < len(cseen) && !done; z++) done = at(cseen, z) == name;
                if (done) continue;
                push(cseen, name);
                css_anim_custom(s, &kr, name, prog, data(ease), len(ease), cust, pem, rem);
            }
    }
}

/* two colours mixed at f, premultiplied (CSS Color 4, 12.3) */
static uint32_t css_mix_rgba(uint32_t a, uint32_t b, double f) {
    double aa = (a & 0xff) / 255.0, ba = (b & 0xff) / 255.0, al = aa + (ba - aa) * f;
    if (al <= 0) return 0;
    if (al > 1) al = 1;
    uint32_t out = 0;
    for (int sh = 24; sh >= 8; sh -= 8) {
        double ca = (a >> sh & 0xff) * aa, cb = (b >> sh & 0xff) * ba, v = (ca + (cb - ca) * f) / al;
        out |= (uint32_t)(v < 0 ? 0 : v > 255 ? 255 : v + 0.5) << sh;
    }
    return out | (uint32_t)(al * 255 + 0.5);
}

/* a value's text broken into its tokens: numbers (with their units) and the rest
   (names, punctuation), each a token; white space between them kept */
typedef struct css_tok { size_t s, n, u; int num; double v; } css_tok;
static void css_tokens(const char *t, size_t n, vector<css_tok> *out) {
    size_t i = 0;
    while (i < n) {
        css_tok k;
        memset(&k, 0, sizeof k);
        k.s = i;
        double x;
        int start = i == 0 || !(css_namechar(t[i - 1]) || t[i - 1] == '#');
        size_t used = start && (css_is_digit(t[i]) || t[i] == '.' || t[i] == '-' || t[i] == '+') ? css_number(t + i, n - i, &x) : 0;
        if (used) {
            size_t e = i + used;
            while (e < n && (css_is_alpha(t[e]) || t[e] == '%')) e++;
            k.num = 1;
            k.v = x;
            k.u = i + used;
            k.n = e - i;
        } else if (css_namechar(t[i]) || t[i] == '#') {
            size_t e = i;
            while (e < n && (css_namechar(t[e]) || t[e] == '#')) e++;
            k.n = e - i;
        } else k.n = 1;
        push(out, k);
        i += k.n;
    }
}

/* an angle's degrees, by its unit (t its text, its unit from u) */
static int css_tok_angle(const char *t, const css_tok *k, double *deg) {
    const char *u = t + k->u;
    size_t un = k->s + k->n - k->u;
    if (css_eq_ci(u, un, "deg")) *deg = k->v;
    else if (css_eq_ci(u, un, "rad")) *deg = k->v * 180 / M_PI;
    else if (css_eq_ci(u, un, "turn")) *deg = k->v * 360;
    else if (css_eq_ci(u, un, "grad")) *deg = k->v * 0.9;
    else return 0;
    return 1;
}

/* two values kept as text (transforms, shadows, filters, ...) interpolated at f where
   their tokens pair up: the same names and punctuation, numbers with the same unit (angles
   in degrees, a unitless 0 as the other's unit); 1 when they did, the text in out */
static int css_interp_tokens(const char *a, size_t an, const char *b, size_t bn, double f, vector<char> *out) {
    vector<css_tok> ta, tb;
    css_tokens(a, an, &ta);
    css_tokens(b, bn, &tb);
    /* white space is not a token that must pair: the tokens with it dropped */
    vector<css_tok> xa, xb;
    for (size_t i = 0; i < len(ta); i++) if (!(at(ta, i).n == 1 && !at(ta, i).num && css_ws(a[at(ta, i).s]))) push(xa, at(ta, i));
    for (size_t i = 0; i < len(tb); i++) if (!(at(tb, i).n == 1 && !at(tb, i).num && css_ws(b[at(tb, i).s]))) push(xb, at(tb, i));
    if (len(xa) != len(xb)) return 0;
    for (size_t i = 0; i < len(xa); i++) {
        css_tok p = at(xa, i), q = at(xb, i);
        if (p.num != q.num) return 0;
        if (!p.num) {
            if (p.n != q.n || !css_bytes_eq(a + p.s, b + q.s, p.n, 1)) return 0;
            continue;
        }
        size_t pu = p.s + p.n - p.u, qu = q.s + q.n - q.u;
        double d1, d2;
        if (pu == qu && css_bytes_eq(a + p.u, b + q.u, pu, 1)) continue;
        if (css_tok_angle(a, &p, &d1) && css_tok_angle(b, &q, &d2)) continue;
        if ((pu == 0 && p.v == 0) || (qu == 0 && q.v == 0)) continue;
        return 0;
    }
    /* a's text, its numbers mixed */
    size_t j = 0;
    for (size_t i = 0; i < len(ta); i++) {
        css_tok p = at(ta, i);
        if (!p.num) { append_range(*out, a + p.s, p.n); continue; }
        while (j < len(xb) && !at(xb, j).num) j++;
        css_tok q = at(xb, j);
        j++;
        double d1, d2;
        char buf[64];
        int bn2;
        if (css_tok_angle(a, &p, &d1) && css_tok_angle(b, &q, &d2)) bn2 = snprintf(buf, sizeof buf, "%gdeg", d1 + (d2 - d1) * f);
        else {
            /* the unit: a's, or b's when a's number is a bare 0 */
            const char *u = a + p.u;
            size_t un = p.s + p.n - p.u;
            if (un == 0) { u = b + q.u; un = q.s + q.n - q.u; }
            bn2 = snprintf(buf, sizeof buf, "%g%.*s", p.v + (q.v - p.v) * f, (int)un, u);
        }
        if (bn2 > 0) append_range(*out, buf, (size_t)bn2);
    }
    return 1;
}

/* the identity of a transform's functions (CSS Transforms 1, 9): each function's values
   those that leave a box as it is, to stand for none beside them */
static void css_identity_fns(const char *t, size_t n, vector<char> *out) {
    size_t i = 0, pa, pl;
    while (css_next_part(t, n, &i, &pa, &pl)) {
        const char *fn = t + pa;
        size_t open = 0;
        while (open < pl && fn[open] != '(') open++;
        if (len(*out)) push(*out, ' ');
        append_range(*out, fn, open);
        push(*out, '(');
        size_t j = 0, xa, xl;
        int k = 0;
        const char *args = fn + open + 1;
        size_t al = open + 2 <= pl ? pl - open - 2 : 0;
        int scale = open >= 5 && css_bytes_eq(fn, "scale", 5, 1);
        int matrix = open >= 6 && css_bytes_eq(fn, "matrix", 6, 1), m3 = open == 8;
        while (css_next_part(args, al, &j, &xa, &xl)) {
            if (k) append_range(*out, ", ", 2);
            const char *v = "0";
            if (scale) v = "1";
            else if (matrix && !m3 && (k == 0 || k == 3)) v = "1";
            else if (matrix && m3 && k % 5 == 0) v = "1";
            else if (css_bytes_eq(fn, "rotate3d", 8, 1) && open == 8 && k < 3) {
                /* rotate3d's axis kept, its angle 0 */
                append_range(*out, args + xa, xl);
                k++;
                continue;
            }
            append_range(*out, v, strlen(v));
            k++;
        }
        push(*out, ')');
    }
}

/* two computed values of property p mixed at f (CSS Values 4, 3; Web Animations 1, 5.3):
   lengths, numbers and percentages along a line (a length and a percentage as their
   calc()); colours premultiplied; values kept as text token by token where they pair up
   (none the identity of a transform's functions); visibility visible while either end
   is; the rest discrete, the first value until halfway */
static void css_interp(css_style *s, css_prop p, const css_val *a, const css_val *b, double f, css_val *out) {
    if (f == 0) { *out = *a; return; }
    if (f == 1) { *out = *b; return; }
    css_unit ua = a->unit, ub = b->unit;
    int la = ua == CSS_UNIT_PX || ua == CSS_UNIT_PERCENT || ua == CSS_UNIT_CALC, lb = ub == CSS_UNIT_PX || ub == CSS_UNIT_PERCENT || ub == CSS_UNIT_CALC;
    if (ua == ub && (ua == CSS_UNIT_PX || ua == CSS_UNIT_NUMBER || ua == CSS_UNIT_PERCENT)) {
        *out = *a;
        out->num = a->num + (b->num - a->num) * f;
        if (css_pdefs[p].flags & F_INT) out->num = floor(out->num + 0.5);
        return;
    }
    if (la && lb) {
        double pxa = ua == CSS_UNIT_PERCENT ? 0 : a->num, pca = ua == CSS_UNIT_PERCENT ? a->num : ua == CSS_UNIT_CALC ? a->pct : 0;
        double pxb = ub == CSS_UNIT_PERCENT ? 0 : b->num, pcb = ub == CSS_UNIT_PERCENT ? b->num : ub == CSS_UNIT_CALC ? b->pct : 0;
        memset(out, 0, sizeof *out);
        out->unit = CSS_UNIT_CALC;
        out->num = pxa + (pxb - pxa) * f;
        out->pct = pca + (pcb - pca) * f;
        return;
    }
    if (ua == CSS_UNIT_COLOR && ub == CSS_UNIT_COLOR) {
        *out = *a;
        out->color = css_mix_rgba(a->color, b->color, f);
        return;
    }
    if (p == CSS_PROP_VISIBILITY && (css_is_word(a, "visible") || css_is_word(b, "visible"))) {
        *out = css_is_word(a, "visible") ? *a : *b;
        return;
    }
    if ((ua == CSS_UNIT_TEXT || css_is_word(a, "none")) && (ub == CSS_UNIT_TEXT || css_is_word(b, "none")) && css_pdefs[p].gram == G_TEXT) {
        vector<char> ta, tb, mixed;
        if (ua == CSS_UNIT_TEXT) append_range(ta, text_ptr(s, a->tx), a->tx.len);
        if (ub == CSS_UNIT_TEXT) append_range(tb, text_ptr(s, b->tx), b->tx.len);
        int fns = p == CSS_PROP_TRANSFORM || p == CSS_PROP_FILTER || p == CSS_PROP_BACKDROP_FILTER;
        if (ua != CSS_UNIT_TEXT && fns) css_identity_fns(data(tb), len(tb), &ta);
        if (ub != CSS_UNIT_TEXT && fns) css_identity_fns(data(ta), len(ta), &tb);
        if (len(ta) && len(tb) && css_interp_tokens(data(ta), len(ta), data(tb), len(tb), f, &mixed)) {
            memset(out, 0, sizeof *out);
            out->unit = CSS_UNIT_TEXT;
            out->tx = text_add(s, data(mixed), len(mixed));
            return;
        }
    }
    *out = f < 0.5 ? *a : *b;
}

/* ---- registered custom properties (@property, CSS Properties and Values 1) ---- */

static int css_absolutize(const char *t, size_t n, double em, double rem, uint32_t cur, int dark, vector<char> *out);

/* what a registered property's value is computed against: the element's em and rem, its
   colour, its scheme */
typedef struct css_senv { double em, rem; uint32_t cur; int dark; } css_senv;

static int css_is_relative_unit(const char *u, size_t un) {
    int k = css_mu_of(u, un);
    return k > 0 && css_mu_kind(k) == CSS_K_LEN && css_mu_scale(k) == 0;
}

/* a value of one type of a registered property's syntax (its name, without its angle
   brackets) is part p: 1 when it is, its computed text then appended to out when out is
   given (lengths px, colours rgb(), angles deg, times s, numbers as numbers) */
static int css_syntax_type(const char *ty, size_t tn, const char *p, size_t pn, const css_senv *e, vector<char> *out) {
    css_val v;
    double x;
    char buf[96];
    int bn = 0;
    if (css_eq_ci(ty, tn, "length") || css_eq_ci(ty, tn, "length-percentage")) {
        int lp = tn > 6;
        if (!css_parse_val(p, pn, &v)) return 0;
        int ok = v.unit == CSS_UNIT_PX || v.unit == CSS_UNIT_EM || v.unit == CSS_UNIT_REM || (v.unit == CSS_UNIT_NUMBER && v.num == 0) ||
                 (v.unit == CSS_UNIT_CALC && (lp ? (v.ck & (CSS_CK_LEN | CSS_CK_PCT)) != 0 : (v.ck & ~(uint32_t)CSS_CK_LIT) == CSS_CK_LEN)) || (lp && v.unit == CSS_UNIT_PERCENT);
        if (!ok) return 0;
        if (!out) return 1;
        if (v.unit == CSS_UNIT_NUMBER) bn = snprintf(buf, sizeof buf, "0px");
        else if (v.unit == CSS_UNIT_PX) bn = snprintf(buf, sizeof buf, "%gpx", v.num);
        else if (v.unit == CSS_UNIT_EM) bn = snprintf(buf, sizeof buf, "%gpx", v.num * e->em);
        else if (v.unit == CSS_UNIT_REM) bn = snprintf(buf, sizeof buf, "%gpx", v.num * e->rem);
        else if (v.unit == CSS_UNIT_PERCENT) bn = snprintf(buf, sizeof buf, "%g%%", v.num);
        else { css_absolutize(p, pn, e->em, e->rem, e->cur, e->dark, out); return 1; }
        if (bn > 0) append_range(*out, buf, (size_t)bn);
        return 1;
    }
    if (css_eq_ci(ty, tn, "number") || css_eq_ci(ty, tn, "integer")) {
        if (css_number(p, pn, &x) != pn) return 0;
        if (tn == 7 && x != floor(x)) return 0;
        if (out) { bn = snprintf(buf, sizeof buf, "%g", x); if (bn > 0) append_range(*out, buf, (size_t)bn); }
        return 1;
    }
    if (css_eq_ci(ty, tn, "percentage")) {
        size_t used = css_number(p, pn, &x);
        if (!used || used + 1 != pn || p[used] != '%') return 0;
        if (out) { bn = snprintf(buf, sizeof buf, "%g%%", x); if (bn > 0) append_range(*out, buf, (size_t)bn); }
        return 1;
    }
    if (css_eq_ci(ty, tn, "color")) {
        if (!css_is_color(p, pn)) return 0;
        if (!out) return 1;
        /* currentcolor is its own computed value here (the element's colour is taken where it is used) */
        if (css_eq_ci(p, pn, "currentcolor")) { append_range(*out, "currentcolor", 12); return 1; }
        vector<char> t;
        uint32_t c = 0;
        css_absolutize(p, pn, e->em, e->rem, e->cur, e->dark, &t);
        if (!css_parse_color(data(t), len(t), &c)) { append_range(*out, p, pn); return 1; }
        memset(&v, 0, sizeof v);
        v.unit = CSS_UNIT_COLOR;
        v.color = c;
        size_t cn = css_value_text(&v, buf, sizeof buf);
        append_range(*out, buf, cn);
        return 1;
    }
    if (css_eq_ci(ty, tn, "angle")) {
        if (!css_is_angle(p, pn)) return 0;
        if (!out) return 1;
        size_t used = css_number(p, pn, &x);
        const char *u = p + used;
        size_t un = pn - used;
        if (css_eq_ci(u, un, "rad")) x = x * 180 / M_PI;
        else if (css_eq_ci(u, un, "turn")) x *= 360;
        else if (css_eq_ci(u, un, "grad")) x *= 0.9;
        bn = snprintf(buf, sizeof buf, "%gdeg", x);
        if (bn > 0) append_range(*out, buf, (size_t)bn);
        return 1;
    }
    if (css_eq_ci(ty, tn, "time")) {
        if (!css_time_ms(p, pn, &x)) return 0;
        if (out) { bn = snprintf(buf, sizeof buf, "%gs", x / 1000); if (bn > 0) append_range(*out, buf, (size_t)bn); }
        return 1;
    }
    int ok = 0;
    if (css_eq_ci(ty, tn, "resolution")) {
        size_t used = css_number(p, pn, &x);
        ok = used && used < pn && (css_eq_ci(p + used, pn - used, "dpi") || css_eq_ci(p + used, pn - used, "dpcm") ||
                                   css_eq_ci(p + used, pn - used, "dppx") || css_eq_ci(p + used, pn - used, "x"));
    } else if (css_eq_ci(ty, tn, "custom-ident")) {
        ok = css_is_ident(p, pn) && !css_eq_ci(p, pn, "default") && !css_eq_ci(p, pn, "initial") && !css_eq_ci(p, pn, "inherit") &&
             !css_eq_ci(p, pn, "unset") && !css_eq_ci(p, pn, "revert") && !css_eq_ci(p, pn, "revert-layer");
    } else if (css_eq_ci(ty, tn, "string")) ok = css_is_string(p, pn);
    else if (css_eq_ci(ty, tn, "url")) ok = css_is_fn(p, pn, "url");
    else if (css_eq_ci(ty, tn, "image")) ok = css_is_image(p, pn);
    else if (css_eq_ci(ty, tn, "transform-function")) {
        size_t i = 0, st, ln;
        int parts = 0;
        while (css_next_part(p, pn, &i, &st, &ln)) parts++;
        ok = parts == 1 && css_is_transform(p, pn);
    } else if (css_eq_ci(ty, tn, "transform-list")) ok = css_is_transform(p, pn);
    if (ok && out) css_absolutize(p, pn, e->em, e->rem, e->cur, e->dark, out);
    return ok;
}

/* a registered property's syntax (the text of its string) is valid: * alone, or its
   components (a type in angle brackets that this reads, with + or # after it but for
   transform-list, or an identifier) with | between them */
static int css_syntax_ok(const char *syn, size_t sn) {
    static const char *const types = "length number percentage length-percentage color image url integer angle time resolution "
                                     "transform-function transform-list custom-ident string";
    size_t a = css_skip_ws(syn, sn, 0), z = sn;
    while (z > a && css_ws(syn[z - 1])) z--;
    if (z - a == 1 && syn[a] == '*') return 1;
    while (a < z) {
        size_t b = a;
        while (b < z && syn[b] != '|') b++;
        size_t ca = css_skip_ws(syn, b, a), cb = b;
        while (cb > ca && css_ws(syn[cb - 1])) cb--;
        if (cb == ca) return 0;
        if (syn[cb - 1] == '+' || syn[cb - 1] == '#') cb--;
        if (syn[ca] == '<') {
            if (cb - ca < 3 || syn[cb - 1] != '>' || cb - ca - 2 >= 24) return 0;
            char w[24];
            for (size_t k = 0; k < cb - ca - 2; k++) w[k] = css_lower(syn[ca + 1 + k]);
            w[cb - ca - 2] = 0;
            if (!css_word_in(w, types)) return 0;
            if (strcmp(w, "transform-list") == 0 && cb < b && (syn[cb] == '+' || syn[cb] == '#')) return 0;
        } else if (!css_is_ident(syn + ca, cb - ca)) return 0;
        if (b >= z) break;
        a = b + 1;
    }
    return 1;
}

/* a registered property's value v (its var()s replaced) against its syntax syn: 1 when a
   component of it takes v (a type, its + list or its # list, or the identifier itself);
   the value computed into out when out is given; * takes any value, as it is */
static int css_syntax_match(const char *syn, size_t sn, const char *v, size_t vn, const css_senv *e, vector<char> *out) {
    size_t va = css_skip_ws(v, vn, 0), vz = vn;
    while (vz > va && css_ws(v[vz - 1])) vz--;
    const char *x = v + va;
    size_t xn = vz - va;
    size_t a = css_skip_ws(syn, sn, 0), z = sn;
    while (z > a && css_ws(syn[z - 1])) z--;
    if (z - a == 1 && syn[a] == '*') { if (out) append_range(*out, x, xn); return 1; }
    if (xn == 0) return 0;
    while (a < z) {
        size_t b = a;
        while (b < z && syn[b] != '|') b++;
        size_t ca = css_skip_ws(syn, b, a), cb = b;
        while (cb > ca && css_ws(syn[cb - 1])) cb--;
        char mult = cb > ca && (syn[cb - 1] == '+' || syn[cb - 1] == '#') ? syn[cb - 1] : 0;
        if (mult) cb--;
        vector<char> got;
        int ok = 0;
        if (cb > ca && syn[ca] == '<' && syn[cb - 1] == '>') {
            const char *ty = syn + ca + 1;
            size_t tn = cb - ca - 2;
            if (!mult) ok = css_syntax_type(ty, tn, x, xn, e, out ? &got : 0);
            else if (mult == '+') {
                size_t st[CSS_MAXPARTS], ln[CSS_MAXPARTS];
                size_t k = css_parts(x, xn, st, ln, CSS_MAXPARTS);
                ok = k > 0;
                for (size_t j = 0; j < k && ok; j++) {
                    if (j && out) push(got, ' ');
                    ok = css_syntax_type(ty, tn, x + st[j], ln[j], e, out ? &got : 0);
                }
            } else {
                size_t p = 0;
                ok = 1;
                int first = 1;
                while (p <= xn && ok) {
                    size_t q = css_comma(x, xn, p), pa = css_skip_ws(x, q, p), pb = q;
                    while (pb > pa && css_ws(x[pb - 1])) pb--;
                    if (!first && out) append_range(got, ", ", 2);
                    first = 0;
                    ok = pb > pa && css_syntax_type(ty, tn, x + pa, pb - pa, e, out ? &got : 0);
                    if (q >= xn) break;
                    p = q + 1;
                }
            }
        } else if (!mult && cb - ca == xn && memcmp(syn + ca, x, xn) == 0) {
            ok = 1;
            if (out) append_range(got, x, xn);
        }
        if (ok) {
            if (out) append_range(*out, data(got), len(got));
            return 1;
        }
        if (b >= z) break;
        a = b + 1;
    }
    return 0;
}

/* the registration of a custom property (its name's atom) that holds: the last of those
   for it; 0 when it is not registered */
static uint32_t css_regprop_of(const css_style *s, uint32_t name) {
    uint32_t best = 0;
    for (uint32_t r = 1; name && r < s->regprop_len; r++)
        if (s->regprop[r].live && s->regprop[r].name == name) best = r;
    return best;
}

/* an @property rule (CSS Properties and Values 1, 3): its name (a custom property's) and
   its descriptors: syntax (a string this reads), inherits (true or false), initial-value
   (which the syntax must take, computationally independent: no font- or viewport-relative
   length, no var(), no currentcolor; it may be left out for *). A rule without them, or
   with one this does not take, is dropped */
static int css_property_rule(css_style *s, const css_pctx *cx, const char *pre, size_t pn, const char *blk, size_t bn) {
    size_t a = css_skip_ws(pre, pn, 0), b = pn;
    while (b > a && css_ws(pre[b - 1])) b--;
    if (b - a < 3 || pre[a] != '-' || pre[a + 1] != '-' || !css_is_ident(pre + a, b - a)) return 0;
    long sy0 = -1, sy1 = -1, iv0 = -1, iv1 = -1;
    int inh = -1;
    size_t i = 0;
    while (i < bn) {
        /* a descriptor: its name, then its value up to the next semicolon outside a string */
        size_t e = i;
        while (e < bn && blk[e] != ';') {
            if (blk[e] == '"' || blk[e] == '\'') { e = css_string_end(blk, bn, e); if (e >= bn) break; }
            else if (blk[e] == '(') { e = css_block_end(blk, bn, e, '(', ')'); if (e >= bn) break; }
            e++;
        }
        if (e > bn) e = bn;
        size_t colon = i;
        while (colon < e && blk[colon] != ':') colon++;
        if (colon < e) {
            size_t na = css_skip_ws(blk, colon, i), nb = colon;
            while (nb > na && css_ws(blk[nb - 1])) nb--;
            size_t va = css_skip_ws(blk, e, colon + 1), vb = e;
            while (vb > va && css_ws(blk[vb - 1])) vb--;
            if (css_eq_ci(blk + na, nb - na, "syntax") && vb - va >= 2 && css_is_string(blk + va, vb - va)) { sy0 = (long)va + 1; sy1 = (long)vb - 1; }
            else if (css_eq_ci(blk + na, nb - na, "inherits")) inh = css_eq_ci(blk + va, vb - va, "true") ? 1 : css_eq_ci(blk + va, vb - va, "false") ? 0 : -2;
            else if (css_eq_ci(blk + na, nb - na, "initial-value")) { iv0 = (long)va; iv1 = (long)vb; }
        }
        i = e + 1;
    }
    if (sy0 < 0 || inh < 0 || !css_syntax_ok(blk + sy0, (size_t)(sy1 - sy0))) return 0;
    const char *syn = blk + sy0;
    size_t sn = (size_t)(sy1 - sy0);
    int universal = sn == 1 && syn[0] == '*';
    vector<char> init;
    if (iv0 < 0) { if (!universal) return 0; }
    else {
        const char *iv = blk + iv0;
        size_t ivn = (size_t)(iv1 - iv0);
        /* computationally independent: no relative length, var(), env() or currentcolor */
        vector<css_tok> tk;
        css_tokens(iv, ivn, &tk);
        for (size_t k = 0; k < len(tk); k++) {
            css_tok t = at(tk, k);
            if (t.num && css_is_relative_unit(iv + t.u, t.s + t.n - t.u)) return 0;
            if (!t.num && (css_eq_ci(iv + t.s, t.n, "var") || css_eq_ci(iv + t.s, t.n, "env") || css_eq_ci(iv + t.s, t.n, "currentcolor"))) return 0;
        }
        css_senv e0 = { 16, 16, 0x000000ff, 0 };
        if (!css_syntax_match(syn, sn, iv, ivn, &e0, &init)) return 0;
    }
    css_regprop_h h = regprop_new(s);
    s->regprop[h.index].name = names_intern(s, pre + a, b - a);
    s->regprop[h.index].syntax = text_add(s, syn, sn);
    s->regprop[h.index].inherits = inh == 1;
    s->regprop[h.index].initial = text_add(s, data(init), len(init));
    s->regprop[h.index].sheet = cx->sheet;
    return 1;
}

/* custom property name's value at progress x of an animation (its keyframes kr): its two
   ends (a keyframe's declaration, its var()s replaced, or the element's own value) mixed
   at the eased progress when it is registered and its syntax takes both (computed
   against the parent's font size: an em in an end is the parent's), else the first until
   halfway; how animated, the keyframe its winner. An important declaration of it keeps it */
static void css_anim_custom(css_style *s, const vector<uint32_t> *kr, uint32_t name, double x, const char *ease, size_t en,
                            vector<css_cust> *cust, double pem, double rem) {
    size_t q = 0;
    while (q < len(*cust) && at(*cust, q).name != name) q++;
    if (q < len(*cust) && at(*cust, q).winner && s->decl[at(*cust, q).winner].important) return;
    uint32_t k0, k1;
    double f;
    css_anim_prop(s, kr, CSS_PROP_CUSTOM, name, x, ease, en, &k0, &k1, &f);
    vector<char> t0, t1;
    for (int e = 0; e < 2; e++) {
        uint32_t k = e ? k1 : k0;
        vector<char> *dst = e ? &t1 : &t0;
        if (k) {
            vector<char> src;
            amb_span sp = s->decl[k].text;
            append_range(src, text_ptr(s, sp), sp.len);
            if (!css_subst(s, data(src), len(src), cust, 0, dst)) clear(*dst);
        } else if (q < len(*cust) && at(*cust, q).state == 2) {
            amb_span sp = at(*cust, q).value;
            append_range(*dst, text_ptr(s, sp), sp.len);
        }
    }
    vector<char> res;
    uint32_t r = css_regprop_of(s, name);
    int mixed = 0;
    if (r && f > 0 && f < 1) {
        css_uf_prop = CSS_PROP_FONT_SIZE;
        vector<char> sy, c0, c1;
        append_range(sy, text_ptr(s, s->regprop[r].syntax), s->regprop[r].syntax.len);
        css_senv e0 = { pem, rem, 0x000000ff, 0 };
        if (css_syntax_match(data(sy), len(sy), data(t0), len(t0), &e0, &c0) && css_syntax_match(data(sy), len(sy), data(t1), len(t1), &e0, &c1))
            mixed = css_interp_tokens(data(c0), len(c0), data(c1), len(c1), f, &res);
    }
    if (!mixed) {
        if (f < 0.5) append_range(res, data(t0), len(t0));
        else append_range(res, data(t1), len(t1));
    }
    css_cust c;
    memset(&c, 0, sizeof c);
    c.name = name;
    c.value = text_add(s, data(res), len(res));
    c.how = CSS_HOW_ANIMATED;
    c.winner = f >= 0.5 ? (k1 ? k1 : k0) : (k0 ? k0 : k1);
    c.state = len(res) ? 2 : 3;
    if (q < len(*cust)) (*cust)[q] = c;
    else push(*cust, c);
}

/* an element's registered custom properties (cust) as the cascade leaves them (CSS
   Properties and Values 1, 2.4): one of its own (declared, or an animation's) whose
   syntax does not take its value is invalid at computed-value time, the property then
   unset; one the element has none of, or an unset one, its parent's when it inherits,
   else its initial value; initial its initial value. The parent's are pf to pf + pn of
   the styles' pool */
static void css_register_customs(css_style *s, vector<css_cust> *cust, const css_styles *ss, uint32_t pf, uint32_t pn) {
    for (uint32_t r = 1; r < s->regprop_len; r++) {
        if (!s->regprop[r].live) continue;
        uint32_t name = s->regprop[r].name;
        if (css_regprop_of(s, name) != r) continue;
        size_t q = 0;
        while (q < len(*cust) && at(*cust, q).name != name) q++;
        int here = q < len(*cust), mine = here && at(*cust, q).how != CSS_HOW_INHERITED;
        uint32_t w = here ? at(*cust, q).winner : 0;
        if (mine && at(*cust, q).state == 2) {
            vector<char> v, sy;
            amb_span sp = at(*cust, q).value;
            append_range(v, text_ptr(s, sp), sp.len);
            append_range(sy, text_ptr(s, s->regprop[r].syntax), s->regprop[r].syntax.len);
            css_senv e0 = { 16, 16, 0x000000ff, 0 };
            if (css_syntax_match(data(sy), len(sy), data(v), len(v), &e0, 0)) continue;   /* computed after the font size */
        }
        if (here && !mine && at(*cust, q).state == 2) continue;                              /* the parent's, inherited */
        int kw_initial = w && css_eq_ci(text_ptr(s, s->decl[w].text), s->decl[w].text.len, "initial");
        css_cust c;
        memset(&c, 0, sizeof c);
        c.name = name;
        c.state = 2;
        c.winner = w;
        c.how = CSS_HOW_INITIAL;
        c.value = s->regprop[r].initial;
        if (s->regprop[r].inherits && !kw_initial)
            for (uint32_t z = 0; z < pn; z++)
                if (at(ss->cpool, pf + z).name == name) { c.value = at(ss->cpool, pf + z).value; c.how = CSS_HOW_INHERITED; }
        if (here) (*cust)[q] = c;
        else push(*cust, c);
    }
}

/* an element's registered custom properties of its own (declared or animated) computed
   by their syntax, against its font size, the root's and its colour */
static void css_register_compute(css_style *s, const net_loader *net, vector<css_cust> *cust, const css_senv *e, const css_val *self, uint32_t par0,
                                 uint32_t root0, const css_val *initial) {
    css_uf_prop = CSS_PROP_CUSTOM;
    for (size_t q = 0; q < len(*cust); q++) {
        css_cust c = at(*cust, q);
        if (c.state != 2 || c.how == CSS_HOW_INHERITED || c.how == CSS_HOW_INITIAL) continue;
        uint32_t r = css_regprop_of(s, c.name);
        if (!r) continue;
        vector<char> v, sy, out;
        append_range(v, text_ptr(s, c.value), c.value.len);
        append_range(sy, text_ptr(s, s->regprop[r].syntax), s->regprop[r].syntax.len);
        int ok = css_syntax_match(data(sy), len(sy), data(v), len(v), e, &out);
        while (css_uf_ask(s, net, 0, self, par0, root0, initial)) {
            clear(out);
            ok = css_syntax_match(data(sy), len(sy), data(v), len(v), e, &out);
        }
        if (ok) (*cust)[q].value = text_add(s, data(out), len(out));
    }
}

/* x is a check box or a radio button */
static int css_is_check(const dom_document *d, uint32_t x) {
    if (!css_is_named(d, x, "input")) return 0;
    uint32_t a = css_attr_of(d, x, "type", 4);
    return a && (css_eq_ci(text_ptr(d, d->attr[a].value), d->attr[a].value.len, "checkbox") || css_eq_ci(text_ptr(d, d->attr[a].value), d->attr[a].value.len, "radio"));
}
/* what the element is whose matched rules these are, by the rule of the user agent's sheet that names it alone: 1 a form
   control (2 a button), 3 a legend, 0 another (an input of type file or image too) */
static int css_control_kind(const css_style *s, const vector<uint32_t> *matched) {
    int kind = 0;
    for (size_t k = 0; k < len(*matched); k++) {
        amb_span sp = s->rule[at(*matched, k) & 0xffffff].selector;
        const char *t = text_ptr(s, sp);
        if (css_eq_ci(t, sp.len, "input[type=file i]") || css_eq_ci(t, sp.len, "input[type=image i]")) return 0;
        if (css_eq_ci(t, sp.len, "input") || css_eq_ci(t, sp.len, "select") || css_eq_ci(t, sp.len, "textarea") ||
            css_eq_ci(t, sp.len, "progress") || css_eq_ci(t, sp.len, "meter")) kind = 1;
        else if (css_eq_ci(t, sp.len, "button")) kind = 2;
        else if (css_eq_ci(t, sp.len, "legend")) kind = 3;
    }
    return kind;
}
/* the display of a form control: a block's or an inline block's where it would be a table's, a table part's, a list item's
   or an inline's, and none where contents (a button stays); of a legend: never an inline's or a table part's. As Chromium
   computes them (tests/pages/tablekinds.html); 1 when it changed */
static int css_control_display(const css_style *s, const vector<uint32_t> *matched, css_val *v) {
    if (v->unit != CSS_UNIT_KEYWORD || strcmp(v->word, "inline-block") == 0) return 0;
    int table = strncmp(v->word, "table", 5) == 0, inl = strncmp(v->word, "inline", 6) == 0, list = strcmp(v->word, "list-item") == 0;
    if (!table && !inl && !list && strcmp(v->word, "contents") != 0) return 0;
    int kind = css_control_kind(s, matched);
    if (!kind) return 0;
    if (kind == 3) {
        if (list || (!table && !inl)) return 0;
        css_blockify(v);
        v->num = 0;
    } else if (list || strcmp(v->word, "table") == 0) css_word_val(v, "block");
    else if (table || strcmp(v->word, "inline") == 0 || strcmp(v->word, "inline-table") == 0) css_word_val(v, "inline-block");
    else if (inl || kind == 2) return 0;
    else css_word_val(v, "none");
    return 1;
}
/* an element's computed values from its matched rules' declarations under the parent
   style ps (0 at the root, whose parent values are the initial ones): its template, then
   each declaration that won made computed, and what those change of the values that hang
   on them (currentcolor, blockified display, border widths under their styles). Written
   into out and rec, its custom properties into cust */
static void css_element(css_style *s, const net_loader *net, css_env *env, const vector<uint32_t> *matched, css_styles *ss, uint32_t ps,
                        const css_val *initial, const css_rec *irec, int is_root, css_val *out, css_rec *rec, vector<css_cust> *cust,
                        vector<css_vtext> *vc, uint8_t *fso) {
    uint32_t win[CSS_NPROPS];
    uint64_t best[CSS_NPROPS];
    memset(win, 0, sizeof win);
    memset(best, 0, sizeof best);
    uint32_t ti = css_template(s, ss, ps, initial, irec, vc);
    size_t tb = (size_t)(ti - 1) * CSS_NPROPS;
    memcpy(out, data(ss->tv) + tb, sizeof(css_val) * CSS_NPROPS);
    memcpy(rec, data(ss->tr) + tb, sizeof(css_rec) * CSS_NPROPS);
    /* the parent's custom properties, then the winners of this element's own */
    clear(*cust);
    uint32_t pf = ps ? at(ss->cfirst, ps) : 0, pn = ps ? at(ss->ccount, ps) : 0;
    vector<uint64_t> crank;
    for (uint32_t q = 0; q < pn; q++) {
        css_cust c = at(ss->cpool, pf + q);
        uint32_t rg = s->regprop_len > 1 ? css_regprop_of(s, c.name) : 0;
        if (rg && !s->regprop[rg].inherits) continue;
        c.how = CSS_HOW_INHERITED;
        c.winner = 0;
        push(cust, c);
        push(crank, 0);
    }
    int any = 0;
    /* a declaration's rank, and after its specificity its rule's scope proximity (Cascade 6,
       6.1: a nearer scoping root over a farther, a scoped rule over an unscoped one), then
       its order: rk's high 40 bits, the proximity's key, rk's order */
    uint32_t bestx[CSS_NPROPS];
    memset(bestx, 0, sizeof bestx);
    /* and before them all but origin and importance, its encapsulation context (css_ctx) */
    uint8_t bestc[CSS_NPROPS];
    memset(bestc, 0, sizeof bestc);
    vector<uint8_t> cctx;
    for (size_t q = 0; q < len(crank); q++) push(cctx, (uint8_t)0);
    /* a flow-relative declaration (CSS Logical 1) taken for the physical property the writing mode and direction the
       element inherits make it; when a declaration of its own sets either, they are taken again below */
    int logi = 0, wdset = 0, wm0 = css_wm_of(&out[CSS_PROP_WRITING_MODE]), rtl0 = css_word_is(&out[CSS_PROP_DIRECTION], "rtl");
    for (size_t k = 0; k < len(*matched); k++) {
        uint32_t r = at(*matched, k) & 0xffffff, px = at(*matched, k) >> 24;
        for (uint32_t dc = s->rule[r].first_decl; dc; dc = s->decl[dc].next) {
            int p = (int)s->decl[dc].prop;
            if (p > CSS_PROP_CUSTOM) { logi = 1; p = css_logical_physical(p, wm0, rtl0); }
            else if (p == CSS_PROP_WRITING_MODE || p == CSS_PROP_DIRECTION) wdset = 1;
            uint64_t rk = css_rank(s, dc);
            uint8_t kc = (uint8_t)css_ctx(s, dc);
            if (p != CSS_PROP_CUSTOM) {
                uint64_t hi = rk >> 24, bhi = best[p] >> 24;
                uint32_t lo = px << 24 | (uint32_t)(rk & 0xffffff), blo = bestx[p] << 24 | (uint32_t)(best[p] & 0xffffff);
                if (!win[p] || kc > bestc[p] || (kc == bestc[p] && (hi > bhi || (hi == bhi && lo >= blo)))) {
                    best[p] = rk;
                    bestx[p] = px;
                    bestc[p] = kc;
                    win[p] = dc;
                    any = 1;
                }
                continue;
            }
            uint32_t name = s->decl[dc].word;
            size_t q = 0;
            while (q < len(*cust) && at(*cust, q).name != name) q++;
            if (q == len(*cust)) {
                css_cust c;
                memset(&c, 0, sizeof c);
                c.name = name;
                c.state = 3;
                push(cust, c);
                push(crank, 0);
                push(cctx, (uint8_t)0);
            }
            if (at(cctx, q) > kc || (at(cctx, q) == kc && at(crank, q) > rk)) continue;
            crank[q] = rk;
            cctx[q] = kc;
            css_cust c = at(*cust, q);
            c.winner = dc;
            c.how = CSS_HOW_DECLARED;
            c.value = s->decl[dc].text;
            c.state = 0;
            c.cyc = 0;
            (*cust)[q] = c;
        }
    }
    /* the CSS-wide keywords of a custom property: initial makes it invalid; inherit,
       unset and revert take the parent's */
    for (size_t q = 0; q < len(*cust); q++) {
        css_cust c = at(*cust, q);
        if (!c.winner) continue;
        css_val g;
        int global = c.value.len < 16 && css_parse_val(text_ptr(s, c.value), c.value.len, &g) && css_is_global(&g);
        if (!global) continue;
        int found = 0;
        for (uint32_t z = 0; z < pn && !found; z++)
            if (at(ss->cpool, pf + z).name == c.name && !css_is_word(&g, "initial")) {
                c.value = at(ss->cpool, pf + z).value;
                c.state = 2;
                c.how = CSS_HOW_INHERITED;
                found = 1;
            }
        if (!found) { c.state = 3; c.how = CSS_HOW_INITIAL; c.value = text_add(s, "", 0); }
        (*cust)[q] = c;
    }
    for (uint32_t q = 0; q < (uint32_t)len(*cust); q++) if (at(*cust, q).state == 0) css_resolve_custom(s, cust, q, 0);
    if (s->regprop_len > 1) css_register_customs(s, cust, ss, pf, pn);
    /* the flow-relative declarations (CSS Logical 1) of an element that sets its own writing mode or direction: each the
       physical property those make it, in its place in the cascade's order -- the winners of the properties they map to
       (under either mode) found again, over those properties' own declarations and theirs, in order, as Chromium
       resolves them */
    if (logi && wdset) {
        uint32_t lc0 = ps ? at(ss->first, ps) : 0;
        css_par lpv;
        css_par_of(s, lc0, initial, &lpv);
        css_val wv = out[CSS_PROP_WRITING_MODE], dv = out[CSS_PROP_DIRECTION];
        if (win[CSS_PROP_WRITING_MODE])
            css_decl_computed(s, env, CSS_PROP_WRITING_MODE, win[CSS_PROP_WRITING_MODE], cust, lc0, initial, &lpv, out, is_root, &wv);
        if (win[CSS_PROP_DIRECTION]) css_decl_computed(s, env, CSS_PROP_DIRECTION, win[CSS_PROP_DIRECTION], cust, lc0, initial, &lpv, out, is_root, &dv);
        int wm = css_wm_of(&wv), rtl = css_word_is(&dv, "rtl");
        uint8_t again[CSS_NPROPS];
        memset(again, 0, sizeof again);
        for (size_t k = 0; k < len(*matched); k++)
            for (uint32_t dc = s->rule[at(*matched, k) & 0xffffff].first_decl; dc; dc = s->decl[dc].next)
                if ((int)s->decl[dc].prop > CSS_PROP_CUSTOM) {
                    again[css_logical_physical((int)s->decl[dc].prop, wm, rtl)] = 1;
                    again[css_logical_physical((int)s->decl[dc].prop, wm0, rtl0)] = 1;
                }
        for (int q = 0; q < CSS_NPROPS; q++) if (again[q]) { win[q] = 0; best[q] = 0; bestx[q] = 0; }
        for (size_t k = 0; k < len(*matched); k++) {
            uint32_t r = at(*matched, k) & 0xffffff, px = at(*matched, k) >> 24;
            for (uint32_t dc = s->rule[r].first_decl; dc; dc = s->decl[dc].next) {
                int p = (int)s->decl[dc].prop;
                if (p > CSS_PROP_CUSTOM) p = css_logical_physical(p, wm, rtl);
                else if (p == CSS_PROP_CUSTOM || !again[p]) continue;
                uint64_t rk = css_rank(s, dc), hi = rk >> 24, bhi = best[p] >> 24;
                uint32_t lo = px << 24 | (uint32_t)(rk & 0xffffff), blo = bestx[p] << 24 | (uint32_t)(best[p] & 0xffffff);
                if (!win[p] || hi > bhi || (hi == bhi && lo >= blo)) { best[p] = rk; bestx[p] = px; win[p] = dc; any = 1; }
            }
        }
    }
    /* the parent's font size's origin: an element that declares nothing has its size and
       family, and so its origin */
    uint8_t pfso = ps && ps < len(ss->fsx) ? at(ss->fsx, ps) : (uint8_t)CSS_FS_MEDIUM;
    *fso = pfso;
    if (!any && !is_root) return;
    /* the properties a declaration won, in the order they depend on each other; the
       parent's values (the initial ones, at the root) read from its cvals */
    uint32_t pc0 = ps ? at(ss->first, ps) : 0;
    css_par pv;
    css_par_of(s, pc0, initial, &pv);
    css_uf_start(1, is_root);
    /* the element's animations at the page's rest time: the values they give, over every
       declaration but the important ones */
    uint32_t ak0[CSS_NPROPS], ak1[CSS_NPROPS];
    double af[CSS_NPROPS];
    uint8_t aon[CSS_NPROPS];
    memset(aon, 0, sizeof aon);
    if (win[CSS_PROP_ANIMATION_NAME]) {
        css_val pfs;
        css_val_of(s, pc0, CSS_PROP_FONT_SIZE, initial, &pfs);
        /* (an end of a registered custom property reads its parent's font, asked first where there are any) */
        if (s->regprop_len > 1) {
            css_uf_want = 1u << CSS_UF_PARENT | 8u << CSS_UF_PARENT | 1u << CSS_UF_ROOT | 8u << CSS_UF_ROOT;
            css_uf_ask(s, net, 0, out, pc0, env->root0, initial);
        }
        css_animate(s, win, cust, pc0, initial, is_root, pfs.num, env->rem, ak0, ak1, af, aon);
        css_uf_want = 0;
    }
    for (int oi = 0; oi < CSS_NPROPS; oi++) {
        css_prop p = (css_prop)css_order[oi];
        uint32_t w = win[p];
        /* the root's own rem past its font size: its size (CSS Values 4, 6.1.1) */
        if (p == CSS_PROP_LINE_HEIGHT && is_root) env->rem = out[CSS_PROP_FONT_SIZE].num;
        if (oi > 0 && css_order[oi - 1] == CSS_PROP_COLOR && s->regprop_len > 1) {
            /* the registered custom properties, now that the font size, the line height and the colour are known */
            css_senv se = { out[CSS_PROP_FONT_SIZE].num, env->rem, out[CSS_PROP_COLOR].color, out[CSS_PROP_COLOR_SCHEME].color == CSS_CANVAS_DARK };
            css_register_compute(s, net, cust, &se, out, pc0, env->root0, initial);
        }
        if (aon[p]) {
            /* the values at the two keyframes (the element's own where one gives none), mixed */
            css_val ends[2], v;
            for (int e = 0; e < 2; e++) {
                uint32_t k = e ? ak1[p] : ak0[p], src = k ? k : w;
                if (p == CSS_PROP_FONT_SIZE) {
                    do css_font_size(s, env, src, win[CSS_PROP_FONT_FAMILY], cust, pc0, initial, &pv, pfso, is_root, out, rec, vc, fso);
                    while (css_uf_ask(s, net, 0, out, pc0, env->root0, initial));
                    ends[e] = out[p];
                } else if (src) {
                    do css_decl_computed(s, env, p, src, cust, pc0, initial, &pv, out, is_root, &ends[e]);
                    while (css_uf_ask(s, net, 0, out, pc0, env->root0, initial));
                } else ends[e] = out[p];
            }
            css_interp(s, p, &ends[0], &ends[1], af[p], &v);
            uint32_t kw = af[p] >= 0.5 ? (ak1[p] ? ak1[p] : ak0[p]) : (ak0[p] ? ak0[p] : ak1[p]);
            win[p] = kw;
            out[p] = v;
            rec[p] = css_value_rec(s, &v, CSS_HOW_ANIMATED, kw, vc);
            continue;
        }
        if (p == CSS_PROP_FONT_SIZE) {
            do css_font_size(s, env, w, win[CSS_PROP_FONT_FAMILY], cust, pc0, initial, &pv, pfso, is_root, out, rec, vc, fso);
            while (css_uf_ask(s, net, 0, out, pc0, env->root0, initial));
            continue;
        }
        if (!w) continue;
        css_val v;
        css_how how;
        do how = css_decl_computed(s, env, p, w, cust, pc0, initial, &pv, out, is_root, &v);
        while (css_uf_ask(s, net, 0, out, pc0, env->root0, initial));
        out[p] = v;
        rec[p] = css_value_rec(s, &v, how, w, vc);
        if (p == CSS_PROP_FONT_FAMILY && v.tx.len) rec[p].text = v.tx;
    }
    css_uf_start(0, 0);
    /* the root's colour no declaration gave: color's initial value, CanvasText, in the
       scheme the root is used in (CSS Color 4) -- white in the dark */
    int root_text = is_root && !win[CSS_PROP_COLOR] && out[CSS_PROP_COLOR_SCHEME].color == CSS_CANVAS_DARK;
    if (root_text) {
        out[CSS_PROP_COLOR].color = 0xffffffff;
        rec[CSS_PROP_COLOR] = css_value_rec(s, &out[CSS_PROP_COLOR], CSS_HOW_INITIAL, 0, vc);
    }
    /* what the winners change of the values that hang on them */
    if (win[CSS_PROP_COLOR] || root_text)
        for (int k = 0; k < CSS_NPROPS; k++)
            if ((css_pf[k] & CSS_PF_CC) && !win[k] && (!(css_pf[k] & CSS_PF_INH) || strcmp(out[k].word, "currentcolor") == 0)) {
                out[k].color = out[CSS_PROP_COLOR].color;
                rec[k] = css_value_rec(s, &out[k], (css_pf[k] & CSS_PF_INH) && rec[k].how == CSS_HOW_INHERITED ? CSS_HOW_INHERITED : CSS_HOW_INITIAL, 0, vc);
            }
    if (win[CSS_PROP_POSITION] && (css_word_is(&out[CSS_PROP_POSITION], "absolute") || css_word_is(&out[CSS_PROP_POSITION], "fixed")) &&
        !css_word_is(&out[CSS_PROP_FLOAT], "none")) {
        css_word_val(&out[CSS_PROP_FLOAT], "none");
        rec[CSS_PROP_FLOAT] = css_value_rec(s, &out[CSS_PROP_FLOAT], rec[CSS_PROP_FLOAT].how, win[CSS_PROP_FLOAT], vc);
    }
    /* writing-mode's SVG 1.1 values computed as Chromium computes them: tb and tb-rl vertical-rl, lr, lr-tb, rl and rl-tb
       horizontal-tb; text-orientation's sideways-right sideways, its vertical-right mixed */
    if (win[CSS_PROP_WRITING_MODE] && out[CSS_PROP_WRITING_MODE].unit == CSS_UNIT_KEYWORD &&
        (out[CSS_PROP_WRITING_MODE].word[0] == 'l' || out[CSS_PROP_WRITING_MODE].word[0] == 'r' || out[CSS_PROP_WRITING_MODE].word[0] == 't')) {
        css_word_val(&out[CSS_PROP_WRITING_MODE], out[CSS_PROP_WRITING_MODE].word[0] == 't' ? "vertical-rl" : "horizontal-tb");
        rec[CSS_PROP_WRITING_MODE] = css_value_rec(s, &out[CSS_PROP_WRITING_MODE], rec[CSS_PROP_WRITING_MODE].how, win[CSS_PROP_WRITING_MODE], vc);
    }
    if (win[CSS_PROP_TEXT_ORIENTATION] && (css_word_is(&out[CSS_PROP_TEXT_ORIENTATION], "sideways-right") ||
                                           css_word_is(&out[CSS_PROP_TEXT_ORIENTATION], "vertical-right"))) {
        css_word_val(&out[CSS_PROP_TEXT_ORIENTATION], out[CSS_PROP_TEXT_ORIENTATION].word[0] == 's' ? "sideways" : "mixed");
        rec[CSS_PROP_TEXT_ORIENTATION] = css_value_rec(s, &out[CSS_PROP_TEXT_ORIENTATION], rec[CSS_PROP_TEXT_ORIENTATION].how,
                                                       win[CSS_PROP_TEXT_ORIENTATION], vc);
    }
    /* -webkit-box-orient's logical keywords computed as Chromium computes them: block-axis vertical,
       inline-axis horizontal */
    if (win[CSS_PROP_WEBKIT_BOX_ORIENT] && (css_word_is(&out[CSS_PROP_WEBKIT_BOX_ORIENT], "block-axis") ||
                                            css_word_is(&out[CSS_PROP_WEBKIT_BOX_ORIENT], "inline-axis"))) {
        css_word_val(&out[CSS_PROP_WEBKIT_BOX_ORIENT], css_word_is(&out[CSS_PROP_WEBKIT_BOX_ORIENT], "block-axis") ? "vertical" : "horizontal");
        rec[CSS_PROP_WEBKIT_BOX_ORIENT] = css_value_rec(s, &out[CSS_PROP_WEBKIT_BOX_ORIENT], rec[CSS_PROP_WEBKIT_BOX_ORIENT].how,
                                                        win[CSS_PROP_WEBKIT_BOX_ORIENT], vc);
    }
    /* a check box's and a radio button's padding and border are none while the theme draws them (Blink's
       LayoutTheme::AdjustStyle; measured) */
    if (css_checks && !css_word_is(&out[CSS_PROP_APPEARANCE], "none"))
        for (int k = 0; k < 4; k++) {
            int pp = CSS_PROP_PADDING_TOP + k, wp = CSS_PROP_BORDER_TOP_WIDTH + k;
            css_val zero;
            memset(&zero, 0, sizeof zero);
            zero.unit = CSS_UNIT_PX;
            if (out[pp].unit != CSS_UNIT_PX || out[pp].num != 0) { out[pp] = zero; rec[pp] = css_value_rec(s, &zero, rec[pp].how, win[pp], vc); }
            if (css_word_is(&out[wp + 4], "none")) continue;
            css_word_val(&out[wp + 4], "none");
            rec[wp + 4] = css_value_rec(s, &out[wp + 4], rec[wp + 4].how, win[wp + 4], vc);
            out[wp] = zero;
            rec[wp] = css_value_rec(s, &zero, CSS_HOW_DECLARED, win[wp] ? win[wp] : win[wp + 4], vc);
        }
    /* a mask's longhands left at their initial values under a mask-image of more than one layer: an item for each layer,
       as Chromium computes them (mask-size auto under two layers is auto, auto). getComputedStyle reads these; the
       snapshot carries no initial value, so rules/css derives the same */
    if (win[CSS_PROP_MASK_IMAGE] && out[CSS_PROP_MASK_IMAGE].unit == CSS_UNIT_TEXT && memchr(text_ptr(s, out[CSS_PROP_MASK_IMAGE].tx), ',',
                                                                                           out[CSS_PROP_MASK_IMAGE].tx.len))
        for (int k = CSS_PROP_MASK_MODE; k <= CSS_PROP_MASK_COMPOSITE; k++) {
            if (win[k]) continue;
            css_val mv = initial[k];
            css_compute(s, env, (css_prop)k, &mv, &pv, out);
            out[k] = mv;
            rec[k] = css_value_rec(s, &mv, rec[k].how, 0, vc);
        }
    /* an inline element of a writing mode other than its parent's is an inline-block (Blink's StyleAdjuster, measured) */
    if (win[CSS_PROP_WRITING_MODE] && !is_root && css_word_is(&out[CSS_PROP_DISPLAY], "inline")) {
        css_val pwm;
        css_val_of(s, pc0, CSS_PROP_WRITING_MODE, initial, &pwm);
        if (css_wm_of(&pwm) != css_wm_of(&out[CSS_PROP_WRITING_MODE])) {
            css_word_val(&out[CSS_PROP_DISPLAY], "inline-block");
            rec[CSS_PROP_DISPLAY] = css_value_rec(s, &out[CSS_PROP_DISPLAY], CSS_HOW_DECLARED, win[CSS_PROP_DISPLAY] ? win[CSS_PROP_DISPLAY] :
                                                  win[CSS_PROP_WRITING_MODE], vc);
        }
    }
    if (win[CSS_PROP_DISPLAY] && css_control_display(s, matched, &out[CSS_PROP_DISPLAY]))
        rec[CSS_PROP_DISPLAY] = css_value_rec(s, &out[CSS_PROP_DISPLAY], rec[CSS_PROP_DISPLAY].how, win[CSS_PROP_DISPLAY], vc);
    int pflex = ps && ps < len(ss->lflex) ? at(ss->lflex, ps) : 0;
    if (win[CSS_PROP_DISPLAY] || win[CSS_PROP_FLOAT] || win[CSS_PROP_POSITION])
        if (css_display_fix(&out[CSS_PROP_DISPLAY], out, pflex, is_root))
            rec[CSS_PROP_DISPLAY] = css_value_rec(s, &out[CSS_PROP_DISPLAY], rec[CSS_PROP_DISPLAY].how, win[CSS_PROP_DISPLAY], vc);
    for (int k = 0; k < 4; k++) {
        int wp = CSS_PROP_BORDER_TOP_WIDTH + k;
        if (win[wp] || !win[wp + 4]) continue;
        /* a style a declaration gave, over a width none did: the initial width (medium) under it */
        css_val v = initial[wp];
        css_snap_width(&v, &out[wp + 4], 1);
        out[wp] = v;
        rec[wp] = css_value_rec(s, &v, CSS_HOW_INITIAL, 0, vc);
    }
}

/* ---- the computed styles kept (PLAN.md §11) ----
   An element's values are a function of its matched rules, in order, and its parent's
   values alone; so elements with the same matched rules under parents of the same style
   share one style, computed once: those with declarations, for a rule that has none of its
   own (as one whose block is nested rules) gives no value. A style is a number from 1: its
   values and what they record. An element's own rules (its hints, its style attribute) are
   its alone, so an element that has them never shares. */
typedef struct css_skey { uint32_t hash, parent, list, n, style, cq; } css_skey;

static uint32_t css_style_find(const vector<css_skey> *se, const vector<uint32_t> *slots, const vector<uint32_t> *lists,
                               const vector<uint32_t> *matched, uint32_t parent, uint32_t h, uint32_t cq) {
    size_t mask = len(*slots) - 1;
    for (size_t i = h & mask;; i = (i + 1) & mask) {
        uint32_t e = at(*slots, i);
        if (!e) return 0;
        css_skey k = at(*se, e - 1);
        if (k.hash != h || k.parent != parent || k.cq != cq || k.n != (uint32_t)len(*matched)) continue;
        int same = 1;
        for (uint32_t q = 0; q < k.n && same; q++) if (at(*lists, k.list + q) != at(*matched, q)) same = 0;
        if (same) return k.style;
    }
}

static void css_style_add(vector<css_skey> *se, vector<uint32_t> *slots, vector<uint32_t> *lists, const vector<uint32_t> *matched,
                          uint32_t parent, uint32_t h, uint32_t style, uint32_t cq) {
    css_skey k = { h, parent, (uint32_t)len(*lists), (uint32_t)len(*matched), style, cq };
    for (size_t q = 0; q < len(*matched); q++) push(lists, at(*matched, q));
    push(se, k);
    if (len(*se) * 2 >= len(*slots)) {
        /* half full: the slots doubled and every key put again (container queries' restyles add styles) */
        size_t cap = len(*slots) * 2;
        clear(*slots);
        resize(slots, cap);
        for (size_t q = 0; q < len(*se); q++) {
            size_t m = cap - 1;
            for (size_t i = at(*se, q).hash & m;; i = (i + 1) & m)
                if (!at(*slots, i)) { (*slots)[i] = (uint32_t)(q + 1); break; }
        }
        return;
    }
    size_t mask = len(*slots) - 1;
    for (size_t i = h & mask;; i = (i + 1) & mask)
        if (!at(*slots, i)) { (*slots)[i] = (uint32_t)len(*se); return; }
}

/* the tree whose elements' own rules are being made (their sheets': the hints' one a depth, the style attributes' one a
   tree, whose @keyframes they name) and its depth */
static dom_node_h css_own_tree;
static uint32_t css_own_depth;
/* a rule of an element's own -- a presentational hint's, or its style attribute's --
   in the sheet *sheet (made at the first, of the depth css_own_depth) */
static uint32_t css_own_rule(css_style *s, uint32_t *sheet, css_origin origin, const char *what, size_t wn, int first) {
    if (!*sheet) {
        css_sheet_h sh = sheet_new(s);
        s->sheet[sh.index].origin = origin;
        s->sheet[sh.index].depth = css_own_depth;
        if (origin == CSS_ORIGIN_INLINE) s->sheet[sh.index].tree = css_own_tree;
        *sheet = sh.index;
    }
    amb_span sp = text_add(s, what, wn);
    css_rule_h r = rule_new(s);
    s->rule[r.index].selector = sp;
    s->rule[r.index].order = first ? 0 : r.index;
    rules_append(s, *sheet, r.index);
    return r.index;
}

/* the presentational hints (HTML 15.3) the module reads: which elements, which attribute, which property */
typedef struct css_hint { const char *elements; const char *attr; css_prop prop; int kind; } css_hint;
enum { CSS_HINT_COLOR, CSS_HINT_LENGTH, CSS_HINT_ALIGN, CSS_HINT_FONT_SIZE, CSS_HINT_NOWRAP, CSS_HINT_FLOAT, CSS_HINT_CENTER,
       CSS_HINT_FRAMEBORDER, CSS_HINT_SPACING, CSS_HINT_VALIGN, CSS_HINT_SIDE };
static const css_hint css_hints[] = {
    { "body table tr td th thead tbody tfoot col colgroup", "bgcolor", CSS_PROP_BACKGROUND_COLOR, CSS_HINT_COLOR },
    { "body", "text", CSS_PROP_COLOR, CSS_HINT_COLOR },
    { "font", "color", CSS_PROP_COLOR, CSS_HINT_COLOR },
    { "font", "size", CSS_PROP_FONT_SIZE, CSS_HINT_FONT_SIZE },
    { "table td th col colgroup img hr iframe embed object video", "width", CSS_PROP_WIDTH, CSS_HINT_LENGTH },
    /* a table's cellspacing: its two border-spacing lengths, a dimension's digits (no percentage; Blink's
       AddHTMLLengthToStyle) */
    { "table", "cellspacing", CSS_PROP_WEBKIT_BORDER_HORIZONTAL_SPACING, CSS_HINT_SPACING },
    { "table thead tbody tfoot tr td th img iframe embed object video", "height", CSS_PROP_HEIGHT, CSS_HINT_LENGTH },
    { "td th tr thead tbody tfoot col colgroup div p h1 h2 h3 h4 h5 h6", "align", CSS_PROP_TEXT_ALIGN, CSS_HINT_ALIGN },
    /* a table's parts' valign, its caption's side, its own align (a float, or in the middle of its container), its borders'
       colour (its other attributes: src/css/tableattr.h) */
    { "table thead tbody tfoot tr td th col colgroup", "valign", CSS_PROP_VERTICAL_ALIGN, CSS_HINT_VALIGN },
    { "caption", "align", CSS_PROP_CAPTION_SIDE, CSS_HINT_SIDE },
    { "table", "align", CSS_PROP_FLOAT, CSS_HINT_FLOAT },
    { "table", "align", CSS_PROP_MARGIN_INLINE_START, CSS_HINT_CENTER },
    { "table", "bordercolor", CSS_PROP_BORDER_TOP_COLOR, CSS_HINT_COLOR },
    /* a cell's nowrap (HTML 15.3.8), whatever its value; an image's align left or right, a float
       at the line's top (HTML 15.4.3, as Chromium maps it) */
    { "td th", "nowrap", CSS_PROP_WHITE_SPACE, CSS_HINT_NOWRAP },
    { "img", "align", CSS_PROP_FLOAT, CSS_HINT_FLOAT },
    /* an iframe's frameborder whose integer is 0 (Blink's ToInt(): a value that is no integer is
       0 too) takes its border away: its border-width 0 (Phase 12u) */
    { "iframe", "frameborder", CSS_PROP_BORDER_TOP_WIDTH, CSS_HINT_FRAMEBORDER } };

/* a dimension (HTML 2.4.4.4) at the start of t[0, n), its white space gone: digits, and a fraction after them; what
   follows it is passed over. Its number into x: how it ends -- 1 a length, 2 a percentage, 3 a relative one (N*) --
   or 0 when it is none */
static int css_dimension(const char *t, size_t n, double *x) {
    size_t e = 0;
    while (e < n && css_is_digit(t[e])) e++;
    if (e == 0) return 0;
    if (e + 1 < n && t[e] == '.' && css_is_digit(t[e + 1])) { e++; while (e < n && css_is_digit(t[e])) e++; }
    if (css_number(t, e, x) != e) return 0;
    if (e < n && t[e] == '.') e++;
    return e < n && t[e] == '%' ? 2 : e < n && t[e] == '*' ? 3 : 1;
}
/* an attribute's value read as a hint of its kind */
static int css_hint_value(int kind, const char *t, size_t n, css_val *v) {
    size_t a = css_skip_ws(t, n, 0), b = n, wn = n;
    const char *whole = t;
    while (b > a && css_ws(t[b - 1])) b--;
    t += a;
    n = b - a;
    memset(v, 0, sizeof *v);
    if (kind == CSS_HINT_NOWRAP) { css_word_val(v, "nowrap"); return 1; }
    if (kind == CSS_HINT_FRAMEBORDER) {
        /* String::ToInt(): an optional sign and digits, the whole value; anything else 0 */
        size_t i = n && (t[0] == '+' || t[0] == '-') ? 1 : 0;
        int digits = i < n, nonzero = 0;
        for (; i < n; i++) {
            if (t[i] < '0' || t[i] > '9') { digits = 0; break; }
            if (t[i] != '0') nonzero = 1;
        }
        if (digits && nonzero) return 0;
        v->unit = CSS_UNIT_PX;
        v->num = 0;
        return 1;
    }
    if (kind == CSS_HINT_COLOR) {
        if (!css_legacy_color(whole, wn, &v->color)) return 0;
        v->unit = CSS_UNIT_COLOR;
        return 1;
    }
    if (n == 0) return 0;
    if (kind == CSS_HINT_CENTER) {
        if (!css_eq_ci(t, n, "center")) return 0;
        css_word_val(v, "auto");
        return 1;
    }
    if (kind == CSS_HINT_VALIGN || kind == CSS_HINT_SIDE) {
        static const char *const words[] = { "top", "bottom", "middle", "baseline" };
        for (int k = 0; k < (kind == CSS_HINT_SIDE ? 2 : 4); k++) if (css_eq_ci(t, n, words[k])) { css_word_val(v, words[k]); return 1; }
        return 0;
    }
    if (kind == CSS_HINT_FLOAT) {
        if (!css_eq_ci(t, n, "left") && !css_eq_ci(t, n, "right")) return 0;
        css_word_val(v, css_lower(t[0]) == 'l' ? "left" : "right");
        return 1;
    }
    double x;
    size_t used = css_number(t, n, &x);
    if (kind == CSS_HINT_SPACING) {
        /* the rules for parsing dimension values: a digit first, a percentage refused, what follows the number passed over */
        if (css_dimension(t, n, &x) != 1) return 0;
        v->num = x;
        v->unit = CSS_UNIT_PX;
        return 1;
    }
    if (kind == CSS_HINT_LENGTH) {
        int how = css_dimension(t, n, &x);
        if (how != 1 && how != 2) return 0;
        v->num = x;
        v->unit = how == 2 ? CSS_UNIT_PERCENT : CSS_UNIT_PX;
        return 1;
    }
    if (kind == CSS_HINT_FONT_SIZE) {
        static const double px[8] = { 0, 10, 13, 16, 18, 24, 32, 48 };
        if (!used) return 0;
        int k = (int)x;
        if (t[0] == '+' || t[0] == '-') k += 3;
        if (k < 1) k = 1;
        if (k > 7) k = 7;
        v->unit = CSS_UNIT_PX;
        v->num = px[k];
        return 1;
    }
    if (css_eq_ci(t, n, "middle")) { css_word_val(v, "center"); return 1; }
    if (css_eq_ci(t, n, "left") || css_eq_ci(t, n, "right") || css_eq_ci(t, n, "center") || css_eq_ci(t, n, "justify")) {
        css_word_val(v, "");
        for (size_t i = 0; i < n; i++) v->word[i] = css_lower(t[i]);
        return 1;
    }
    return 0;
}

/* SVG's presentation attributes (SVG 2, 6.6) the module reads, as Chromium maps them */
static const char css_svg_presentation[] =
    "fill fill-opacity fill-rule stroke stroke-width stroke-linecap stroke-linejoin stroke-miterlimit stroke-dasharray "
    "stroke-dashoffset stroke-opacity stop-color stop-opacity clip-path clip-rule text-anchor opacity color display visibility "
    "font-family font-size font-weight font-style letter-spacing word-spacing overflow direction unicode-bidi writing-mode "
    "transform-origin marker-start marker-mid marker-end paint-order mask mask-type vector-effect dominant-baseline filter "
    "flood-color flood-opacity color-interpolation-filters lighting-color color-interpolation";

/* an SVG element's presentation attributes, each a declaration of its property in one author
   rule of specificity 0 before every other (a value the property does not take dropped, as
   one with a semicolon, a brace or !important is: an attribute is one value; a bare number a
   length's px, as SVG's attributes write user units); and the outermost svg element's width
   and height, which size its box */
static void css_svg_hints(css_style *s, const dom_document *d, uint32_t x, uint32_t *sheet, vector<uint32_t> *matched) {
    uint32_t up = d->node[x].parent;
    int outer = names_is(d, d->node[x].name, "svg", 3) &&
                !(up && d->node[up].kind == DOM_NODE_KIND_ELEMENT && d->node[up].ns == DOM_NAMESPACE_SVG);
    uint32_t r = 0;
    for (uint32_t a = d->node[x].first_attr; a; a = d->attr[a].next) {
        if (d->attr[a].ns != DOM_ATTR_NAMESPACE_NULL) continue;
        const char *nm = names_ptr(d, d->attr[a].name);
        size_t nn = strlen(nm);
        int sized = outer && ((nn == 5 && memcmp(nm, "width", 5) == 0) || (nn == 6 && memcmp(nm, "height", 6) == 0));
        if (!sized && !css_word_in(nm, css_svg_presentation)) continue;
        amb_span sp = d->attr[a].value;
        vector<char> v;
        append_range(v, text_ptr(d, sp), sp.len);
        size_t vn = len(v);
        if (vn == 0 || vn > 4000 || memchr(data(v), ';', vn) || memchr(data(v), '{', vn) || memchr(data(v), '}', vn) || memchr(data(v), '!', vn))
            continue;
        vector<char> t;
        append_range(t, nm, nn);
        push(t, ':');
        append_range(t, data(v), vn);
        int prop = css_prop_of(nm, nn);
        size_t a0 = css_skip_ws(data(v), vn, 0), b0 = vn;
        while (b0 > a0 && css_ws(at(v, b0 - 1))) b0--;
        double num;
        if (prop >= 0 && prop < CSS_NPROPS && css_pdefs[prop].gram == G_LEN && b0 > a0 && css_number(data(v) + a0, b0 - a0, &num) == b0 - a0) append_range(t, "px", 2);
        if (!r) {
            r = css_own_rule(s, sheet, CSS_ORIGIN_AUTHOR, "the presentation attributes", 27, 1);
            push(matched, r);
        }
        css_parse_block(s, r, data(t), len(t));
    }
}

/* the <source> an img took its image from in its picture (the loader's choice, net_picture_source),
   when that source has a width or a height: the img's dimension attribute source (HTML 4.8.4.3).
   0 when there is none */
static uint32_t css_dimension_source(const dom_document *d, const net_loader *net, uint32_t x) {
    if (!net || !css_is_named(d, x, "img")) return 0;
    for (uint32_t r = 1; r < net->resource_len; r++) {
        if (!net->resource[r].live || net->resource[r].elem.index != x || net->resource[r].kind != NET_KIND_IMAGE) continue;
        uint32_t sc = net->resource[r].picture ? net->resource[r].source.index : 0;
        if (!sc || sc >= d->node_len || !d->node[sc].live) return 0;
        return css_attr_of(d, sc, "width", 5) || css_attr_of(d, sc, "height", 6) ? sc : 0;
    }
    return 0;
}

/* a width and a height attribute both given make their element's ratio, aspect-ratio's `auto W / H` (HTML 15.4.3, as
   Chromium maps them): an img's (of the source src where its picture's gives its dimensions), a video's and an image
   button's as dimensions, no percentage; a canvas's as integers. A declaration in a rule of its own */
static void css_ratio_hint(css_style *s, const dom_document *d, uint32_t x, uint32_t src, uint32_t *sheet, vector<uint32_t> *matched) {
    int canvas = css_is_named(d, x, "canvas");
    if (!canvas && !css_is_named(d, x, "img") && !css_is_named(d, x, "video")) {
        uint32_t ty = css_is_named(d, x, "input") ? css_attr_of(d, x, "type", 4) : 0;
        if (!ty || !css_eq_ci(text_ptr(d, d->attr[ty].value), d->attr[ty].value.len, "image")) return;
    }
    uint32_t from = src ? src : x, a[2];
    a[0] = css_attr_of(d, from, "width", 5);
    a[1] = css_attr_of(d, from, "height", 6);
    if (!a[0] || !a[1]) return;
    double r[2];
    for (int k = 0; k < 2; k++) {
        const char *t = text_ptr(d, d->attr[a[k]].value);
        size_t n = d->attr[a[k]].value.len, i = css_skip_ws(t, n, 0);
        if (canvas && i < n && t[i] == '+') i++;
        int how = css_dimension(t + i, n - i, &r[k]);
        if (canvas) { r[k] = (double)(long)r[k]; if (!how || r[k] > 2147483647) return; }
        else if (how != 1) return;
    }
    char text[80];
    int tn = snprintf(text, sizeof text, "auto %.9g / %.9g", r[0], r[1]);
    if (tn <= 0) return;
    uint32_t rule = css_own_rule(s, sheet, CSS_ORIGIN_AUTHOR, "the width and height attributes", 31, 1);
    css_val v;
    memset(&v, 0, sizeof v);
    v.unit = CSS_UNIT_TEXT;
    css_add_decl(s, rule, CSS_PROP_ASPECT_RATIO, &v, 0, text, (size_t)tn, 0);
    push(matched, rule);
}

/* the rules the attributes of a table made for its parts, each shared by all of its kind: its cells, its row groups, its
   colgroups; 0 for one they ask nothing of */
typedef struct css_tparts { uint32_t rule[3]; } css_tparts;
/* the border, frame, rules, bordercolor and cellpadding of a table x (src/css/tableattr.h): a rule of its own, and one for
   each kind of its parts, kept in tparts, by table in tmap (its place there, one more; the list as long as the nodes' once
   there is such a table). They are HTML's, before every author's rule */
static void css_table_hints(css_style *s, const dom_document *d, uint32_t x, uint32_t *sheet, vector<uint32_t> *matched, vector<uint32_t> *tmap,
                            vector<css_tparts> *tparts) {
    css_tparts tp;
    char text[400];
    memset(&tp, 0, sizeof tp);
    size_t n = css_table_attrs(d, x, CSS_TABLE_ITSELF, text, sizeof text);
    if (n) {
        uint32_t r = css_own_rule(s, sheet, CSS_ORIGIN_AUTHOR, "the table's attributes", 22, 1);
        css_parse_block(s, r, text, n);
        push(matched, r);
    }
    for (int k = 0; k < 3; k++) {
        n = css_table_attrs(d, x, (css_table_part)(CSS_TABLE_CELLS + k), text, sizeof text);
        if (!n) continue;
        tp.rule[k] = css_own_rule(s, sheet, CSS_ORIGIN_AUTHOR, "its table's attributes", 22, 1);
        css_parse_block(s, tp.rule[k], text, n);
    }
    if (!tp.rule[0] && !tp.rule[1] && !tp.rule[2]) return;
    if (!len(*tmap)) resize(tmap, d->node_len);
    push(tparts, tp);
    if (x < len(*tmap)) (*tmap)[x] = (uint32_t)len(*tparts);
}
/* the part x of a table (its cell, row group or colgroup): what the nearest table around it asks of it */
static void css_table_part_hints(const dom_document *d, uint32_t x, vector<uint32_t> *matched, const vector<uint32_t> *tmap, const vector<css_tparts> *tparts) {
    const char *nm = names_ptr(d, d->node[x].name);
    int k = css_word_in(nm, "td th") ? 0 : css_word_in(nm, "thead tbody tfoot") ? 1 : strcmp(nm, "colgroup") == 0 ? 2 : -1;
    if (k < 0) return;
    uint32_t p = d->node[x].parent;
    while (p && !css_is_named(d, p, "table")) p = d->node[p].parent;
    if (p && p < len(*tmap) && at(*tmap, p) && at(*tparts, at(*tmap, p) - 1).rule[k]) push(matched, at(*tparts, at(*tmap, p) - 1).rule[k]);
}
static void css_element_hints(css_style *s, const dom_document *d, const net_loader *net, uint32_t x, uint32_t *sheet, vector<uint32_t> *matched,
                              vector<uint32_t> *tmap, vector<css_tparts> *tparts) {
    if (len(*tmap) && d->node[x].ns == DOM_NAMESPACE_HTML) css_table_part_hints(d, x, matched, tmap, tparts);
    if (!d->node[x].first_attr) return;             /* no attribute, no hint */
    if (d->node[x].ns == DOM_NAMESPACE_SVG) { css_svg_hints(s, d, x, sheet, matched); return; }
    if (d->node[x].ns != DOM_NAMESPACE_HTML) return;  /* the hints are HTML elements' */
    /* an img whose picture's source gave its image: that source's width and height in place of
       its own, as Blink maps them (CollectExtraStyleForPresentationAttribute; measured): one the
       source has is the source's (one that is no length leaves the img's own), one it has not is
       none */
    uint32_t dimsrc = css_dimension_source(d, net, x);
    for (size_t h = 0; h < sizeof css_hints / sizeof css_hints[0]; h++) {
        uint32_t at = css_attr_of(d, x, css_hints[h].attr, strlen(css_hints[h].attr));
        int dim = dimsrc && (css_hints[h].prop == CSS_PROP_WIDTH || css_hints[h].prop == CSS_PROP_HEIGHT);
        if (dim) {
            uint32_t sa = css_attr_of(d, dimsrc, css_hints[h].attr, strlen(css_hints[h].attr));
            css_val sv;
            if (!sa) at = 0;
            else if (css_hint_value(css_hints[h].kind, text_ptr(d, d->attr[sa].value), d->attr[sa].value.len, &sv)) {
                char what[64], text[160];
                amb_span sp = d->attr[sa].value;
                int wn = snprintf(what, sizeof what, "the source's %s attribute", css_hints[h].attr);
                int tn = snprintf(text, sizeof text, "%s=%.*s", css_hints[h].attr, (int)(sp.len > 100 ? 100 : sp.len), text_ptr(d, sp));
                if (wn < 0 || tn < 0) continue;
                if ((size_t)tn >= sizeof text) tn = (int)sizeof text - 1;
                uint32_t r = css_own_rule(s, sheet, CSS_ORIGIN_AUTHOR, what, (size_t)wn, 1);
                css_add_decl(s, r, css_hints[h].prop, &sv, 0, text, (size_t)tn, 0);
                push(matched, r);
                continue;
            }
        }
        if (!at) continue;
        if (!css_word_in(names_ptr(d, d->node[x].name), css_hints[h].elements)) continue;
        amb_span sp = d->attr[at].value;
        css_val v;
        if (!css_hint_value(css_hints[h].kind, text_ptr(d, sp), sp.len, &v)) continue;
        char what[64], text[160];
        int wn = snprintf(what, sizeof what, "the %s attribute", css_hints[h].attr);
        int tn = snprintf(text, sizeof text, "%s=%.*s", css_hints[h].attr, (int)(sp.len > 100 ? 100 : sp.len), text_ptr(d, sp));
        if (wn < 0 || tn < 0) continue;
        if ((size_t)tn >= sizeof text) tn = (int)sizeof text - 1;
        /* author-level, specificity 0, before every other author rule: order 0 */
        uint32_t r = css_own_rule(s, sheet, CSS_ORIGIN_AUTHOR, what, (size_t)wn, 1);
        if (css_hints[h].kind == CSS_HINT_FRAMEBORDER || css_hints[h].prop == CSS_PROP_BORDER_TOP_COLOR)
            for (int side = 0; side < 4; side++) css_add_decl(s, r, (css_prop)(css_hints[h].prop + side), &v, 0, text, (size_t)tn, 0);
        else if (css_hints[h].kind == CSS_HINT_CENTER) {
            css_add_decl(s, r, CSS_PROP_MARGIN_INLINE_START, &v, 0, text, (size_t)tn, 0);
            css_add_decl(s, r, CSS_PROP_MARGIN_INLINE_END, &v, 0, text, (size_t)tn, 0);
        } else if (css_hints[h].kind == CSS_HINT_SPACING) {
            css_add_decl(s, r, CSS_PROP_WEBKIT_BORDER_HORIZONTAL_SPACING, &v, 0, text, (size_t)tn, 0);
            css_add_decl(s, r, CSS_PROP_WEBKIT_BORDER_VERTICAL_SPACING, &v, 0, text, (size_t)tn, 0);
        } else css_add_decl(s, r, css_hints[h].prop, &v, 0, text, (size_t)tn, 0);
        if (css_hints[h].kind == CSS_HINT_FLOAT && !css_is_named(d, x, "table")) {
            css_val top;
            css_word_val(&top, "top");
            css_add_decl(s, r, CSS_PROP_VERTICAL_ALIGN, &top, 0, text, (size_t)tn, 0);
        }
        push(matched, r);
    }
    css_ratio_hint(s, d, x, dimsrc, sheet, matched);
    if (css_is_named(d, x, "table")) css_table_hints(s, d, x, sheet, matched, tmap, tparts);
    /* dir (HTML 15.3.6), a hint as Chromium maps it: ltr and rtl its direction; and every
       dir but a bdi's, a bdo's and an output's isolates (auto a pre's or a textarea's
       plaintext) */
    uint32_t da = css_attr_of(d, x, "dir", 3);
    if (!da) return;
    amb_span dv = d->attr[da].value;
    int ltr = css_eq_ci(text_ptr(d, dv), dv.len, "ltr"), rtl = css_eq_ci(text_ptr(d, dv), dv.len, "rtl");
    int autod = css_eq_ci(text_ptr(d, dv), dv.len, "auto");
    if (!ltr && !rtl && !autod) return;
    uint32_t r = css_own_rule(s, sheet, CSS_ORIGIN_AUTHOR, "the dir attribute", 17, 1);
    css_val v;
    const char *text = rtl ? "dir=rtl" : ltr ? "dir=ltr" : "dir=auto";
    if (ltr || rtl) {
        css_word_val(&v, rtl ? "rtl" : "ltr");
        css_add_decl(s, r, CSS_PROP_DIRECTION, &v, 0, text, strlen(text), 0);
    }
    if (!css_word_in(names_ptr(d, d->node[x].name), "bdi bdo output")) {
        css_word_val(&v, autod && css_word_in(names_ptr(d, d->node[x].name), "pre textarea") ? "plaintext" : "isolate");
        css_add_decl(s, r, CSS_PROP_UNICODE_BIDI, &v, 0, text, strlen(text), 0);
    }
    push(matched, r);
}

static void css_style_attr(css_style *s, const dom_document *d, uint32_t x, uint32_t *sheet, vector<uint32_t> *matched) {
    uint32_t at = css_attr_of(d, x, "style", 5);
    if (!at) return;
    uint32_t r = css_own_rule(s, sheet, CSS_ORIGIN_INLINE, "the style attribute", 19, 0);
    amb_span sp = d->attr[at].value;
    vector<char> t;
    css_strip_comments(text_ptr(d, sp), sp.len, &t);
    css_parse_block(s, r, data(t), len(t));
    push(matched, r);
}

/* the stylesheet the loader fetched for the link element x: its record, or 0 */
static uint32_t css_linked_sheet(const net_loader *net, uint32_t x) {
    for (uint32_t r = 1; r < net->resource_len; r++)
        if (net->resource[r].live && net->resource[r].elem.index == x && net->resource[r].kind == NET_KIND_STYLESHEET &&
            net->resource[r].outcome == NET_OUTCOME_OK) return r;
    return 0;
}

/* ---- the user agent's sheet, read once a process ----
   Its rules and declarations are every page's: read from its text at the first cascade,
   kept in these tables, and each later page's records made from them, not read again.
   (Its shorthands expanded, it passed 768 declarations, so that every cascade read it
   again: a page's frames each run two; the tables hold it now with room to spare) */
#define CSS_UA_RULES 512
#define CSS_UA_DECLS 1536
#define CSS_UA_TEXT 24576
typedef struct css_uarule { uint32_t sel, sel_len, spec, first, n; } css_uarule;
typedef struct css_uadecl { uint32_t prop, unit, important, color, text, text_len, word, word_len; double num; } css_uadecl;
static css_uarule css_ua_rules[CSS_UA_RULES];
static css_uadecl css_ua_decls[CSS_UA_DECLS];
static char css_ua_text[CSS_UA_TEXT];
static uint32_t css_ua_nrules, css_ua_ndecls, css_ua_ntext;
static int css_ua_state;        /* 0 not read, 1 kept, 2 read each time (too large to keep) */

static uint32_t css_ua_keep(const char *t, size_t n) {
    if (css_ua_ntext + n > CSS_UA_TEXT) { css_ua_state = 2; return 0; }
    memcpy(css_ua_text + css_ua_ntext, t, n);
    uint32_t off = css_ua_ntext;
    css_ua_ntext += (uint32_t)n;
    return off;
}

/* the user agent's sheet, the store's first: made from the tables, or read (and kept: as a page whose scripts run has it;
   one whose do not, a sandboxed frame's, reads it each time, its noscript not hidden) */
static void css_ua_load(css_style *s) {
    if (css_ua_state != 1 || s->rule_len > 1 || !css_scripting) {
        css_parse_sheet(s, CSS_ORIGIN_USER_AGENT, css_ua_sheet, sizeof css_ua_sheet - 1);
        if (css_ua_state != 0 || s->sheet_len != 2 || !css_scripting) return;
        /* the first read: its records kept */
        css_ua_state = 1;
        for (uint32_t r = 1; r < s->rule_len && css_ua_state == 1; r++) {
            if (css_ua_nrules == CSS_UA_RULES) { css_ua_state = 2; break; }
            css_uarule ur;
            amb_span sel = s->rule[r].selector;
            ur.sel = css_ua_keep(text_ptr(s, sel), sel.len);
            ur.sel_len = sel.len;
            ur.spec = s->rule[r].spec;
            ur.first = css_ua_ndecls;
            ur.n = 0;
            for (uint32_t dc = s->rule[r].first_decl; dc && css_ua_state == 1; dc = s->decl[dc].next) {
                if (css_ua_ndecls == CSS_UA_DECLS) { css_ua_state = 2; break; }
                css_uadecl ud;
                amb_span tx = s->decl[dc].text;
                ud.prop = (uint32_t)s->decl[dc].prop;
                ud.unit = (uint32_t)s->decl[dc].unit;
                ud.important = s->decl[dc].important;
                ud.color = s->decl[dc].color;
                ud.num = s->decl[dc].num;
                ud.text = css_ua_keep(text_ptr(s, tx), tx.len);
                ud.text_len = tx.len;
                uint32_t w = s->decl[dc].word;
                ud.word_len = w ? (uint32_t)names_len(s, w) : 0;
                ud.word = w ? css_ua_keep(names_ptr(s, w), ud.word_len) : 0;
                css_ua_decls[css_ua_ndecls++] = ud;
                ur.n++;
            }
            css_ua_rules[css_ua_nrules++] = ur;
        }
        return;
    }
    css_sheet_h sh = sheet_new(s);
    s->sheet[sh.index].origin = CSS_ORIGIN_USER_AGENT;
    for (uint32_t k = 0; k < css_ua_nrules; k++) {
        css_uarule ur = css_ua_rules[k];
        amb_span sp = text_add(s, css_ua_text + ur.sel, ur.sel_len);
        css_rule_h r = rule_new(s);
        s->rule[r.index].selector = sp;
        s->rule[r.index].spec = ur.spec;
        s->rule[r.index].order = r.index;
        rules_append(s, sh.index, r.index);
        for (uint32_t q = ur.first; q < ur.first + ur.n; q++) {
            css_uadecl ud = css_ua_decls[q];
            amb_span t = text_add(s, css_ua_text + ud.text, ud.text_len);
            uint32_t w = ud.word_len ? names_intern(s, css_ua_text + ud.word, ud.word_len) : 0;
            css_decl_h h = decl_new(s);
            s->decl[h.index].prop = (css_prop)ud.prop;
            s->decl[h.index].important = (uint8_t)ud.important;
            s->decl[h.index].unit = (css_unit)ud.unit;
            s->decl[h.index].num = ud.num;
            s->decl[h.index].color = ud.color;
            s->decl[h.index].word = w;
            s->decl[h.index].text = t;
            decls_append(s, r.index, h.index);
        }
    }
    s->revision++;
}

/* the style of an element (or a pseudo-element) whose matched rules are matched, under
   the parent style ps: the one those rules under ps made before, or a new one, its
   values recorded once (PLAN.md 11) */
static uint32_t css_style_make(css_style *s, const net_loader *net, css_env *env, css_styles *ss, vector<css_skey> *se, vector<uint32_t> *sslots,
                               vector<uint32_t> *slists, const vector<uint32_t> *matched, uint32_t ps, int is_root, const css_val *initial,
                               const css_rec *irec, vector<css_cust> *cust, vector<css_vtext> *vc, uint32_t cq) {
    uint32_t sh = 2166136261u ^ ps;
    for (size_t k = 0; k < len(*matched); k++) { sh ^= at(*matched, k); sh *= 16777619u; }
    sh ^= (uint32_t)len(*matched) * 0x9E3779B9u;
    sh ^= cq * 0x85EBCA6Bu;
    uint32_t sid = css_style_find(se, sslots, slists, matched, ps, sh, cq);
    if (!sid) {
        css_val out[CSS_NPROPS];
        css_rec rec[CSS_NPROPS];
        uint8_t fso = 0;
        css_element(s, net, env, matched, ss, ps, initial, irec, is_root, out, rec, cust, vc, &fso);
        if (is_root) env->rem = out[CSS_PROP_FONT_SIZE].num;      /* the root's size: the rem of the rest */
        sid = (uint32_t)len(ss->first);
        push(ss->cfirst, (uint32_t)len(ss->cpool));
        uint32_t nc = 0;
        for (size_t q = 0; q < len(*cust); q++) {
            css_cust c = at(*cust, q);
            if (c.state != 2) continue;                          /* an invalid one is no property of the style's */
            push(ss->cpool, c);
            nc++;
        }
        push(ss->ccount, nc);
        css_style_add(se, sslots, slists, matched, ps, sh, sid, cq);
        /* the new style's values, recorded once: enum(prop)'s order, then its custom
           properties (those its own declarations gave, invalid ones too) */
        uint32_t first = 0;
        for (int k = 0; k < CSS_NPROPS; k++) {
            css_cval_h ch = css_put(s, sid, (css_prop)k, &out[k], rec[k]);
            if (k == 0) first = ch.index;
        }
        for (size_t q = 0; q < len(*cust); q++) {
            css_cust c = at(*cust, q);
            if (c.state != 2 && !c.winner) continue;
            css_val cv;
            memset(&cv, 0, sizeof cv);
            cv.unit = CSS_UNIT_TEXT;
            cv.tx = c.value;
            css_rec cr;
            cr.word = c.name;
            cr.text = c.value;
            cr.how = c.how;
            cr.winner = c.winner;
            css_put(s, sid, CSS_PROP_CUSTOM, &cv, cr);
        }
        push(ss->first, first);
        if (is_root) { env->root0 = first; css_uf_new_root(); }
        push(ss->fsx, fso);
        const css_val *dv = &out[CSS_PROP_DISPLAY];
        uint8_t lf = css_word_is(dv, "contents") ? (ps && ps < len(ss->lflex) ? at(ss->lflex, ps) : 0)
                     : (uint8_t)(css_word_is(dv, "flex") || css_word_is(dv, "inline-flex") || css_word_is(dv, "grid") || css_word_is(dv, "inline-grid"));
        push(ss->lflex, lf);
    }
    return sid;
}

/* ---- container queries in the cascade: the state kept for layout's restyles ----
   A cascade whose sheets have @container rules or container units keeps, when it ends, what it styled with -- each
   node's style, its estyle, matches and pstyle records, the styles' table and the style sharing's, the initial
   values -- so that css_container_restyle can make a container's subtree's styles again when layout has sized it
   (src/css/css.h), without matching a selector again: each element's matches are kept with the rules whose
   condition failed among them (match.unmet). The next cascade drops it. */
/* each @container's queries, read once a cascade (css_cq_read): a query's cquery, its name's and its condition's spans
   in its prelude, the axes its size features need, whether it has a style query (sty); and its last answer, for the
   container it last asked, while the sizes are as they were (css_cq_epoch: a cascade, or a restyle, begins another) */
typedef struct css_cqi { uint32_t q, na, nl, ca, cl, mnode, mepoch; int axes, memo, sty; } css_cqi;
static uint32_t css_cq_epoch;
typedef struct css_cqx {
    uintptr_t store, doc;           /* the store and the document it is of (their addresses), and the store's revision */
    uint32_t revision;
    int on;
    css_env env;
    css_val initial[CSS_NPROPS];
    css_rec irec[CSS_NPROPS];
    css_styles ss;
    vector<css_skey> se;
    vector<uint32_t> sslots, slists;
    vector<css_vtext> vc;
    vector<uint32_t> nstyle;        /* each node's style */
    vector<uint32_t> eidx;          /* each element's estyle record */
    vector<uint32_t> mfirst, mcount; /* each element's match records (its pseudo-elements' after its own) */
    vector<uint32_t> pfirst, pcount; /* each element's pstyle records */
    vector<uint8_t> rule_cq;        /* each rule: a declaration of it reads a container unit (or a var(), which may) */
    vector<double> known;           /* each node's content box as layout gave it, w and h (-1: none given) */
    vector<double> styled;          /* each container's size its subtree was last made for */
    vector<double> cqs;             /* the container units' bases met: w, h a pair, a style's key the pair's number + 1 */
    vector<css_cqi> items;          /* the @container queries, read (css_cq_read), and each cquery's first and count */
    vector<uint32_t> cqf, cqn;
} css_cqx;
static css_cqx css_cq;
static void css_styles_swap(css_styles *a, css_styles *b) {
    swap(&a->first, &b->first);
    swap(&a->cpool, &b->cpool);
    swap(&a->cfirst, &b->cfirst);
    swap(&a->ccount, &b->ccount);
    swap(&a->tmpl_of, &b->tmpl_of);
    swap(&a->tv, &b->tv);
    swap(&a->tr, &b->tr);
    swap(&a->fsx, &b->fsx);
    swap(&a->lflex, &b->lflex);
}
/* the kept state's buffers freed when a cascade keeps none (the process's end drops the state itself) */
static void css_cq_free(void) {
    css_styles none = {0};
    css_styles_swap(&css_cq.ss, &none);
    vector<css_skey> a;
    vector<uint32_t> b, c, d0, e0, f0, g0, h0, i0;
    vector<css_vtext> v;
    vector<uint8_t> r;
    vector<double> k, l, m;
    vector<css_cqi> qi;
    vector<uint32_t> qf, qn;
    swap(&css_cq.items, &qi);
    swap(&css_cq.cqf, &qf);
    swap(&css_cq.cqn, &qn);
    swap(&css_cq.se, &a);
    swap(&css_cq.sslots, &b);
    swap(&css_cq.slists, &c);
    swap(&css_cq.nstyle, &d0);
    swap(&css_cq.eidx, &e0);
    swap(&css_cq.mfirst, &f0);
    swap(&css_cq.mcount, &g0);
    swap(&css_cq.pfirst, &h0);
    swap(&css_cq.pcount, &i0);
    swap(&css_cq.vc, &v);
    swap(&css_cq.rule_cq, &r);
    swap(&css_cq.known, &k);
    swap(&css_cq.styled, &l);
    swap(&css_cq.cqs, &m);
    css_cq.on = 0;
    css_cq.store = 0;
    css_cq.doc = 0;
}

/* a declaration's text that reads a container unit (2), or a var() whose value may (1); 0 neither. Its bytes tested
   for a q (a unit's second letter) or a ( (var's), the rest only there */
static int css_text_cq(const char *t, size_t n) {
    int r = 0;
    for (size_t i = 1; i < n; i++) {
        char c = t[i];
        if (c == '(') {
            if (i >= 3 && css_lower(t[i - 3]) == 'v' && css_lower(t[i - 2]) == 'a' && css_lower(t[i - 1]) == 'r') r = 1;
            continue;
        }
        if ((c != 'q' && c != 'Q') || i < 2 || css_lower(t[i - 1]) != 'c' || !(css_is_digit(t[i - 2]) || t[i - 2] == '.')) continue;
        size_t e = i - 1;
        while (e < n && css_is_alpha(t[e])) e++;
        if (css_u_box(css_mu_of(t + i - 1, e - i + 1))) return 2;
    }
    return r;
}

/* a style's container-type (its values from c0): 1 inline-size, 2 size, 0 none (normal, scroll-state alone) */
static int css_cq_kind(const css_style *s, uint32_t c0) {
    if (!c0) return 0;
    uint32_t c = c0 + CSS_PROP_CONTAINER_TYPE;
    if (s->cval[c].unit == CSS_UNIT_KEYWORD) return names_is(s, s->cval[c].word, "inline-size", 11) ? 1 : names_is(s, s->cval[c].word, "size", 4) ? 2 : 0;
    if (s->cval[c].unit != CSS_UNIT_TEXT) return 0;
    amb_span sp = s->cval[c].text;
    const char *t = text_ptr(s, sp);
    size_t i = 0, st, ln;
    int k = 0;
    while (css_next_part(t, sp.len, &i, &st, &ln)) {
        if (css_eq_ci(t + st, ln, "inline-size")) k = 1;
        else if (css_eq_ci(t + st, ln, "size")) k = 2;
    }
    return k;
}
/* a style's container-name holds the name q[0, qn) */
static int css_cq_named(const css_style *s, uint32_t c0, const char *q, size_t qn) {
    if (!c0) return 0;
    uint32_t c = c0 + CSS_PROP_CONTAINER_NAME;
    if (s->cval[c].unit != CSS_UNIT_TEXT) return 0;
    amb_span sp = s->cval[c].text;
    const char *t = text_ptr(s, sp);
    size_t i = 0, st, ln;
    while (css_next_part(t, sp.len, &i, &st, &ln)) if (ln == qn && memcmp(t + st, q, qn) == 0) return 1;
    return 0;
}
/* the size layout gave the node x's content box: 1, or 0 when it gave none */
static int css_cq_size_of(const vector<double> *known, uint32_t x, double *w, double *h) {
    if ((size_t)x * 2 + 1 >= len(*known) || at(*known, (size_t)x * 2) < 0) return 0;
    *w = at(*known, (size_t)x * 2);
    *h = at(*known, (size_t)x * 2 + 1);
    return 1;
}


/* the store's @container queries into items, each cquery's first and count by its number (cqf, cqn) */
static void css_cq_read(const css_style *s, vector<css_cqi> *items, vector<uint32_t> *cqf, vector<uint32_t> *cqn) {
    resize(cqf, (size_t)s->cquery_len);
    resize(cqn, (size_t)s->cquery_len);
    for (uint32_t q = 1; q < s->cquery_len; q++) {
        amb_span sp = s->cquery[q].text;
        const char *t = text_ptr(s, sp);
        size_t n = sp.len, a = 0;
        (*cqf)[q] = (uint32_t)len(*items);
        for (;;) {
            size_t b = css_comma(t, n, a), na, nl, ca, cl;
            if (css_cq_split(t + a, b - a, &na, &nl, &ca, &cl)) {
                css_cqi it;
                memset(&it, 0, sizeof it);
                it.q = q;
                it.na = (uint32_t)(a + na);
                it.nl = (uint32_t)nl;
                it.ca = (uint32_t)(a + ca);
                it.cl = (uint32_t)cl;
                css_cqc c;
                memset(&c, 0, sizeof c);
                if (cl) css_cq_cond(s, &c, t + a + ca, cl, 0, 0, &it.axes);
                for (size_t i = 0; i + 6 <= cl && !it.sty; i++) it.sty = css_bytes_eq(t + a + ca + i, "style(", 6, 1);
                push(items, it);
            }
            if (b >= n) break;
            a = b + 1;
        }
        (*cqn)[q] = (uint32_t)len(*items) - at(*cqf, q);
    }
}

/* the query items[k], for the element x (its pseudo-element, when pe): its container -- the nearest ancestor (x itself
   for a pseudo-element) of the name it gives, whose container-type gives the axes its size features need -- found by
   its style (nstyle, first), its condition answered against it (its size as known gave it: unknown without), once
   for the container while the sizes stand. 1 when it holds */
static int css_cq_query(const css_style *s, const net_loader *net, const dom_document *d, const vector<uint32_t> *nstyle,
                        const vector<uint32_t> *first, const vector<double> *known, const css_env *env, uint32_t x, int pe, vector<css_cqi> *items, size_t k) {
    css_cqi it = at(*items, k);
    amb_span sp = s->cquery[it.q].text;
    const char *q = text_ptr(s, sp);
    uint32_t a = pe ? x : dom_flat_element_parent(d, x);
    for (; a; a = dom_flat_element_parent(d, a)) {
        uint32_t sid = a < len(*nstyle) ? at(*nstyle, a) : 0;
        uint32_t c0 = sid && sid < len(*first) ? at(*first, sid) : 0;
        if (!c0) continue;
        if (it.nl && !css_cq_named(s, c0, q + it.na, it.nl)) continue;
        if (it.axes) {
            int kd = css_cq_kind(s, c0), ax = kd == 2 ? 3 : kd == 1 ? 1 : 0;
            if ((ax & it.axes) != it.axes) continue;
        }
        break;
    }
    if (!a) return 0;
    if (!it.cl) return 1;
    if (it.mnode == a && it.mepoch == css_cq_epoch) return it.memo;
    double w, h;
    int sized = css_cq_size_of(known, a, &w, &h);
    (*items)[k].mnode = a;
    (*items)[k].mepoch = css_cq_epoch;
    (*items)[k].memo = 0;
    /* size features alone, of a container layout has not sized: unknown, which is false */
    if (!sized && !it.sty) return 0;
    css_cqc c;
    memset(&c, 0, sizeof c);
    int axes = 0;
    uint32_t sid = at(*nstyle, a);
    c.c0 = at(*first, sid);
    c.w = -1;
    c.h = -1;
    if (sized) {
        int kd = css_cq_kind(s, c.c0);
        c.w = w;
        c.h = kd == 2 ? h : -1;
    }
    c.fs = s->cval[c.c0 + CSS_PROP_FONT_SIZE].num;
    c.rem = env->rem;
    c.eval = 1;
    /* the container units in a query: the small viewport's (Chromium's, where the container has no container) */
    double sw = css_cqw, sh = css_cqh;
    css_cqw = CSS_VIEWPORT_W;
    css_cqh = CSS_VIEWPORT_H;
    /* and a font's, the container's own */
    css_uf_start(1, 0);
    int r;
    do r = css_cq_cond(s, &c, q + it.ca, it.cl, 0, 0, &axes);
    while (css_uf_ask(s, net, c.c0, 0, 0, env->root0, 0));
    css_uf_start(0, 0);
    css_cqw = sw;
    css_cqh = sh;
    (*items)[k].memo = r == 1;
    return r == 1;
}
/* the rule r's @container conditions, its innermost and those it is in, hold for x (its pseudo-element, when pe): one
   query of each at least (items, cqf, cqn: css_cq_read's) */
static int css_cq_rule_holds(const css_style *s, const net_loader *net, const dom_document *d, const vector<uint32_t> *nstyle,
                             const vector<uint32_t> *first, const vector<double> *known, const css_env *env, uint32_t x, int pe, uint32_t r, vector<css_cqi> *items,
                             const vector<uint32_t> *cqf, const vector<uint32_t> *cqn) {
    int guard = 0;
    for (uint32_t q = s->rule[r].container; q && q < len(*cqf) && guard < 64; q = s->cquery[q].parent, guard++) {
        int any = 0;
        for (uint32_t k = at(*cqf, q); k < at(*cqf, q) + at(*cqn, q) && !any; k++)
            if (css_cq_query(s, net, d, nstyle, first, known, env, x, pe, items, k)) any = 1;
        if (!any) return 0;
    }
    return 1;
}
/* the element x's container units' bases (pseudo-elements': pe, x itself among the containers): the content box of
   the nearest container of each axis whose size layout gave, else the small viewport's */
static void css_cq_bases(const css_style *s, const dom_document *d, const vector<uint32_t> *nstyle, const vector<uint32_t> *first,
                         const vector<double> *known, uint32_t x, int pe) {
    double bw = -1, bh = -1;
    for (uint32_t a = pe ? x : dom_flat_element_parent(d, x); a && (bw < 0 || bh < 0); a = dom_flat_element_parent(d, a)) {
        double w, h;
        if (!css_cq_size_of(known, a, &w, &h)) continue;
        uint32_t sid = a < len(*nstyle) ? at(*nstyle, a) : 0;
        uint32_t c0 = sid && sid < len(*first) ? at(*first, sid) : 0;
        int k = css_cq_kind(s, c0);
        if (k && bw < 0) bw = w;
        if (k == 2 && bh < 0) bh = h;
    }
    css_cqw = bw >= 0 ? bw : CSS_VIEWPORT_W;
    css_cqh = bh >= 0 ? bh : CSS_VIEWPORT_H;
}
/* the element's rules (matched) read a container unit, or may (a var()) */
static int css_cq_reads(const vector<uint8_t> *rule_cq, const vector<uint32_t> *matched) {
    for (size_t k = 0; k < len(*matched); k++) {
        uint32_t r = at(*matched, k) & 0xffffff;
        if (r < len(*rule_cq) && at(*rule_cq, r)) return 1;
    }
    return 0;
}
/* the style key's part for container units, the element's rules reading them (reads): the number of its bases' pair
   (css_cqw, css_cqh) + 1; 0 for rules that read none */
static uint32_t css_cq_key(vector<double> *cqs, int reads) {
    if (!reads) return 0;
    for (size_t k = 0; k + 1 < len(*cqs); k += 2)
        if (at(*cqs, k) == css_cqw && at(*cqs, k + 1) == css_cqh) return (uint32_t)(k / 2) + 1;
    push(cqs, css_cqw);
    push(cqs, css_cqh);
    return (uint32_t)(len(*cqs) / 2);
}

/* a matched rule r as the cascade sorts it: its scope's proximity prox (0: in no @scope), the nearer the greater, above
   its number; and the proximity such a key has */
static uint32_t css_match_key(uint32_t prox, uint32_t r) { return (prox ? 256 - prox : 0) << 24 | r; }
static uint32_t css_match_prox(uint32_t key) { return key >> 24 ? 256 - (key >> 24) : 0; }

/* the element x's (pseudo 0) or its pseudo-element pk's candidate rules, its match records from m0 (m1 its end) in
   their order, each one's @container answered again (its record's unmet set as it is), into matched */
static void css_cq_matched(css_style *s, const net_loader *net, const dom_document *d, uint32_t x, uint32_t pk, uint32_t m0, uint32_t m1,
                           vector<uint32_t> *matched) {
    clear(*matched);
    for (uint32_t m = m0; m < m1 && m < s->match_len; m++) {
        if ((uint32_t)s->match[m].pseudo != pk) continue;
        uint32_t r = s->match[m].rule;
        if (s->rule[r].container) {
            int ok = css_cq_rule_holds(s, net, d, &css_cq.nstyle, &css_cq.ss.first, &css_cq.known, &css_cq.env, x, pk != 0, r, &css_cq.items,
                                       &css_cq.cqf, &css_cq.cqn);
            s->match[m].unmet = (uint8_t)!ok;
            if (!ok) continue;
        }
        if (pk || s->rule[r].first_decl) push(matched, css_match_key(s->match[m].proximity, r));
    }
}

/* x's pseudo-elements' styles made again under its style sid, each that changed appended to out */
static void css_cq_pseudos(css_style *s, const net_loader *net, const dom_document *d, uint32_t x, uint32_t sid, vector<uint32_t> *matched, vector<css_cust> *cust,
                           vector<css_restyled> *out) {
    uint32_t p0 = at(css_cq.pfirst, x), pn = at(css_cq.pcount, x), m0 = at(css_cq.mfirst, x), m1 = m0 + at(css_cq.mcount, x);
    for (uint32_t q = p0; q < p0 + pn && q < s->pstyle_len; q++) {
        uint32_t pk = (uint32_t)s->pstyle[q].pseudo;
        css_cq_matched(s, net, d, x, pk, m0, m1, matched);
        int reads = css_cq_reads(&css_cq.rule_cq, matched);
        if (reads) css_cq_bases(s, d, &css_cq.nstyle, &css_cq.ss.first, &css_cq.known, x, 1);
        uint32_t key = css_cq_key(&css_cq.cqs, reads);
        uint32_t psid = css_style_make(s, net, &css_cq.env, &css_cq.ss, &css_cq.se, &css_cq.sslots, &css_cq.slists, matched, sid, 0, css_cq.initial,
                                       css_cq.irec, cust, &css_cq.vc, key);
        css_cqw = -1;
        css_cqh = -1;
        uint32_t first = at(css_cq.ss.first, psid);
        if (pk == CSS_PSEUDO_BEFORE || pk == CSS_PSEUDO_AFTER) {
            uint32_t cc = first + CSS_PROP_CONTENT;
            if (s->cval[cc].unit == CSS_UNIT_KEYWORD && (names_is(s, s->cval[cc].word, "none", 4) || names_is(s, s->cval[cc].word, "normal", 6)))
                first = 0;
        }
        if (s->pstyle[q].style == psid && s->pstyle[q].first == first) continue;
        s->pstyle[q].style = psid;
        s->pstyle[q].first = first;
        css_restyled ch = { x, pk, psid, first };
        push(out, ch);
    }
}

int css_container_restyle(css_style *s, const net_loader *net, const dom_document *d, uint32_t x, double w, double h, vector<css_restyled> *out) {
    if (!css_cq.on || css_cq.store != (uintptr_t)(const void *)s || css_cq.doc != (uintptr_t)(const void *)d || css_cq.revision != s->revision)
        return 0;
    if (x == 0 || x >= d->node_len || x >= len(css_cq.nstyle) || !at(css_cq.nstyle, x)) return 0;
    uint32_t sid = at(css_cq.nstyle, x);
    int kind = css_cq_kind(s, at(css_cq.ss.first, sid));
    if (!kind) return 0;
    if (kind == 1) h = -1;
    size_t nn = (size_t)d->node_len * 2;
    if (len(css_cq.known) < nn) {
        size_t k0 = len(css_cq.known);
        resize(&css_cq.known, nn);
        resize(&css_cq.styled, nn);
        for (size_t k = k0; k < nn; k++) { css_cq.known[k] = -1; css_cq.styled[k] = -1; }
    }
    if (at(css_cq.styled, (size_t)x * 2) == w && at(css_cq.styled, (size_t)x * 2 + 1) == h) return 0;
    css_cq.known[(size_t)x * 2] = w;
    css_cq.known[(size_t)x * 2 + 1] = h;
    css_cq_epoch++;
    css_uf_new_root();
    /* x's subtree in the flat tree; the containers in it are unsized until layout reaches them */
    for (uint32_t y = dom_flat_walk(d, x, x); y; y = dom_flat_walk(d, y, x)) {
        size_t k = (size_t)y * 2;
        css_cq.known[k] = -1;
        css_cq.known[k + 1] = -1;
        css_cq.styled[k] = -1;
        css_cq.styled[k + 1] = -1;
    }
    vector<uint32_t> matched;
    vector<css_cust> cust;
<<<<<<< HEAD
    css_hosted = d->node[x].shadow;
    css_cq_pseudos(s, d, x, sid, &matched, &cust, out);
=======
    css_cq_pseudos(s, net, d, x, sid, &matched, &cust, out);
>>>>>>> main
    for (uint32_t y = dom_flat_walk(d, x, x); y; y = dom_flat_walk(d, y, x)) {
        if (!css_is_element(d, y) || y >= len(css_cq.nstyle) || !at(css_cq.nstyle, y)) continue;
        uint32_t py = dom_flat_element_parent(d, y), ps = py ? at(css_cq.nstyle, py) : 0;
        uint32_t m0 = at(css_cq.mfirst, y), m1 = m0 + at(css_cq.mcount, y);
        css_cq_matched(s, net, d, y, 0, m0, m1, &matched);
        int reads = css_cq_reads(&css_cq.rule_cq, &matched);
        if (reads) css_cq_bases(s, d, &css_cq.nstyle, &css_cq.ss.first, &css_cq.known, y, 0);
        uint32_t key = css_cq_key(&css_cq.cqs, reads);
        css_checks = css_is_check(d, y);
<<<<<<< HEAD
        css_hosted = d->node[y].shadow;
        uint32_t ns = css_style_make(s, &css_cq.env, &css_cq.ss, &css_cq.se, &css_cq.sslots, &css_cq.slists, &matched, ps, 0, css_cq.initial,
=======
        uint32_t ns = css_style_make(s, net, &css_cq.env, &css_cq.ss, &css_cq.se, &css_cq.sslots, &css_cq.slists, &matched, ps, 0, css_cq.initial,
>>>>>>> main
                                     css_cq.irec, &cust, &css_cq.vc, key);
        css_checks = 0;
        css_cqw = -1;
        css_cqh = -1;
        if (ns != at(css_cq.nstyle, y)) {
            css_cq.nstyle[y] = ns;
            uint32_t e = at(css_cq.eidx, y);
            if (e && e < s->estyle_len) {
                s->estyle[e].style = ns;
                s->estyle[e].first = at(css_cq.ss.first, ns);
            }
            css_restyled ch = { y, 0, ns, at(css_cq.ss.first, ns) };
            push(out, ch);
        }
        css_cq_pseudos(s, net, d, y, ns, &matched, &cust, out);
    }
    css_cq.styled[(size_t)x * 2] = w;
    css_cq.styled[(size_t)x * 2 + 1] = h;
    css_cqw = -1;
    css_cqh = -1;
    return 1;
}

/* the page's color scheme (HTML, 4.2.5.4): the first meta name=color-scheme's content that
   is a color-scheme value, as normal uses it; 0 light (none, or none valid), 1 dark */
static int css_page_dark(const dom_document *d) {
    for (uint32_t x = 1; x < d->node_len; x++) {
        if (!css_is_named(d, x, "meta") || !d->node[x].parent) continue;
        uint32_t a = css_attr_of(d, x, "name", 4);
        if (!a || !css_eq_ci(text_ptr(d, d->attr[a].value), d->attr[a].value.len, "color-scheme")) continue;
        uint32_t c = css_attr_of(d, x, "content", 7);
        if (!c) continue;
        amb_span v = d->attr[c].value;
        const char *t = text_ptr(d, v);
        size_t i = 0, e = v.len;
        while (i < e && css_ws(t[i])) i++;
        while (e > i && css_ws(t[e - 1])) e--;
        if (!css_eq_ci(t + i, e - i, "normal") && !css_text_valid(CSS_PROP_COLOR_SCHEME, t + i, e - i)) continue;
        return css_scheme_of(t + i, e - i, 0);
    }
    return 0;
}

/* the element the URL's fragment names: the page's #id (or an a's name), 0 for none */
static uint32_t css_url_target(const css_style *s, const dom_document *doc, const net_loader *net) {
    (void)s;
    for (uint32_t r = 1; r < net->resource_len; r++) {
        if (!net->resource[r].live || net->resource[r].kind != NET_KIND_DOCUMENT) continue;
        amb_span u = net->resource[r].url;
        const char *t = text_ptr(net, u);
        size_t h = 0;
        while (h < u.len && t[h] != '#') h++;
        if (h + 1 >= u.len) return 0;
        char frag[256];
        size_t fn = u.len - h - 1 < sizeof frag ? u.len - h - 1 : sizeof frag - 1;
        memcpy(frag, t + h + 1, fn);
        for (uint32_t x = css_next_in_tree(doc, 1); x; x = css_next_in_tree(doc, x)) {
            if (!css_is_element(doc, x)) continue;
            uint32_t a = css_attr_of(doc, x, "id", 2);
            if (!a && css_is_named(doc, x, "a")) a = css_attr_of(doc, x, "name", 4);
            if (a && doc->attr[a].value.len == fn && memcmp(text_ptr(doc, doc->attr[a].value), frag, fn) == 0) return x;
        }
        return 0;
    }
    return 0;
}

/* ---- shadow trees (CSS Scoping 1, CSS Shadow Parts 1) ----
   A shadow tree's style elements and links make sheets of its own, whose rules match its elements alone,
   their combinators going up to its featureless host (css_up); and three kinds of its rules reach out of it:
   a rule whose subject is :host, :host() or :host-context() matches the host; ::slotted() an element
   assigned to one of its slots (flattened: through a slot assigned to a slot); and a rule of the tree a host
   is in whose subject is ::part() an element of the host's shadow tree whose part attribute names the part,
   or that one in it exports under that name (exportparts), a tree's :host::part() its own. Each such rule's
   sheet has its tree's depth, which orders it in the cascade (css_ctx). */

/* a shadow root's depth: how many shadow trees in the document it is (1 a host's in the document); none
   (~0) when it is not connected */
static uint32_t css_tree_depth(const dom_document *d, uint32_t root) {
    uint32_t dep = 0;
    for (uint32_t r = root, guard = 0; guard < 256; guard++) {
        if (r == 1) return dep;
        uint32_t h = dom_shadow_root_host(d, r);
        if (!h) return ~0u;
        dep++;
        r = dom_tree_root(d, h);
    }
    return ~0u;
}
/* the kinds of a rule that reach out of its tree, by its subject compound */
enum { CSS_SH_NONE, CSS_SH_HOST, CSS_SH_SLOTTED, CSS_SH_PART };
/* where in the compound c (n bytes) the pseudo-element or pseudo-class w (its name, then '(' when it is
   functional) stands at its top level: its offset, or n */
static size_t css_top_pseudo(const char *c, size_t n, const char *w, int element, int fn) {
    size_t wn = strlen(w);
    for (size_t i = 0; i < n;) {
        if (c[i] == '(') { i = css_block_end(c, n, i, '(', ')'); if (i < n) i++; continue; }
        if (c[i] == '[') { i = css_block_end(c, n, i, '[', ']'); if (i < n) i++; continue; }
        if (c[i] != ':') { i++; continue; }
        int el = i + 1 < n && c[i + 1] == ':';
        size_t b = i + (el ? 2 : 1), e = b;
        while (e < n && css_namechar(c[e])) e++;
        int isfn = e < n && c[e] == '(';
        if (el == element && isfn == fn && e - b == wn && css_bytes_eq(c + b, w, wn, 1)) return i;
        i = e > i + 1 ? e : i + 1;
    }
    return n;
}
/* the sheet an @import'ed one is in at last: an importing sheet's rules and its imports' are one set */
static uint32_t css_top_sheet(const css_style *s, uint32_t sh) {
    while (s->sheet[sh].parent) sh = s->sheet[sh].parent;
    return sh;
}
static int css_shadow_kind(const char *c, size_t n) {
    if (!memchr(c, ':', n)) return CSS_SH_NONE;
    if (css_top_pseudo(c, n, "slotted", 1, 1) < n) return CSS_SH_SLOTTED;
    if (css_top_pseudo(c, n, "part", 1, 1) < n) return CSS_SH_PART;
    if (css_top_pseudo(c, n, "host", 0, 0) < n || css_top_pseudo(c, n, "host", 0, 1) < n || css_top_pseudo(c, n, "host-context", 0, 1) < n)
        return CSS_SH_HOST;
    return CSS_SH_NONE;
}
/* where a rule's ::slotted( or ::part( cuts its subject compound, found once in a cascade, not for each element: in got, 1; 2:
   it has none. scoped: its argument names the scoping root (an & or a :scope). of_host: 1 when what is before a ::part() is not
   its own tree's host by name, 2 when it is (0: not asked yet) */
typedef struct css_cut { uint32_t len, aa, an, pa, pn; uint8_t got, scoped, of_host; } css_cut;
static vector<css_cut> css_cuts;
/* the rule r's subject compound cut at its ::slotted( or ::part( (kind's): the rule's parts with the
   subject cut to what comes before it, in ps (np of them); the argument's place in the selector; what
   follows its ) up to the pseudo-element the index cut */
static int css_shadow_cut(const css_style *s, uint32_t r, const vector<css_part> *parts, const vector<css_rx> *rxs, int kind, css_part *ps,
                          uint32_t *np, size_t *aa, size_t *an, size_t *pa, size_t *pn) {
    css_rx rx = at(*rxs, r);
    uint32_t k = rx.nparts & 0xff;
    if (k == 0 || k > CSS_MAXPARTS) return 0;
    for (uint32_t j = 0; j < k; j++) ps[j] = at(*parts, rx.parts + j);
    if (r >= len(css_cuts)) resize(css_cuts, len(*rxs));
    css_cut c = at(css_cuts, r);
    if (!c.got) {
        const char *t = text_ptr(s, s->rule[r].selector);
        size_t cs = ps[k - 1].start, cn = ps[k - 1].len;
        size_t at0 = css_top_pseudo(t + cs, cn, kind == CSS_SH_SLOTTED ? "slotted" : "part", 1, 1), open = cs + at0;
        while (open < cs + cn && t[open] != '(') open++;
        size_t close = at0 < cn ? css_block_end(t, cs + cn, open, '(', ')') : cs + cn;
        c.got = 2;
        if (close < cs + cn) {
            css_cut m = { (uint32_t)at0, (uint32_t)(open + 1), (uint32_t)(close - open - 1), (uint32_t)(close + 1), (uint32_t)(cs + cn - close - 1), 1, 0, 0 };
            c = m;
            c.scoped = (uint8_t)css_nest_names(t + c.aa, c.an);
        }
        css_cuts[r] = c;
    }
    if (c.got == 2) return 0;
    *aa = c.aa;
    *an = c.an;
    *pa = c.pa;
    *pn = c.pn;
    ps[k - 1].len = c.len;
    *np = k;
    return 1;
}
/* where the simple selector that the compound c begins with ends (a * before others is none) */
static size_t css_first_end(const char *c, size_t n) {
    size_t i = css_star(c, n);
    char open = '(';
    if (i < n && c[i] == '[') open = '[';
    else {
        if (i < n && (c[i] == '&' || c[i] == '*')) return i + 1;
        while (i < n && (c[i] == '#' || c[i] == '.' || c[i] == ':')) i++;
        i = css_name_end(c, n, i);
        if (i >= n || c[i] != '(') return i;
    }
    i = css_block_end(c, n, i, open, open == '[' ? ']' : ')');
    return i < n ? i + 1 : n;
}
/* the subject compound of a list s[0, n) of one selector: its length, and *a its place; 0 for a list of more, or of none */
static size_t css_lone(const char *s, size_t n, size_t *a) {
    css_part ps[CSS_MAXPARTS];
    size_t k = css_comma(s, n, 0) < n ? 0 : css_split(s, n, ps, CSS_MAXPARTS);
    if (!k) return 0;
    *a = ps[k - 1].start;
    return ps[k - 1].len;
}
/* what files a rule in Chromium's rule sets, by its subject compound c: a key (an id, a class, an attribute, a type, a
   pseudo-class with a set of its own), a :host pseudo-class, or nothing. The one selector of an :is() or a :where() files it as
   the simple selector its subject begins with does, and so the one scoping root of its @scope (scope) for a :scope (measured) */
enum { CSS_FILED_ANY, CSS_FILED_KEY, CSS_FILED_HOST };
static int css_filed(const css_style *s, uint32_t scope, const char *c, size_t n, int depth) {
    static const char *const sets[] = { "focus", "focus-visible", "link", "any-link", "visited", "root" };
    css_key k[1];
    if (depth > CSS_MAX_NESTING) return CSS_FILED_ANY;
    if (depth) n = css_first_end(c, n);
    if (css_compound_keys(c, n, k, 1)) return CSS_FILED_KEY;
    for (size_t i = 0; i < n;) {
        if (c[i] != ':') { i++; continue; }
        size_t b = ++i, a = 0, m = 0, e = 0;
        while (i < n && css_namechar(c[i])) i++;
        const char *w = c + b;
        size_t wn = i - b;
        int fn = i < n && c[i] == '(', got = CSS_FILED_ANY;
        if (fn && (e = css_block_end(c, n, i, '(', ')')) >= n) return CSS_FILED_ANY;
        if (css_eq_ci(w, wn, "host") || css_eq_ci(w, wn, "host-context")) return CSS_FILED_HOST;
        if (fn && (css_eq_ci(w, wn, "is") || css_eq_ci(w, wn, "where")) && (m = css_lone(c + i + 1, e - i - 1, &a)))
            got = css_filed(s, scope, c + i + 1 + a, m, depth + 1);
        else if (!fn && scope && css_eq_ci(w, wn, "scope")) {
            const char *t = text_ptr(s, s->cscope[scope].start);
            if ((m = css_lone(t, s->cscope[scope].start.len, &a))) got = css_filed(s, s->cscope[scope].parent, t + a, m, depth + 1);
        } else if (!fn) for (size_t j = 0; j < sizeof sets / sizeof sets[0]; j++) if (css_eq_ci(w, wn, sets[j])) return CSS_FILED_KEY;
        if (got != CSS_FILED_ANY) return got;
        if (fn) i = e + 1;
    }
    return CSS_FILED_ANY;
}
/* the subject compound c names a host with the simple selector it begins with (measured: with no other): a & or a :scope (the
   root of an @scope may be the host); an :is() (or its like), :not() or :has() with a & or a :scope anywhere in it; a function with a
   selector whose own subject begins with a :host pseudo-class or with such a function. in: c is in a function's argument, where
   that alone is asked */
static int css_names_host(const char *c, size_t n, int in) {
    size_t i = css_star(c, n), b = i + 1, e = b;
    if (in > CSS_MAX_NESTING || i >= n) return 0;
    if (c[i] == '&') return !in;
    if (c[i] != ':') return 0;
    while (e < n && css_namechar(c[e])) e++;
    const char *w = c + b;
    size_t wn = e - b;
    if (css_eq_ci(w, wn, "host") || css_eq_ci(w, wn, "host-context")) return in > 0;
    if (e >= n || c[e] != '(') return !in && css_eq_ci(w, wn, "scope");
    size_t z = css_block_end(c, n, e, '(', ')');
    if (!in && (css_eq_ci(w, wn, "is") || css_eq_ci(w, wn, "where") || css_eq_ci(w, wn, "-webkit-any") || css_eq_ci(w, wn, "not") || css_eq_ci(w, wn, "has")))
        for (size_t j = e + 1; j < z; j++) {
            if (c[j] == '&') return 1;
            if (c[j] == '"' || c[j] == '\'') j = css_string_end(c, z, j);
            else if (c[j] == '\\') j++;
            else if (c[j] == ':' && z - j > 5 && css_eq_ci(c + j + 1, 5, "scope") && !css_namechar(c[j + 6])) return 1;
        }
    for (size_t a = e + 1; a < z;) {
        size_t q = css_comma(c, z, a), p = 0;
        while (a < q && (css_ws(c[a]) || c[a] == '>' || c[a] == '+' || c[a] == '~')) a++;
        size_t m = css_lone(c + a, q - a, &p);
        if (m && css_names_host(c + a + p, m, in + 1)) return 1;
        a = q + 1;
    }
    return 0;
}
/* the rule r of a shadow tree, filed under nothing, its subject compound c, has its tree's host asked the rules of its sheet
   that are: it names a host, as it is written (a nested rule's & among it) */
static int css_opens_host(const css_style *s, uint32_t r, const char *c, size_t n) {
    uint32_t nest = s->rule[r].nest;
    if (n == 14 && !memcmp(c, ":where(:scope)", 14)) return s->rule[r].first_decl != 0;       /* an @scope's own declarations */
    if (!nest) return css_names_host(c, n, 0);
    const char *t = text_ptr(s, s->cnest[nest].text);
    for (size_t tn = s->cnest[nest].text.len, a = 0; a < tn;) {
        size_t q = css_comma(t, tn, a), p = 0;
        while (a < q && (css_ws(t[a]) || t[a] == '>' || t[a] == '+' || t[a] == '~')) a++;
        size_t m = css_lone(t + a, q - a, &p);
        if (m && css_names_host(t + a + p, m, 0)) return 1;
        a = q + 1;
    }
    return 0;
}
/* a ::slotted() rule r of the slot sl's tree matches x, assigned to it: the compound before it (and the rest of the
   selector) the slot as its tree sees it, its argument x, in which no element is the scoping root; in an @scope, below a
   scoping root of x's (*prox): to the roots' selectors, and the limits', the slot's host is as any element is, or, where the
   argument names the root, as its tree sees it (measured) */
static uint32_t css_slotted_matches(const css_style *s, const dom_document *d, uint32_t x, uint32_t sl, uint32_t tree, const css_mstate *ms,
                                    uint32_t r, const vector<css_part> *parts, const vector<css_rx> *rxs, uint32_t *prox) {
    css_part ps[CSS_MAXPARTS];
    uint32_t np;
    size_t aa, an, pa, pn;
    *prox = 0;
    if (!css_shadow_cut(s, r, parts, rxs, CSS_SH_SLOTTED, ps, &np, &aa, &an, &pa, &pn) || pn) return 0;
    const char *t = text_ptr(s, s->rule[r].selector);
    css_mstate m2 = *ms, m3 = *ms;
    m2.tree = tree;
    m2.host = dom_shadow_root_host(d, tree);
    m2.pe = 1;
    m3.tree = 0;
    m3.host = 0;
    m3.pe = 1;
    m3.scope = CSS_NO_SCOPE;
    const css_mstate *up = at(css_cuts, r).scoped ? &m2 : ms;
    css_trial tr = css_trial_of(s, r);
    int ok;
    do {
        ok = css_compound(d, x, &m3, t + aa, an, 1, &tr.budget) &&
             (s->rule[r].scope ? css_scoped_match(s, d, x, up, sl, &m2, r, ps, np, prox, &tr.budget) : css_parts_match(d, sl, &m2, t, ps, np, 0, &tr.budget));
    } while (css_trial_again(&tr, s, r, ok));
    return ok ? 1 | (at(*rxs, r).nparts & ~0xffu) : 0;
}
static int css_has_word(const char *list, size_t ln, const char *w, size_t wn) { return css_has_token(list, ln, w, wn, 0); }
/* the compound s[0, n) before a ::part() is one that the rules of the part's own tree may have there, of its host: a :host
   pseudo-class is among its own simple selectors, or those of an :is() or a :where() of one selector (as Chromium has it) */
static int css_part_of_host(const char *s, size_t n) {
    for (size_t i = 0; i < n;) {
        if (s[i] != ':') { i = s[i] == '\\' ? css_escape_end(s, n, i) : i + 1; continue; }
        size_t b = ++i;
        while (i < n && css_namechar(s[i])) i++;
        size_t w = i - b, e = i < n && s[i] == '(' ? css_block_end(s, n, i, '(', ')') : i;
        if (css_eq_ci(s + b, w, "host") || css_eq_ci(s + b, w, "host-context")) return 1;
        if (e > i && e < n && (css_eq_ci(s + b, w, "is") || css_eq_ci(s + b, w, "where")) && css_comma(s + i + 1, e - i - 1, 0) == e - i - 1 &&
            css_part_of_host(s + i + 1, e - i - 1)) return 1;
        i = e > i ? e + 1 : i;
    }
    return 0;
}
/* a ::part() rule r (of the tree tree) matches x, a part of host's shadow tree under the names nm (a
   space between each): the compound before it the host, as tree sees it (its own featureless, by :host
   alone; in an @scope, below a scoping root), each part name it gives among nm, what follows it (pseudo-classes) x. own_part: x's own tree is tree */
static uint32_t css_part_matches(const css_style *s, const dom_document *d, uint32_t x, uint32_t host, uint32_t tree, const css_mstate *ms, uint32_t r,
                                 int own_part, const vector<css_part> *parts, const vector<css_rx> *rxs, const vector<char> *nm, uint32_t *prox) {
    css_part ps[CSS_MAXPARTS];
    uint32_t np;
    size_t aa, an, pa, pn;
    if (!css_shadow_cut(s, r, parts, rxs, CSS_SH_PART, ps, &np, &aa, &an, &pa, &pn)) return 0;
    const char *t = text_ptr(s, s->rule[r].selector);
    for (size_t i = aa; i < aa + an;) {
        while (i < aa + an && css_ws(t[i])) i++;
        size_t b = i;
        while (i < aa + an && !css_ws(t[i])) i++;
        if (i > b && !css_has_word(data(*nm), len(*nm), t + b, i - b)) return 0;
    }
    if (own_part && !at(css_cuts, r).of_host) css_cuts[r].of_host = (uint8_t)(1 + css_part_of_host(t + ps[np - 1].start, ps[np - 1].len));
    if (own_part && at(css_cuts, r).of_host == 1) return 0;
    css_mstate m2 = *ms, m3 = *ms;
    m2.tree = tree;
    m2.host = tree ? dom_shadow_root_host(d, tree) : 0;
    m2.pe = 1;
    m3.tree = 0;
    m3.host = 0;
    *prox = 0;
    css_trial tr = css_trial_of(s, r);
    int ok;
    do {
        ok = (!pn || css_compound(d, x, &m3, t + pa, pn, 1, &tr.budget)) &&
             (s->rule[r].scope ? css_scoped_match(s, d, host, &m2, 0, &m2, r, ps, np, prox, &tr.budget) : css_parts_match(d, host, &m2, t, ps, np, 0, &tr.budget));
    } while (css_trial_again(&tr, s, r, ok));
    return ok ? 1 | (at(*rxs, r).nparts & ~0xffu) : 0;
}
/* the names host's exportparts (CSS Shadow Parts 1, 4.2) gives the parts nm of its shadow tree in the tree
   it is in: each inner name of nm a pair names (inner, or inner: outer) as its outer one; into out */
static void css_export_parts(const dom_document *d, uint32_t host, const vector<char> *nm, vector<char> *out) {
    clear(*out);
    uint32_t ea = css_attr_of(d, host, "exportparts", 11);
    if (!ea) return;
    amb_span v = d->attr[ea].value;
    const char *t = text_ptr(d, v);
    size_t i = 0;
    while (i < v.len) {
        size_t e = i;
        while (e < v.len && t[e] != ',') e++;
        size_t a = i, colon = i;
        while (colon < e && t[colon] != ':') colon++;
        while (a < colon && css_ws(t[a])) a++;
        size_t ae = colon;
        while (ae > a && css_ws(t[ae - 1])) ae--;
        size_t b = colon < e ? colon + 1 : a, be = colon < e ? e : ae;
        while (b < be && css_ws(t[b])) b++;
        while (be > b && css_ws(t[be - 1])) be--;
        if (ae > a && be > b && css_has_word(data(*nm), len(*nm), t + a, ae - a)) {
            if (len(*out)) push(*out, ' ');
            append_range(*out, t + b, be - b);
        }
        i = e + 1;
    }
}

css_status css_set_state(css_style *s, dom_document *doc, css_state_kind kind, uint32_t node) {
    if (node == 0 || node >= doc->node_len || !doc->node[node].live || doc->node[node].kind != DOM_NODE_KIND_ELEMENT) return CSS_WRONG_KIND;
    css_state_h h = state_new(s);
    s->state[h.index].kind = kind;
    s->state[h.index].node = node_handle(doc, node);
    s->revision++;
    return CSS_OK;
}

/* what the page's scripts made of x's sheet (the CSS Object Model's, src/css/cssom.h's registry):
   bits of CSS_OMS_SKIP, it is disabled or of media that do not match; CSS_OMS_MEDIA, its media
   are the registry's (matched); CSS_OMS_TEXT, its rules' text is t, read in place of its own */
enum { CSS_OMS_SKIP = 1, CSS_OMS_MEDIA = 2, CSS_OMS_TEXT = 4 };
static int css_om_sheet_of(const dom_document *doc, uint32_t x, vector<char> *t) {
    uint32_t flags = 0;
    vector<char> media;
    if (!css_om_reg_owner(doc, x, doc->node[x].gen, &flags, &media, t)) return 0;
    if (flags & CSS_OMR_DISABLED) return CSS_OMS_SKIP;
    int r = 0;
    if (flags & CSS_OMR_MEDIA) {
        if (len(media) && !css_media_matches(data(media), len(media))) return CSS_OMS_SKIP;
        r |= CSS_OMS_MEDIA;
    }
    if (flags & CSS_OMR_TEXT) r |= CSS_OMS_TEXT;
    return r;
}
/* whether a style element's type is CSS's (HTML 4.2.6, update a style block): absent, empty or
   text/css ASCII case-insensitively, as it is written; another type's text is no sheet */
static int css_style_type_ok(const dom_document *doc, uint32_t x) {
    uint32_t ta = css_attr_of(doc, x, "type", 4);
    if (!ta) return 1;
    amb_span v = doc->attr[ta].value;
    return v.len == 0 || css_eq_ci(text_ptr(doc, v), v.len, "text/css");
}
/* the sheets a tree adopted (a document's, tree 1; a shadow root's, its node), in their order
   after the tree's own (CSS Cascade 5, 6.1): each enabled one whose media match, read as the
   tree's, its URLs against its base URL */
static void css_om_adopted_read(css_style *s, net_loader *net, const dom_document *doc, uint32_t tree) {
    uint32_t n = css_om_reg_adopted_count(doc, tree);
    /* the root of their @scopes without roots: a shadow tree's host; the document's are at none (as Chromium) */
    dom_node_h host = { 0, 0, 0 };
    if (tree != 1) host = node_handle(doc, dom_shadow_root_host(doc, tree));
    for (uint32_t i = 0; i < n; i++) {
        uint32_t flags = 0;
        vector<char> media, base, t;
        css_om_reg_adopted_at(doc, tree, i, &flags, &media, &base, &t);
        if (flags & CSS_OMR_DISABLED) continue;
        if (len(media) && !css_media_matches(data(media), len(media))) continue;
        push(base, 0);
        css_sheet_read(s, net, CSS_ORIGIN_AUTHOR, data(t), len(t), data(base), 0, 0, 0, data(base), host, net_encoding());
    }
}
/* the root of the @scopes without roots of the sheet x, a style element or a link, makes (Cascade 6, 2.5.1): the element x is
   in, or the host at the top of a shadow tree */
static dom_node_h css_sheet_host(const dom_document *doc, uint32_t x) {
    dom_node_h none = { 0, 0, 0 };
    uint32_t p = doc->node[x].parent;
    if (!css_is_element(doc, p)) p = p ? dom_shadow_root_host(doc, p) : 0;
    return p ? node_handle(doc, p) : none;
}

/* what the matches of a cascade have kept is let go, and what they may cost is as at its start */
static void css_match_forget(void) {
    css_match_more = CSS_MATCH_MORE;
    css_heavy = (vector<uint8_t>){0};
    css_cuts = (vector<css_cut>){0};
    css_memo_reset();
}

css_status css_cascade(css_style *s, dom_document *doc, net_loader *net) {
    css_match_forget();
    /* the user agent's sheet (and in quirks mode its additions), then the document's style
       elements and linked sheets, in tree order */
    css_ua_load(s);
    css_quirks = css_doc_quirks(doc);
    if (css_quirks) {
        css_quirk_ua = 1;
        css_parse_sheet(s, CSS_ORIGIN_USER_AGENT, css_ua_quirks_sheet, sizeof css_ua_quirks_sheet - 1);
        css_quirk_ua = 0;
    }
    /* the user agent's rules are the HTML elements' (its sheet is in the HTML namespace) */
    uint32_t ua_end = (uint32_t)s->rule_len;
    /* a quirks-mode document's own sheets and style attributes are read with its quirky values */
    css_quirk_read = css_quirks;
    /* the page's URL: the base its style elements' @imports and fonts resolve against */
    char page[4096];
    page[0] = 0;
    for (uint32_t r = 1; net && r < net->resource_len && !page[0]; r++)
        if (net->resource[r].live && net->resource[r].kind == NET_KIND_DOCUMENT) {
            amb_span fu = net->resource[r].final_url;
            snprintf(page, sizeof page, "%.*s", (int)fu.len, text_ptr(net, fu));
        }
    /* what the page's scripts changed of its sheets, when they changed any */
    int om_any = css_om_reg_any(doc);
    for (uint32_t x = css_next_in_tree(doc, 1); x; x = css_next_in_tree(doc, x)) {
        int link = css_is_named(doc, x, "link");
        if (!css_is_named(doc, x, "style") && !css_is_svg_named(doc, x, "style") && !link) continue;
        if (!link && !css_style_type_ok(doc, x)) continue;
        /* a link that is disabled has no sheet (Chromium drops it the moment the attribute is set) */
        if (link && css_attr_of(doc, x, "disabled", 8)) continue;
        vector<char> omt;
        int om = om_any ? css_om_sheet_of(doc, x, &omt) : 0;
        if (om & CSS_OMS_SKIP) continue;
        uint32_t ma = css_attr_of(doc, x, "media", 5);
        if (!(om & CSS_OMS_MEDIA) && ma && !css_media_matches(text_ptr(doc, doc->attr[ma].value), doc->attr[ma].value.len)) continue;
        if (link) {
            uint32_t r = net ? css_linked_sheet(net, x) : 0;
            if (!r) continue;
            char base[4096];
            amb_span fu = net->resource[r].final_url;
            snprintf(base, sizeof base, "%.*s", (int)fu.len, text_ptr(net, fu));
            /* in its own encoding, else its document's */
            size_t bom;
            int enc = css_sheet_encoding(net, r, net_encoding(), &bom);
            vector<char> body;
            if (om & CSS_OMS_TEXT) append_range(body, data(omt), len(omt));
            else css_sheet_text(net, r, enc, bom, &body);
            css_sheet_read(s, net, CSS_ORIGIN_AUTHOR, data(body), len(body), base, 0, 0, 0, base, css_sheet_host(doc, x), enc);
            continue;
        }
        vector<char> t;
        if (om & CSS_OMS_TEXT) append_range(t, data(omt), len(omt));
        else
            for (uint32_t ch = doc->node[x].first_child; ch; ch = doc->node[ch].next_sibling)
                if (doc->node[ch].kind == DOM_NODE_KIND_TEXT) append_range(t, text_ptr(doc, doc->node[ch].data), doc->node[ch].data.len);
        css_sheet_read(s, net, CSS_ORIGIN_AUTHOR, data(t), len(t), 0, 0, 0, 0, page, css_sheet_host(doc, x), net_encoding());
    }
    if (om_any) css_om_adopted_read(s, net, doc, 1);
    /* each connected shadow tree's style elements and linked sheets, in its tree's order, read as its own */
    dom_flatten(doc);
    for (uint32_t sr = 1; sr < doc->shadow_len; sr++) {
        if (!doc->shadow[sr].live) continue;
        uint32_t root = doc->shadow[sr].root;
        uint32_t dep = root && root < doc->node_len && doc->node[root].live ? css_tree_depth(doc, root) : ~0u;
        if (dep == ~0u) continue;
        css_read_tree = node_handle(doc, root);
        css_read_depth = dep;
        for (uint32_t x = css_next_under(doc, root, root); x; x = css_next_under(doc, x, root)) {
            int link = css_is_named(doc, x, "link");
            if (!css_is_named(doc, x, "style") && !css_is_svg_named(doc, x, "style") && !link) continue;
            if (!link && !css_style_type_ok(doc, x)) continue;
            if (link && css_attr_of(doc, x, "disabled", 8)) continue;
            vector<char> omt;
            int om = om_any ? css_om_sheet_of(doc, x, &omt) : 0;
            if (om & CSS_OMS_SKIP) continue;
            uint32_t ma = css_attr_of(doc, x, "media", 5);
            if (!(om & CSS_OMS_MEDIA) && ma && !css_media_matches(text_ptr(doc, doc->attr[ma].value), doc->attr[ma].value.len)) continue;
            if (link) {
                uint32_t r = net ? css_linked_sheet(net, x) : 0;
                if (!r) continue;
                char base[4096];
                amb_span fu = net->resource[r].final_url;
                snprintf(base, sizeof base, "%.*s", (int)fu.len, text_ptr(net, fu));
                vector<char> body;
                if (om & CSS_OMS_TEXT) append_range(body, data(omt), len(omt));
                else append_range(body, bytes_ptr(net, net->resource[r].body), net->resource[r].body.len);
                css_sheet_read(s, net, CSS_ORIGIN_AUTHOR, data(body), len(body), base, 0, 0, 0, base, css_sheet_host(doc, x), net_encoding());
                continue;
            }
            vector<char> t;
            if (om & CSS_OMS_TEXT) append_range(t, data(omt), len(omt));
            else
                for (uint32_t ch = doc->node[x].first_child; ch; ch = doc->node[ch].next_sibling)
                    if (doc->node[ch].kind == DOM_NODE_KIND_TEXT) append_range(t, text_ptr(doc, doc->node[ch].data), doc->node[ch].data.len);
            css_sheet_read(s, net, CSS_ORIGIN_AUTHOR, data(t), len(t), 0, 0, 0, 0, page, css_sheet_host(doc, x), net_encoding());
        }
        if (om_any) css_om_adopted_read(s, net, doc, root);
    }
    dom_node_h no_tree = { 0, 0, 0 };
    css_read_tree = no_tree;
    css_read_depth = 0;
    css_quirk_read = 0;
    /* the cascade layers' order, now every sheet has named its layers */
    css_layer_rank(s, 0, 1);
    uint32_t shared = (uint32_t)s->rule_len;
    /* container queries: whether a rule is in an @container or reads a container unit (cq_on: some do, or a style
       attribute reads one), so that the state layout's restyles need is kept */
    vector<uint8_t> rule_cq;
    int cq_on = 0;
    css_cqw = -1;
    css_cqh = -1;
    resize(rule_cq, (size_t)s->rule_len);
    for (uint32_t r = ua_end; r < s->rule_len; r++) {
        if (s->rule[r].container) cq_on = 1;
        for (uint32_t dc = s->rule[r].first_decl; dc; dc = s->decl[dc].next) {
            amb_span tx = s->decl[dc].text;
            int k = css_text_cq(text_ptr(s, tx), tx.len);
            if (k) rule_cq[r] = 1;
            if (k == 2) cq_on = 1;
        }
    }
    uint32_t style_atom = names_find(doc, "style", 5);
    for (uint32_t x = 1; x < doc->node_len && !cq_on && style_atom; x++) {
        if (!doc->node[x].live || doc->node[x].kind != DOM_NODE_KIND_ELEMENT) continue;
        for (uint32_t a = doc->node[x].first_attr; a && !cq_on; a = doc->attr[a].next)
            if (doc->attr[a].name == style_atom && css_text_cq(text_ptr(doc, doc->attr[a].value), doc->attr[a].value.len) == 2) cq_on = 1;
    }
    vector<uint32_t> eidx, mfirst, mcount, pfirst, pcount, cqf, cqn;
    vector<double> noknown, cqs;
    vector<css_cqi> cqitems;
    if (cq_on) {
        css_cq_read(s, &cqitems, &cqf, &cqn);
        css_cq_epoch++;
        resize(eidx, (size_t)doc->node_len);
        resize(mfirst, (size_t)doc->node_len);
        resize(mcount, (size_t)doc->node_len);
        resize(pfirst, (size_t)doc->node_len);
        resize(pcount, (size_t)doc->node_len);
    }
    if (!css_ready) css_order_make();
    css_env env;
    memset(&env, 0, sizeof env);
    env.rem = css_font_px;
    env.page_dark = css_page_dark(doc);
    /* the web fonts' families whose font was fetched: each a word of env.faces, lower case
       and without its spaces, as font-family's names are matched */
    for (uint32_t fi = 1; fi < s->face_len; fi++) {
        if (!s->face[fi].font.index) continue;
        amb_span fam = s->face[fi].family;
        size_t k = strlen(env.faces);
        if (k + fam.len + 2 >= sizeof env.faces) break;
        if (k) env.faces[k++] = ' ';
        for (uint32_t q = 0; q < fam.len; q++) {
            char c = text_ptr(s, fam)[q];
            if (!css_ws(c)) env.faces[k++] = css_lower(c);
        }
        env.faces[k] = 0;
    }
    /* each property's initial value, computed (currentcolor black, a border's medium 3px:
       made the element's in css_element), and what it records */
    css_val initial[CSS_NPROPS];
    css_rec irec[CSS_NPROPS];
    vector<css_vtext> vc;
    resize(vc, CSS_VTEXT);
    for (int k = 0; k < CSS_NPROPS; k++) {
        css_val v;
        size_t il = strlen(css_pdefs[k].init);
        if (!css_longhand((css_prop)k, css_pdefs[k].init, il, &v)) css_word_val(&v, css_pdefs[k].init);
        if (v.unit == CSS_UNIT_TEXT) v.tx = text_add(s, css_pdefs[k].init, il);
        initial[k] = v;
    }
    /* the default font size the reader chose: the root's, which the page's inherit */
    initial[CSS_PROP_FONT_SIZE].num = css_font_px;
    css_par ipar;
    css_par_of(s, 0, initial, &ipar);
    for (int k = 0; k < CSS_NPROPS; k++) {
        css_val v = initial[k];
        css_compute(s, &env, (css_prop)k, &v, &ipar, initial);
        initial[k] = v;
        irec[k] = css_value_rec(s, &v, CSS_HOW_INITIAL, 0, &vc);
    }
    /* font-family's initial value: the reader's standard family, Chromium's "Times New Roman" on Linux (its face serif) */
    irec[CSS_PROP_FONT_FAMILY].text = text_add(s, "\"Times New Roman\"", 17);
    initial[CSS_PROP_FONT_FAMILY].tx = irec[CSS_PROP_FONT_FAMILY].text;
    /* each property's initial value, for the reasoner to derive the values no declaration gave */
    uint32_t iv_color = 0;
    for (int k = 0; k < CSS_NPROPS; k++) {
        css_initval_h ih = initval_new(s);
        if (k == CSS_PROP_COLOR) iv_color = ih.index;
        s->initval[ih.index].prop = (css_prop)k;
        s->initval[ih.index].unit = initial[k].unit;
        s->initval[ih.index].color = initial[k].color;
        s->initval[ih.index].text = irec[k].text;
    }
    /* the styles, from 1 (style 0 a row unused), and each element's */
    css_styles ss = {0};
    resize(&ss.first, 1);
    resize(&ss.fsx, 1);
    resize(&ss.lflex, 1);
    resize(&ss.cfirst, 1);
    resize(&ss.ccount, 1);
    vector<css_skey> se;
    vector<uint32_t> sslots;
    vector<uint32_t> slists;
    vector<uint32_t> nstyle;
    resize(nstyle, (size_t)doc->node_len);
    size_t scap = 16;
    while (scap < 2 * (size_t)doc->node_len + 2) scap *= 2;
    resize(sslots, scap);
    vector<uint32_t> matched;
    vector<uint64_t> pmatched;          /* the pseudo-elements' rules: pseudo << 32 | css_match_key() */
    vector<css_cust> cust;
    /* the page's state: what css_set_state recorded, and the target the URL's fragment names */
    css_mstate ms;
    memset(&ms, 0, sizeof ms);
    for (uint32_t q = 1; q < s->state_len; q++) {
        uint32_t nx = s->state[q].node.index;
        css_state_kind k = s->state[q].kind;
        if (k == CSS_STATE_KIND_HOVER) ms.hover = nx;
        else if (k == CSS_STATE_KIND_FOCUS) ms.focus = nx;
        else if (k == CSS_STATE_KIND_FOCUS_VISIBLE) ms.focus_visible = nx;
        else if (k == CSS_STATE_KIND_ACTIVE) ms.active = nx;
        else ms.target = nx;
    }
    if (!ms.target && net) ms.target = css_url_target(s, doc, net);
    /* -internal-quirk-inherit: color's initial value until the body's colour is known */
    int body_seen = 0;
    env.quirk_color = initial[CSS_PROP_COLOR].color;
    /* the shared rules' index, and each element's filters: its ancestors' keys, its own */
    vector<css_part> parts;
    vector<css_rx> rxs;
    vector<css_bucket> bk;
    vector<uint32_t> slots;
    vector<css_bent> be;
    css_index_rules(s, shared, &parts, &rxs, &bk, &slots, &be);
    uint32_t univ = css_bucket_find(&bk, &slots, CSS_KEY_UNIVERSAL, 0, css_key_hash(CSS_KEY_UNIVERSAL, "", 0));
    /* each author rule's tree (its shadow root; 0 the document's), and the rules that reach out of their trees,
       by kind (css_shadow_kind): matched apart, not in the walk's buckets */
    vector<uint32_t> rtree, xhost, xany, xslot, xpart;
    vector<uint8_t> rkind, opens;       /* opens: the sheets whose rules filed under nothing (xany) a host is asked (css_opens_host) */
    resize(rtree, (size_t)shared);
    resize(rkind, (size_t)shared);
    resize(opens, (size_t)s->sheet_len);
    for (uint32_t r = ua_end; r < shared; r++) {
        uint32_t sh = s->rule[r].sheet;
        rtree[r] = sh && sh < s->sheet_len ? s->sheet[sh].tree.index : 0;
        css_rx rx = at(rxs, r);
        uint32_t np = rx.nparts & 0xff;
        if (s->rule[r].keyframes || !np) continue;
        css_part sp = at(parts, rx.parts + np - 1);
        const char *sc = text_ptr(s, s->rule[r].selector) + sp.start;
        int kd = css_shadow_kind(sc, sp.len);
        rkind[r] = (uint8_t)kd;
        if (kd == CSS_SH_SLOTTED && rtree[r]) push(xslot, r);
        else if (kd == CSS_SH_PART) push(xpart, r);
        else if (rtree[r]) {
            int f = css_filed(s, s->rule[r].scope, sc, sp.len, 0);
            if (f == CSS_FILED_KEY) continue;
            if (css_host_allows(sc, sp.len, 0)) { if (f == CSS_FILED_HOST) push(xhost, r); else push(xany, r); }
            if (f == CSS_FILED_ANY && css_opens_host(s, r, sc, sp.len)) opens[css_top_sheet(s, sh)] = 1;
        }
    }
    for (size_t q = 0; q < len(xany); q++) if (opens[css_top_sheet(s, s->rule[at(xany, q)].sheet)]) push(xhost, at(xany, q));
    uint64_t allkeys[4] = { ~0ull, ~0ull, ~0ull, ~0ull };
    /* a document with no shadow root has none of this to do: every rule of its own tree, none reaching out */
    int scoped = doc->shadow_len > 1;
    /* each node's tree (its shadow root, 0 the document's) and that tree's depth, found as the walk meets it */
    vector<uint32_t> tsc, tdp;
    resize(tsc, (size_t)doc->node_len);
    resize(tdp, (size_t)doc->node_len);
    uint32_t hint_sheets[CSS_CTX_DEPTHS];
    vector<uint32_t> tmap;                          /* the tables whose attributes ask something of their parts */
    vector<css_tparts> tparts;
    memset(hint_sheets, 0, sizeof hint_sheets);
    vector<uint32_t> inline_sheets;                     /* the style attributes', by their tree's root */
    resize(inline_sheets, scoped ? (size_t)doc->node_len : 1);
    vector<char> pnames, pnext;
    uint32_t id_atom = names_find(doc, "id", 2), class_atom = names_find(doc, "class", 5);
    vector<uint64_t> anc;
    vector<uint64_t> selfk;
    resize(anc, (size_t)doc->node_len * 4);
    resize(selfk, (size_t)doc->node_len * 4);
    /* the flat tree's elements (src/dom/dom.h), each under its parent there, whose values it inherits */
    for (uint32_t x = dom_flat_walk(doc, 1, 1); x; x = dom_flat_walk(doc, x, 1)) {
        if (scoped) {
            uint32_t up = doc->node[x].parent, uh = up ? dom_shadow_root_host(doc, up) : 0;
            if (uh) { tsc[x] = up; tdp[x] = at(tdp, uh) + 1; }
            else if (up) { tsc[x] = at(tsc, up); tdp[x] = at(tdp, up); }
        }
        if (!css_is_element(doc, x)) continue;
        clear(matched);
        clear(pmatched);
        uint32_t px = dom_flat_element_parent(doc, x);
        /* the rules of x's own tree, matched with its host featureless */
        uint32_t xt = scoped ? at(tsc, x) : 0;
        ms.tree = xt;
        ms.host = xt ? dom_shadow_root_host(doc, xt) : 0;
        uint64_t am[4], om[4];
        for (int q = 0; q < 4; q++) am[q] = px ? at(anc, (size_t)px * 4 + q) | at(selfk, (size_t)px * 4 + q) : 0;
        memset(om, 0, sizeof om);
        uint32_t kk[CSS_MAX_KEYS], kl[CSS_MAX_KEYS], kh[CSS_MAX_KEYS], heads[CSS_MAX_KEYS + 1], seen[CSS_MAX_KEYS + 1];
        int nk = css_element_keys(doc, x, id_atom, class_atom, kk, kl, kh, CSS_MAX_KEYS);
        int nb = 0;
        uint32_t first_rule = doc->node[x].ns == DOM_NAMESPACE_HTML ? 1 : ua_end;
        if (nk < 0) {
            /* more keys than the index keeps: every rule is tried, and the filter is full */
            for (int q = 0; q < 4; q++) om[q] = ~0ull;
            for (uint32_t r = first_rule; r < shared; r++)
                {
                    if (s->rule[r].keyframes || (scoped && r >= ua_end && (at(rtree, r) != xt || at(rkind, r)))) continue;
                    uint32_t prox, mk = css_rule_matches(s, doc, x, &ms, r, &parts, &rxs, am, &prox);
                    if (mk == 1) push(matched, css_match_key(prox, r));
                    else if (mk) push(pmatched, (uint64_t)(mk >> 8) << 32 | css_match_key(prox, r));
                }
        } else {
            for (int q = 0; q < nk; q++) css_bloom_add(om, kh[q]);
            if (univ) { heads[nb] = at(bk, univ - 1).head; seen[nb] = univ; nb++; }
            for (int q = 0; q < nk; q++) {
                uint32_t b = css_bucket_find(&bk, &slots, kk[q], kl[q], kh[q]);
                int dup = b == 0;
                for (int z = 0; z < nb && !dup; z++) if (seen[z] == b) dup = 1;
                if (dup) continue;
                heads[nb] = at(bk, b - 1).head;
                seen[nb] = b;
                nb++;
            }
            /* the buckets' rules merged back into the rules' order, each once */
            uint32_t last = 0;
            for (;;) {
                uint32_t r = 0;
                int bi = -1;
                for (int q = 0; q < nb; q++) {
                    if (!heads[q]) continue;
                    uint32_t hr = at(be, heads[q]).rule;
                    if (r == 0 || hr < r) { r = hr; bi = q; }
                }
                if (bi < 0) break;
                heads[bi] = at(be, heads[bi]).next;
                if (r == last) continue;
                last = r;
                if (scoped && r >= ua_end && (at(rtree, r) != xt || at(rkind, r))) continue;
                if (r >= first_rule) {
                    uint32_t prox, mk = css_rule_matches(s, doc, x, &ms, r, &parts, &rxs, am, &prox);
                    if (mk == 1) push(matched, css_match_key(prox, r));
                    else if (mk) push(pmatched, (uint64_t)(mk >> 8) << 32 | css_match_key(prox, r));
                }
            }
        }
        for (int q = 0; q < 4; q++) { anc[(size_t)x * 4 + q] = am[q]; selfk[(size_t)x * 4 + q] = om[q]; }
        /* the rules of the shadow tree x hosts that may be asked of it (css_names_host, css_host_allows) */
        uint32_t own_root = scoped ? doc->node[x].shadow : 0;
        for (size_t q = 0; own_root && q < len(xhost); q++) {
            uint32_t r = at(xhost, q);
            if (at(rtree, r) != own_root) continue;
            css_mstate mh = ms;
            mh.tree = own_root;
            mh.host = x;
            uint32_t prox, mk = css_rule_matches(s, doc, x, &mh, r, &parts, &rxs, allkeys, &prox);
            if (mk == 1) push(matched, css_match_key(prox, r));
            else if (mk) push(pmatched, (uint64_t)(mk >> 8) << 32 | css_match_key(prox, r));
        }
        /* the ::slotted() rules of each slot x is assigned to, flattened */
        for (uint32_t sl = scoped ? doc->node[x].slot : 0, guard = 0; sl && len(xslot) && guard < 64; sl = doc->node[sl].slot, guard++) {
            uint32_t st = at(tsc, sl);
            for (size_t q = 0; q < len(xslot); q++) {
                uint32_t r = at(xslot, q);
                if (at(rtree, r) != st) continue;
                uint32_t prox, mk = css_slotted_matches(s, doc, x, sl, st, &ms, r, &parts, &rxs, &prox);
                if (mk == 1) push(matched, css_match_key(prox, r));
                else if (mk) push(pmatched, (uint64_t)(mk >> 8) << 32 | css_match_key(prox, r));
            }
        }
        /* the ::part() rules of the trees around x's, by its part names and those its hosts export them as */
        uint32_t pa = xt && len(xpart) ? css_attr_of(doc, x, "part", 4) : 0;
        if (pa && doc->attr[pa].value.len) {
            clear(pnames);
            append_range(pnames, text_ptr(doc, doc->attr[pa].value), doc->attr[pa].value.len);
            uint32_t root = xt, host = ms.host;
            for (int level = 0; host && len(pnames) && level < 64; level++) {
                uint32_t outer = at(tsc, host);
                for (size_t q = 0; q < len(xpart); q++) {
                    uint32_t r = at(xpart, q), rt = at(rtree, r);
                    if (rt != outer && !(level == 0 && rt == root)) continue;   /* :host::part(), of its own parts alone */
                    uint32_t prox, mk = css_part_matches(s, doc, x, host, rt, &ms, r, rt != outer, &parts, &rxs, &pnames, &prox);
                    if (mk == 1) push(matched, css_match_key(prox, r));
                    else if (mk) push(pmatched, (uint64_t)(mk >> 8) << 32 | css_match_key(prox, r));
                }
                if (!outer) break;
                css_export_parts(doc, host, &pnames, &pnext);
                swap(&pnames, &pnext);
                root = outer;
                host = dom_shadow_root_host(doc, outer);
            }
        }
        /* the cascade's order of the rules matched apart: their own (css_ctx and the rest sort them) */
        if (own_root || doc->node[x].slot || pa) {
            vector<uint32_t> sorted;
            for (size_t q = 0; q < len(matched); q++) push(sorted, at(matched, q));
            for (size_t q = 1; q < len(sorted); q++)
                for (size_t z = q; z > 0 && (at(sorted, z - 1) & 0xffffff) > (at(sorted, z) & 0xffffff); z--) {
                    uint32_t tmp = at(sorted, z);
                    sorted[z] = at(sorted, z - 1);
                    sorted[z - 1] = tmp;
                }
            swap(&matched, &sorted);
            vector<uint64_t> psorted;
            for (size_t q = 0; q < len(pmatched); q++) push(psorted, at(pmatched, q));
            for (size_t q = 1; q < len(psorted); q++)
                for (size_t z = q; z > 0 && (at(psorted, z - 1) & 0xffffff) > (at(psorted, z) & 0xffffff); z--) {
                    uint64_t tmp = at(psorted, z);
                    psorted[z] = at(psorted, z - 1);
                    psorted[z - 1] = tmp;
                }
            swap(&pmatched, &psorted);
        }
        /* its own rules, in a sheet of its tree's depth (its style attribute's, of its tree) */
        uint32_t dk = !scoped ? 0 : at(tdp, x) < CSS_CTX_DEPTHS ? at(tdp, x) : CSS_CTX_DEPTHS - 1;
        css_own_depth = dk;
        dom_node_h nowhere = { 0, 0, 0 };
        css_own_tree = xt ? node_handle(doc, xt) : nowhere;
        uint32_t hs = hint_sheets[dk], is = at(inline_sheets, xt);
        css_element_hints(s, doc, net, x, &hs, &matched, &tmap, &tparts);
        css_quirk_read = css_quirks;
        css_style_attr(s, doc, x, &is, &matched);
        css_quirk_read = 0;
        hint_sheets[dk] = hs;
        inline_sheets[xt] = is;
        css_own_depth = 0;
        /* an element's own rules (its hints', its style attribute's): whether they read a container unit */
        while (cq_on && len(rule_cq) < s->rule_len) {
            uint32_t r = (uint32_t)len(rule_cq);
            uint8_t k = 0;
            for (uint32_t dc = s->rule[r].first_decl; dc && !k; dc = s->decl[dc].next) {
                amb_span tx = s->decl[dc].text;
                k = css_text_cq(text_ptr(s, tx), tx.len) != 0;
            }
            push(rule_cq, k);
        }
        dom_node_h nh = node_handle(doc, x);
        uint32_t m0 = (uint32_t)s->match_len;
        size_t kept = 0;
        for (size_t k = 0; k < len(matched); k++) {
            uint32_t r = at(matched, k) & 0xffffff;
            css_match_h m = match_new(s);
            s->match[m.index].node = nh;
            s->match[m.index].rule = r;
            s->match[m.index].proximity = css_match_prox(at(matched, k));
            /* a rule in an @container whose condition does not hold for the element: a match, unmet, not applied */
            if (cq_on && s->rule[r].container && !css_cq_rule_holds(s, net, doc, &nstyle, &ss.first, &noknown, &env, x, 0, r, &cqitems, &cqf, &cqn)) {
                s->match[m.index].unmet = 1;
                continue;
            }
            if (s->rule[r].first_decl) matched[kept++] = at(matched, k);
        }
        resize(matched, kept);
        /* the element's style: the one its matched rules under its parent's style made, or a new one */
        uint32_t ps = px ? at(nstyle, px) : 0;
        int reads = cq_on && css_cq_reads(&rule_cq, &matched);
        if (reads) css_cq_bases(s, doc, &nstyle, &ss.first, &noknown, x, 0);
        css_checks = css_is_check(doc, x);
<<<<<<< HEAD
        css_hosted = own_root;
        uint32_t sid = css_style_make(s, &env, &ss, &se, &sslots, &slists, &matched, ps, px == 0, initial, irec, &cust, &vc, css_cq_key(&cqs, reads));
=======
        uint32_t sid = css_style_make(s, net, &env, &ss, &se, &sslots, &slists, &matched, ps, px == 0, initial, irec, &cust, &vc, css_cq_key(&cqs, reads));
>>>>>>> main
        css_checks = 0;
        css_cqw = -1;
        css_cqh = -1;
        nstyle[x] = sid;
        if (px == 0 && s->cval[at(ss.first, sid) + CSS_PROP_COLOR_SCHEME].color == CSS_CANVAS_DARK) {
            /* the root in the dark scheme: color's initial value, CanvasText, is white there,
               for color: initial below it and for the reasoner's initial values */
            initial[CSS_PROP_COLOR].color = 0xffffffff;
            if (!body_seen) env.quirk_color = 0xffffffff;
            irec[CSS_PROP_COLOR] = css_value_rec(s, &initial[CSS_PROP_COLOR], CSS_HOW_INITIAL, 0, &vc);
            s->initval[iv_color].color = 0xffffffff;
            s->initval[iv_color].text = irec[CSS_PROP_COLOR].text;
        }
        /* the document's body element (the root html element's first body child): its colour
           the quirks sheet's tables take */
        if (!body_seen && px && doc->node[px].parent == 1 && css_is_named(doc, px, "html") && css_is_named(doc, x, "body")) {
            body_seen = 1;
            env.quirk_color = s->cval[at(ss.first, sid) + CSS_PROP_COLOR].color;
        }
        css_estyle_h eh = estyle_new(s);
        s->estyle[eh.index].node = nh;
        s->estyle[eh.index].style = sid;
        s->estyle[eh.index].first = at(ss.first, sid);
        /* its pseudo-elements': the rules that matched each, under the element's style */
        uint32_t p0 = (uint32_t)s->pstyle_len;
        for (uint32_t pk = CSS_PSEUDO_BEFORE; pk <= CSS_PSEUDO_PLACEHOLDER && len(pmatched); pk++) {
            clear(matched);
            for (size_t q = 0; q < len(pmatched); q++) if (at(pmatched, q) >> 32 == pk) push(matched, (uint32_t)at(pmatched, q));
            if (!len(matched)) continue;
            size_t pkept = 0;
            for (size_t q = 0; q < len(matched); q++) {
                uint32_t r = at(matched, q) & 0xffffff;
                css_match_h m = match_new(s);
                s->match[m.index].node = nh;
                s->match[m.index].rule = r;
                s->match[m.index].pseudo = (css_pseudo)pk;
                s->match[m.index].proximity = css_match_prox(at(matched, q));
                if (!cq_on) continue;
                if (s->rule[r].container && !css_cq_rule_holds(s, net, doc, &nstyle, &ss.first, &noknown, &env, x, 1, r, &cqitems, &cqf, &cqn)) {
                    s->match[m.index].unmet = 1;
                    continue;
                }
                matched[pkept++] = at(matched, q);
            }
            if (cq_on) resize(matched, pkept);
            int preads = cq_on && css_cq_reads(&rule_cq, &matched);
            if (preads) css_cq_bases(s, doc, &nstyle, &ss.first, &noknown, x, 1);
            uint32_t psid = css_style_make(s, net, &env, &ss, &se, &sslots, &slists, &matched, sid, 0, initial, irec, &cust, &vc, css_cq_key(&cqs, preads));
            css_cqw = -1;
            css_cqh = -1;
            uint32_t pfirst0 = at(ss.first, psid);
            /* a ::before or an ::after whose content is none (or normal) is not generated: under container queries its
               record is kept, its first value none, for a restyle to generate it */
            if (pk == CSS_PSEUDO_BEFORE || pk == CSS_PSEUDO_AFTER) {
                uint32_t cc = pfirst0 + CSS_PROP_CONTENT;
                if (s->cval[cc].unit == CSS_UNIT_KEYWORD && (names_is(s, s->cval[cc].word, "none", 4) || names_is(s, s->cval[cc].word, "normal", 6))) {
                    if (!cq_on) continue;
                    pfirst0 = 0;
                }
            }
            css_pstyle_h ph = pstyle_new(s);
            s->pstyle[ph.index].node = nh;
            s->pstyle[ph.index].pseudo = (css_pseudo)pk;
            s->pstyle[ph.index].style = psid;
            s->pstyle[ph.index].first = pfirst0;
        }
        if (cq_on) {
            eidx[x] = eh.index;
            mfirst[x] = m0;
            mcount[x] = (uint32_t)s->match_len - m0;
            pfirst[x] = p0;
            pcount[x] = (uint32_t)s->pstyle_len - p0;
        }
    }
    s->revision++;
    /* the state layout's restyles need, kept (src/css/css.h: css_container_restyle); the last cascade's dropped */
    if (cq_on) {
            css_cq.store = (uintptr_t)(const void *)s;
        css_cq.doc = (uintptr_t)(const void *)doc;
        css_cq.revision = s->revision;
        memcpy(&css_cq.env, &env, sizeof env);
        memcpy(css_cq.initial, initial, sizeof initial);
        memcpy(css_cq.irec, irec, sizeof irec);
        css_styles_swap(&css_cq.ss, &ss);
        swap(&css_cq.se, &se);
        swap(&css_cq.sslots, &sslots);
        swap(&css_cq.slists, &slists);
        swap(&css_cq.vc, &vc);
        swap(&css_cq.nstyle, &nstyle);
        swap(&css_cq.eidx, &eidx);
        swap(&css_cq.mfirst, &mfirst);
        swap(&css_cq.mcount, &mcount);
        swap(&css_cq.pfirst, &pfirst);
        swap(&css_cq.pcount, &pcount);
        swap(&css_cq.rule_cq, &rule_cq);
        swap(&css_cq.cqs, &cqs);
        swap(&css_cq.items, &cqitems);
        swap(&css_cq.cqf, &cqf);
        swap(&css_cq.cqn, &cqn);
        swap(&css_cq.known, &noknown);
        vector<double> nostyled;
        swap(&css_cq.styled, &nostyled);
        clear(css_cq.known);
        css_cq.on = 1;
    } else if (css_cq.on) css_cq_free();
    css_cqw = -1;
    css_cqh = -1;
    css_match_forget();
    return CSS_OK;
}
