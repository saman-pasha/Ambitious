%% The text of an HTML element as it is rendered (src/script/texts.c, over src/layout/text.c).
area(texts).

interface('HTMLElement', [innerText, outerText]).
interface('HTMLScriptElement', [innerText = case('HTMLElement_innerText')]).
