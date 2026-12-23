%% What an image says of itself, and one a script makes (src/script/parts.c).
area(parts).

interface('HTMLImageElement', [
    complete, crossOrigin = reflect(enum([anonymous, 'use-credentials']), '', (~)/anonymous), decode = promise,
    decoding = reflect(enum([sync, async, auto]), '', auto), height, loading = reflect(enum([eager, lazy, auto]), '', auto), naturalHeight,
    naturalWidth,
    sizes = reflect(string), srcset = reflect(string), width]).
named('Image', 'HTMLImageElement').
interface('HTMLLinkElement', [
    as = reflect(enum([audio, fetch, font, image, script, style, track])),
    crossOrigin = reflect(enum([anonymous, 'use-credentials']), '', (~)/anonymous)]).
interface('HTMLMediaElement', [crossOrigin = reflect(enum([anonymous, 'use-credentials']), '', (~)/anonymous)]).
interface('HTMLScriptElement', [
    crossOrigin = reflect(enum([anonymous, 'use-credentials']), '', (~)/anonymous), integrity = reflect(string), noModule = reflect(boolean)]).

%% the promises decode() gave that wait for the image
hidden([decodes]).
