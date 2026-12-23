%% The document's URLs and its elements': the base, a link's parts, what an element resolves in a way of its own; and the
%% attributes that name where a navigation goes (src/script/links.c, which src/script/reflect.c asks for every
%% reflect(url) too).
area(links).

interface('Node', [baseURI]).
interface('Document', ['URL', documentURI = case('Document_URL')]).
interface('HTMLBaseElement', [href, target = reflect(string)]).

mixin('Link', [protocol, username, password, host, hostname, port, pathname, search, hash, origin, toString]).
interface('HTMLAnchorElement', ['Link', href = reflect(url), target = reflect(string)]).
interface('HTMLAreaElement', ['Link', href = reflect(url), target = reflect(string)]).
interface('HTMLLinkElement', [href = reflect(url), target = reflect(string)]).

interface('HTMLFormElement', [action, target = reflect(string)]).
interface('HTMLButtonElement', [formAction, formTarget = reflect(string)]).
interface('HTMLInputElement', [formAction = case('HTMLButtonElement_formAction'), formTarget = reflect(string)]).

interface('HTMLImageElement', [currentSrc]).
interface('HTMLMediaElement', [currentSrc = case('HTMLImageElement_currentSrc')]).
interface('HTMLVideoElement', [poster = reflect(url)]).
interface('HTMLObjectElement', [data = reflect(url)]).
interface('HTMLQuoteElement', [cite = reflect(url)]).
interface('HTMLModElement', [cite = reflect(url)]).
