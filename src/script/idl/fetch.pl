%% The network a page's scripts reach: fetch, Headers, Request, Response (src/script/fetch.c; XMLHttpRequest: xhr.pl).
area(fetch).

own('Window', [fetch = promise]).

%% a Request's and a Response's body, read once
mixin('Body', [bodyUsed, arrayBuffer = promise, json = promise, text = promise]).
interface('Headers', [constructor, append, delete, get, getSetCookie, has, set, pairs]).
interface('Request', [
    constructor, 'Body', method, url, headers, mode, credentials, cache, redirect, signal, clone,
    destination = field(''), referrer = field('about:client'), referrerPolicy = field(''), integrity = field(''),
    keepalive = field(false), duplex = field(half), isHistoryNavigation = field(false)]).
interface('Response', [
    constructor, 'Body', static(error), static(json), static(redirect),
    type, url, redirected, status, ok, statusText, headers, clone]).
