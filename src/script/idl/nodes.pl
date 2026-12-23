%% The DOM's nodes, their collections, the window and the page's plainest objects (src/script/script.c).
area(nodes).

interface('EventTarget', [addEventListener, removeEventListener, dispatchEvent]).

interface('Node', [
    nodeType, nodeName, isConnected, ownerDocument, parentNode, parentElement, childNodes = same, firstChild, lastChild,
    previousSibling, nextSibling, nodeValue, textContent, appendChild, cloneNode, contains, hasChildNodes, insertBefore,
    removeChild, replaceChild]).

mixin('ParentNode', [
    children = same, firstElementChild, lastElementChild, childElementCount, append, prepend, replaceChildren, querySelector,
    querySelectorAll]).
mixin('ChildNode', [remove, before, after, replaceWith]).
mixin('NonDocumentTypeChildNode', [previousElementSibling, nextElementSibling]).
mixin('GetElements', [getElementsByTagName, getElementsByClassName]).

interface('CharacterData', ['ChildNode', 'NonDocumentTypeChildNode', data, length]).
interface('Text', []).
interface('Comment', []).
interface('DocumentType', []).
interface('DocumentFragment', ['ParentNode', getElementById = case('Document_getElementById')]).

interface('Document', [
    'ParentNode', 'GetElements', handlers,
    documentElement, readyState, title, body, head, images = same, links = same, forms = same, scripts = same, anchors = same,
    currentScript, defaultView,
    activeElement, close, createComment, createElement, createTextNode, getElementById, getElementsByName, open, write, writeln]).
own('Document', [location]).
interface('HTMLDocument', []).

interface('Element', [
    'ParentNode', 'ChildNode', 'NonDocumentTypeChildNode', 'GetElements', handlers,
    namespaceURI, localName, tagName, id = reflect(string), className = reflect(string, class), classList = same,
    innerHTML, outerHTML, scrollTop, scrollLeft, scrollWidth, scrollHeight, clientTop, clientLeft, clientWidth, clientHeight,
    closest, getAttribute, getAttributeNS, getAttributeNames, getBoundingClientRect, getClientRects, hasAttribute,
    insertAdjacentHTML, matches, removeAttribute, setAttribute, setAttributeNS, toggleAttribute,
    role = reflect(nullable), ariaAtomic = reflect(nullable, 'aria-atomic'), ariaAutoComplete = reflect(nullable, 'aria-autocomplete'),
    ariaBusy = reflect(nullable, 'aria-busy'), ariaBrailleLabel = reflect(nullable, 'aria-braillelabel'),
    ariaBrailleRoleDescription = reflect(nullable, 'aria-brailleroledescription'), ariaChecked = reflect(nullable, 'aria-checked'),
    ariaColCount = reflect(nullable, 'aria-colcount'), ariaColIndex = reflect(nullable, 'aria-colindex'),
    ariaColIndexText = reflect(nullable, 'aria-colindextext'), ariaColSpan = reflect(nullable, 'aria-colspan'),
    ariaCurrent = reflect(nullable, 'aria-current'), ariaDescription = reflect(nullable, 'aria-description'),
    ariaDisabled = reflect(nullable, 'aria-disabled'), ariaExpanded = reflect(nullable, 'aria-expanded'),
    ariaHasPopup = reflect(nullable, 'aria-haspopup'), ariaHidden = reflect(nullable, 'aria-hidden'),
    ariaInvalid = reflect(nullable, 'aria-invalid'), ariaKeyShortcuts = reflect(nullable, 'aria-keyshortcuts'),
    ariaLabel = reflect(nullable, 'aria-label'), ariaLevel = reflect(nullable, 'aria-level'), ariaLive = reflect(nullable, 'aria-live'),
    ariaModal = reflect(nullable, 'aria-modal'), ariaMultiLine = reflect(nullable, 'aria-multiline'),
    ariaMultiSelectable = reflect(nullable, 'aria-multiselectable'), ariaOrientation = reflect(nullable, 'aria-orientation'),
    ariaPlaceholder = reflect(nullable, 'aria-placeholder'), ariaPosInSet = reflect(nullable, 'aria-posinset'),
    ariaPressed = reflect(nullable, 'aria-pressed'), ariaReadOnly = reflect(nullable, 'aria-readonly'),
    ariaRelevant = reflect(nullable, 'aria-relevant'), ariaRequired = reflect(nullable, 'aria-required'),
    ariaRoleDescription = reflect(nullable, 'aria-roledescription'), ariaRowCount = reflect(nullable, 'aria-rowcount'),
    ariaRowIndex = reflect(nullable, 'aria-rowindex'), ariaRowIndexText = reflect(nullable, 'aria-rowindextext'),
    ariaRowSpan = reflect(nullable, 'aria-rowspan'), ariaSelected = reflect(nullable, 'aria-selected'),
    ariaSetSize = reflect(nullable, 'aria-setsize'), ariaSort = reflect(nullable, 'aria-sort'),
    ariaValueMax = reflect(nullable, 'aria-valuemax'), ariaValueMin = reflect(nullable, 'aria-valuemin'),
    ariaValueNow = reflect(nullable, 'aria-valuenow'), ariaValueText = reflect(nullable, 'aria-valuetext')]).

