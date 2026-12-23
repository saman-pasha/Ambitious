%% The elements: which names are of which interface, and what each interface has of its own (src/script/elements.c).
area(elements).

%% ---- the members ----

mixin('HTMLOrForeign', [dataset = same, style = same, tabIndex, focus, blur]).
interface('HTMLElement', [
    'HTMLOrForeign', handlers, title = reflect(string), lang = reflect(string), translate, dir = reflect(enum([ltr, rtl, auto]), '', ''),
    hidden, offsetParent, offsetTop, offsetLeft, offsetWidth, offsetHeight, innerText, click]).
interface('SVGElement', ['HTMLOrForeign', handlers]).
interface('MathMLElement', ['HTMLOrForeign', handlers]).
interface('HTMLUnknownElement', []).

interface('HTMLAnchorElement', [name = reflect(string), rel = reflect(string), type = reflect(string), href = reflect(url)]).
interface('HTMLAreaElement', [alt = reflect(string), rel = reflect(string), href = reflect(url)]).
interface('HTMLBaseElement', [href]).
interface('HTMLBodyElement', [handlers]).
interface('HTMLButtonElement', [
    disabled = reflect(boolean), name = reflect(string), type = reflect(enum([submit, reset, button]), '', submit), value = reflect(string)]).
interface('HTMLDataElement', [value = reflect(string)]).
interface('HTMLDataListElement', [options = same]).
interface('HTMLDetailsElement', [name = reflect(string)]).
interface('HTMLDivElement', [align = reflect(string)]).
interface('HTMLEmbedElement', [align = reflect(string), name = reflect(string), src = reflect(url), type = reflect(string)]).
interface('HTMLFieldSetElement', [disabled = reflect(boolean), name = reflect(string), type, elements = same]).
interface('HTMLFormElement', [
    action, method = reflect(enum([get, post, dialog]), '', get), name = reflect(string), rel = reflect(string), elements = same,
    length, iterator]).
properties('HTMLFormElement', first).
interface('HTMLFrameElement', [name = reflect(string), src = reflect(url)]).
interface('HTMLFrameSetElement', [handlers, rows = reflect(string)]).
interface('HTMLHRElement', [align = reflect(string)]).
interface('HTMLHeadingElement', [align = reflect(string)]).
interface('HTMLIFrameElement', [align = reflect(string), contentDocument, contentWindow, name = reflect(string), src = reflect(url)]).
interface('HTMLImageElement', [align = reflect(string), alt = reflect(string), name = reflect(string), src = reflect(url)]).
interface('HTMLInputElement', [
    align = reflect(string), alt = reflect(string), checked, defaultChecked = reflect(boolean, checked), disabled = reflect(boolean),
    maxLength = reflect(limited, '', -1), minLength = reflect(limited, '', -1), name = reflect(string), placeholder = reflect(string),
    readOnly = reflect(boolean), required = reflect(boolean), size = reflect(positive, '', 20), src = reflect(url),
    type = reflect(enum([text, hidden, search, tel, url, email, password, date, month, week, time, 'datetime-local', number, range, color,
                         checkbox, radio, file, submit, image, reset, button]), '', text),
    value]).
interface('HTMLLIElement', [type = reflect(string), value = reflect(long)]).
interface('HTMLLabelElement', [htmlFor = reflect(string, for)]).
interface('HTMLLegendElement', [align = reflect(string)]).
interface('HTMLLinkElement', [
    disabled = reflect(boolean), href = reflect(url), media = reflect(string), rel = reflect(string), type = reflect(string)]).
interface('HTMLMapElement', [name = reflect(string)]).
interface('HTMLMediaElement', [src = reflect(url)]).
interface('HTMLMetaElement', [media = reflect(string), name = reflect(string)]).
interface('HTMLMeterElement', [value = reflect(double)]).
interface('HTMLOListElement', [start = reflect(long, '', 1), type = reflect(string)]).
interface('HTMLObjectElement', [align = reflect(string), name = reflect(string), type = reflect(string)]).
interface('HTMLOptGroupElement', [disabled = reflect(boolean)]).
interface('HTMLOptionElement', [disabled = reflect(boolean), selected = reflect(boolean), value]).
interface('HTMLOutputElement', [htmlFor = reflect(string, for), name = reflect(string), type, value]).
interface('HTMLParagraphElement', [align = reflect(string)]).
interface('HTMLParamElement', [name = reflect(string), type = reflect(string), value = reflect(string)]).
interface('HTMLProgressElement', [max = reflect(amount, '', 1), value = reflect(double)]).
interface('HTMLScriptElement', [
    async, defer = reflect(boolean), htmlFor = reflect(string, for), src, textContent, innerText = case('HTMLScriptElement_textContent'),
    text = case('HTMLScriptElement_textContent'),
    type = reflect(string)]).
