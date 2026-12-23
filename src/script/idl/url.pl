%% URL and URLSearchParams (src/script/url.c; a list's entries, keys, values and forEach are src/script/pairs.c's).
area(url).

interface('URL', [
    constructor, static(canParse), static(parse), static(createObjectURL), static(revokeObjectURL),
    href, protocol, username, password, host, hostname, port, pathname, search, hash, origin, searchParams, toJSON,
    toString = case('URL_toJSON')]).
interface('URLSearchParams', [
    constructor, 'Pairs', size, append, delete, get, getAll, has, set, sort, toString, iterator(entries)]).
