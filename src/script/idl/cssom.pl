%% The CSS Object Model: sheets, rules, declarations, media lists (src/script/cssom.c).
area(cssom).

mixin('StyleTree', [styleSheets = same, adoptedStyleSheets]).
interface('Document', ['StyleTree']).
interface('ShadowRoot', ['StyleTree']).
interface('HTMLStyleElement', [sheet]).
interface('HTMLLinkElement', [sheet = case('HTMLStyleElement_sheet')]).
interface('SVGStyleElement', [sheet = case('HTMLStyleElement_sheet')]).

interface('StyleSheet', [type, href, ownerNode, parentStyleSheet, title, media = forwards(mediaText), disabled]).
interface('CSSStyleSheet', [
    constructor, ownerRule, cssRules, rules = case('CSSStyleSheet_cssRules'), insertRule, deleteRule, addRule, removeRule,
    replace = promise, replaceSync]).

interface('StyleSheetList', [length, item, iterator]).
interface('CSSRuleList', [length = case('StyleSheetList_length'), item = case('StyleSheetList_item'), iterator]).
interface('MediaList', [
    length = case('StyleSheetList_length'), item = case('StyleSheetList_item'), iterator, mediaText, appendMedium, deleteMedium, toString]).
properties('StyleSheetList', last).
properties('CSSRuleList', last).
properties('MediaList', last).

interface('CSSRule', [type, cssText, parentRule, parentStyleSheet]).
mixin('RuleName', [name]).
mixin('RuleStyle', [style = forwards(cssText)]).
mixin('RuleGroup', [cssRules, insertRule, deleteRule]).
interface('CSSGroupingRule', ['RuleGroup']).
interface('CSSConditionRule', [conditionText]).
interface('CSSMediaRule', [media = forwards(mediaText)]).
interface('CSSSupportsRule', []).
interface('CSSContainerRule', [containerName, containerQuery]).
interface('CSSStyleRule', ['RuleGroup', 'RuleStyle', selectorText]).
interface('CSSLayerBlockRule', ['RuleName']).
interface('CSSLayerStatementRule', [nameList = same]).
interface('CSSImportRule', [href, media = forwards(mediaText, case('CSSMediaRule_media')), styleSheet, layerName, supportsText]).
interface('CSSFontFaceRule', ['RuleStyle']).
interface('CSSKeyframesRule', [
    'RuleName', cssRules = case('RuleGroup_cssRules'), length, appendRule, deleteRule, findRule, iterator]).
properties('CSSKeyframesRule', last).
interface('CSSKeyframeRule', ['RuleStyle', keyText]).
interface('CSSPageRule', ['RuleStyle', selectorText = case('CSSStyleRule_selectorText')]).
interface('CSSMarginRule', ['RuleName', 'RuleStyle']).
interface('CSSNamespaceRule', [namespaceURI, prefix]).
interface('CSSPropertyRule', ['RuleName', syntax, inherits, initialValue]).
interface('CSSCounterStyleRule', [
    'RuleName', system, symbols, additiveSymbols, negative, prefix, suffix, range, pad, speakAs, fallback]).
interface('CSSScopeRule', [start, end]).
interface('CSSStartingStyleRule', []).
interface('CSSFontFeatureValuesRule', [fontFamily]).
interface('CSSFontPaletteValuesRule', ['RuleName', fontFamily = case('CSSFontFeatureValuesRule_fontFamily'), basePalette, overrideColors]).
interface('CSSViewTransitionRule', [navigation, types = same]).
interface('CSSPositionTryRule', ['RuleName', 'RuleStyle']).
interface('CSSNestedDeclarations', ['RuleStyle']).

%% an element's style, a rule's, a computed style: each property of CSS's a property of its own
interface('CSSStyleDeclaration', [
    cssText, length, parentRule, cssFloat, item, getPropertyPriority, getPropertyValue, removeProperty, setProperty, iterator]).
properties('CSSStyleDeclaration', last).

%% the traps of adoptedStyleSheets' observable array
natives([adopted_set, adopted_delete, adopted_define]).
