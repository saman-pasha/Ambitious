%% URL and URLSearchParams (src/script/url.c).
area(url).

interface('URL', [
    constructor, static(canParse), static(parse), static(createObjectURL), static(revokeObjectURL),
    href, protocol, username, password, host, hostname, port, pathname, search, hash, origin, searchParams, toJSON,
    toString = case('URL_toJSON')]).
interface('URLSearchParams', [
    constructor, size, append, delete, get, getAll, has, set, sort, toString, pairs]).