interface('NodeList', [length, item, forEach = engine(forEach), entries = engine(entries), keys = engine(keys), values = engine(values), iterator]).
interface('HTMLCollection', [length = case('NodeList_length'), item = case('NodeList_item'), namedItem, iterator]).
interface('HTMLOptionsCollection', [length = case('NodeList_length'), iterator]).
interface('HTMLFormControlsCollection', [namedItem = case('HTMLCollection_namedItem'), iterator]).
properties('NodeList', last).
properties('HTMLCollection', last).
interface('DOMTokenList', [
    length, value, add, remove, toggle, contains, replace, item, toString,
    forEach = engine(forEach), entries = engine(entries), keys = engine(keys), values = engine(values), iterator]).
properties('DOMTokenList', last).
interface('DOMStringMap', []).
properties('DOMStringMap', first).
interface('DOMRectReadOnly', [x = field(0), y = field(0), width = field(0), height = field(0), top, right, bottom, left, toJSON]).
interface('DOMRect', [
    x = case('DOMRectReadOnly_x'), y = case('DOMRectReadOnly_y'), width = case('DOMRectReadOnly_width'),
    height = case('DOMRectReadOnly_height')]).
interface('DOMRectList', [length = case('NodeList_length'), item = case('NodeList_item'), iterator]).
properties('DOMRectList', last).

interface('Event', [
    constructor, type = field(''), target = field(null), srcElement = case('Event_target'), currentTarget = field(null),
    eventPhase = field(0), bubbles, cancelable, defaultPrevented, composed, timeStamp = field(0), preventDefault, stopPropagation,
    stopImmediatePropagation]).
own('Event', [isTrusted]).
interface('CustomEvent', [constructor = case('Event_new'), detail = field(any)]).

interface('Window', []).
own('Window', [
    handlers, window = case(window_self), self, document = same, location = same, navigator = same, performance = same,
    innerWidth = field(0), innerHeight = field(0), scrollX = field(0), scrollY = field(0), pageXOffset = field(0), pageYOffset = field(0),
    devicePixelRatio = field(1), requestAnimationFrame, cancelAnimationFrame, getComputedStyle, alert,
    setTimeout = engine(setTimeout), setInterval = engine(setInterval), clearTimeout = engine(clearTimeout),
    clearInterval = engine(clearInterval), queueMicrotask = engine(queueMicrotask)]).
replaceable('Window', [self, performance, innerWidth, innerHeight, scrollX, scrollY, pageXOffset, pageYOffset, devicePixelRatio]).

interface('Location', []).
own('Location', [href, origin, protocol, host, hostname, port, pathname, search, hash, assign, reload, replace, toString]).

interface('Navigator', [
    userAgent, language, languages = same, platform, vendor, vendorSub, product, productSub, appName, appCodeName, cookieEnabled,
    onLine, pdfViewerEnabled, maxTouchPoints, hardwareConcurrency, doNotTrack]).

%% the page's tasks, run from the timers' queue
natives([task]).
%% an event's path while it is dispatched; the collections of a node asked for by a name; a field's value as typed or set,
%% and whether the user edited it
hidden([path, lists, value, edited]).