interface('HTMLSelectElement', [
    disabled = reflect(boolean), name = reflect(string), options = same, required = reflect(boolean), type, value]).
interface('HTMLSlotElement', [name = reflect(string)]).
interface('HTMLSourceElement', [media = reflect(string), src = reflect(url), type = reflect(string)]).
interface('HTMLStyleElement', [disabled, media = reflect(string), type = reflect(string)]).
interface('HTMLTableCaptionElement', [align = reflect(string)]).
interface('HTMLTableCellElement', [
    align = reflect(string), bgColor = reflect(legacy), colSpan = reflect(clamped(1, 1000), '', 1),
    rowSpan = reflect(clamped(0, 65534), '', 1)]).
interface('HTMLTableColElement', [align = reflect(string)]).
interface('HTMLTableElement', [align = reflect(string), rows = same, tBodies = same]).
interface('HTMLTableRowElement', [align = reflect(string), cells = same]).
interface('HTMLTableSectionElement', [align = reflect(string), rows = same]).
interface('HTMLTemplateElement', [htmlFor = reflect(string, for)]).
interface('HTMLTextAreaElement', [
    cols = reflect(fallback, '', 20), disabled = reflect(boolean), maxLength = reflect(limited, '', -1),
    minLength = reflect(limited, '', -1), name = reflect(string), placeholder = reflect(string), readOnly = reflect(boolean),
    required = reflect(boolean), rows = reflect(fallback, '', 2), type, value = case('HTMLInputElement_value')]).
interface('HTMLTrackElement', [src = reflect(url)]).
interface('HTMLUListElement', [type = reflect(string)]).
interface('SVGScriptElement', [async = reflect(boolean), type = reflect(string)]).
interface('SVGStyleElement', [
    disabled = case('HTMLStyleElement_disabled'), media = reflect(string), title = reflect(string), type = reflect(string)]).

%% ---- the names ----

%% HTML's: every other name is an HTMLUnknownElement (one with a hyphen, a custom element's, an HTMLElement)
tags('HTMLElement', [
    abbr, acronym, address, article, aside, b, basefont, bdi, bdo, big, center, cite, code, dd, dfn, dt, em, figcaption, figure, footer,
    header, hgroup, i, kbd, main, mark, nav, nobr, noembed, noframes, noscript, plaintext, rb, rp, rt, rtc, ruby, s, samp, search, section,
    small, strike, strong, sub, summary, sup, tt, u, var, wbr]).
tags('HTMLAnchorElement', [a]).
tags('HTMLAreaElement', [area]).
tags('HTMLAudioElement', [audio]).
tags('HTMLBRElement', [br]).
tags('HTMLBaseElement', [base]).
tags('HTMLBodyElement', [body]).
tags('HTMLButtonElement', [button]).
tags('HTMLCanvasElement', [canvas]).
tags('HTMLDListElement', [dl]).
tags('HTMLDataElement', [data]).
tags('HTMLDataListElement', [datalist]).
tags('HTMLDetailsElement', [details]).
tags('HTMLDialogElement', [dialog]).
tags('HTMLDirectoryElement', [dir]).
tags('HTMLDivElement', [div]).
tags('HTMLEmbedElement', [embed]).
tags('HTMLFieldSetElement', [fieldset]).
tags('HTMLFontElement', [font]).
tags('HTMLFormElement', [form]).
tags('HTMLFrameElement', [frame]).
tags('HTMLFrameSetElement', [frameset]).
tags('HTMLHRElement', [hr]).
tags('HTMLHeadElement', [head]).
tags('HTMLHeadingElement', [h1, h2, h3, h4, h5, h6]).
tags('HTMLHtmlElement', [html]).
tags('HTMLIFrameElement', [iframe]).
tags('HTMLImageElement', [img]).
tags('HTMLInputElement', [input]).
tags('HTMLLIElement', [li]).
tags('HTMLLabelElement', [label]).
tags('HTMLLegendElement', [legend]).
tags('HTMLLinkElement', [link]).
tags('HTMLMapElement', [map]).
tags('HTMLMarqueeElement', [marquee]).
tags('HTMLMenuElement', [menu]).
tags('HTMLMetaElement', [meta]).
tags('HTMLMeterElement', [meter]).
tags('HTMLModElement', [del, ins]).
tags('HTMLOListElement', [ol]).
tags('HTMLObjectElement', [object]).
tags('HTMLOptGroupElement', [optgroup]).
tags('HTMLOptionElement', [option]).
tags('HTMLOutputElement', [output]).
tags('HTMLParagraphElement', [p]).
tags('HTMLParamElement', [param]).
tags('HTMLPictureElement', [picture]).
tags('HTMLPreElement', [pre, listing, xmp]).
tags('HTMLProgressElement', [progress]).
tags('HTMLQuoteElement', [blockquote, q]).
tags('HTMLScriptElement', [script]).
tags('HTMLSelectElement', [select]).
tags('HTMLSlotElement', [slot]).
tags('HTMLSourceElement', [source]).
tags('HTMLSpanElement', [span]).
tags('HTMLStyleElement', [style]).
tags('HTMLTableCaptionElement', [caption]).
tags('HTMLTableCellElement', [td, th]).
tags('HTMLTableColElement', [col, colgroup]).
tags('HTMLTableElement', [table]).
tags('HTMLTableRowElement', [tr]).
tags('HTMLTableSectionElement', [thead, tbody, tfoot]).
tags('HTMLTemplateElement', [template]).
tags('HTMLTextAreaElement', [textarea]).
tags('HTMLTimeElement', [time]).
tags('HTMLTitleElement', [title]).
tags('HTMLTrackElement', [track]).
tags('HTMLUListElement', [ul]).
tags('HTMLVideoElement', [video]).

