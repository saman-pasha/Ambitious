%% The Location, which the window and its document name, and the list of its ancestors' origins (src/script/location.c).
area(location).

interface('Location', []).
own('Location', [
    valueOf, ancestorOrigins = same, href, origin, protocol, host, hostname, port, pathname, search, hash, assign, reload, replace,
    toString, '@@toPrimitive']).
own('Window', [location = forwards(href)]).
own('Document', [location = forwards(href)]).

interface('DOMStringList', [length = case('NodeList_length'), item = case('NodeList_item'), contains, iterator]).
properties('DOMStringList', last, nodes).
