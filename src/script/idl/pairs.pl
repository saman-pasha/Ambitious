%% The interfaces that are lists of pairs, Web IDL's iterable<K, V> (src/script/pairs.c): 'Pairs' among an interface's
%% items, and iterator(entries).
area(pairs).

mixin('Pairs', [entries, forEach, keys, values]).
%% an iterator's next(); and the four of a Headers, whose members are src/script/fetch.c's own still
natives([pairs_next, headers_entries, headers_forEach, headers_keys, headers_values]).