%% SVG's: every other name is an SVGElement
svg('SVGAElement', [a]).
svg('SVGAnimateElement', [animate]).
svg('SVGAnimateMotionElement', [animateMotion]).
svg('SVGAnimateTransformElement', [animateTransform]).
svg('SVGCircleElement', [circle]).
svg('SVGClipPathElement', [clipPath]).
svg('SVGDefsElement', [defs]).
svg('SVGDescElement', [desc]).
svg('SVGEllipseElement', [ellipse]).
svg('SVGFEBlendElement', [feBlend]).
svg('SVGFEColorMatrixElement', [feColorMatrix]).
svg('SVGFEComponentTransferElement', [feComponentTransfer]).
svg('SVGFECompositeElement', [feComposite]).
svg('SVGFEConvolveMatrixElement', [feConvolveMatrix]).
svg('SVGFEDiffuseLightingElement', [feDiffuseLighting]).
svg('SVGFEDisplacementMapElement', [feDisplacementMap]).
svg('SVGFEDistantLightElement', [feDistantLight]).
svg('SVGFEDropShadowElement', [feDropShadow]).
svg('SVGFEFloodElement', [feFlood]).
svg('SVGFEFuncAElement', [feFuncA]).
svg('SVGFEFuncBElement', [feFuncB]).
svg('SVGFEFuncGElement', [feFuncG]).
svg('SVGFEFuncRElement', [feFuncR]).
svg('SVGFEGaussianBlurElement', [feGaussianBlur]).
svg('SVGFEImageElement', [feImage]).
svg('SVGFEMergeElement', [feMerge]).
svg('SVGFEMergeNodeElement', [feMergeNode]).
svg('SVGFEMorphologyElement', [feMorphology]).
svg('SVGFEOffsetElement', [feOffset]).
svg('SVGFEPointLightElement', [fePointLight]).
svg('SVGFESpecularLightingElement', [feSpecularLighting]).
svg('SVGFESpotLightElement', [feSpotLight]).
svg('SVGFETileElement', [feTile]).
svg('SVGFETurbulenceElement', [feTurbulence]).
svg('SVGFilterElement', [filter]).
svg('SVGForeignObjectElement', [foreignObject]).
svg('SVGGElement', [g]).
svg('SVGImageElement', [image]).
svg('SVGLineElement', [line]).
svg('SVGLinearGradientElement', [linearGradient]).
svg('SVGMPathElement', [mpath]).
svg('SVGMarkerElement', [marker]).
svg('SVGMaskElement', [mask]).
svg('SVGMetadataElement', [metadata]).
svg('SVGPathElement', [path]).
svg('SVGPatternElement', [pattern]).
svg('SVGPolygonElement', [polygon]).
svg('SVGPolylineElement', [polyline]).
svg('SVGRadialGradientElement', [radialGradient]).
svg('SVGRectElement', [rect]).
svg('SVGSVGElement', [svg]).
svg('SVGScriptElement', [script]).
svg('SVGSetElement', [set]).
svg('SVGStopElement', [stop]).
svg('SVGStyleElement', [style]).
svg('SVGSwitchElement', [switch]).
svg('SVGSymbolElement', [symbol]).
svg('SVGTSpanElement', [tspan]).
svg('SVGTextElement', [text]).
svg('SVGTextPathElement', [textPath]).
svg('SVGTitleElement', [title]).
svg('SVGUseElement', [use]).
svg('SVGViewElement', [view]).
