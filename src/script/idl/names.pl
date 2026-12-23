%% Names and namespaces: an element made in any, its own, its attributes by theirs (src/script/names.c).
area(names).

interface('Document', [createElementNS]).
interface('Element', [namespaceURI, prefix, getAttributeNS, hasAttributeNS, removeAttributeNS, setAttributeNS]).
