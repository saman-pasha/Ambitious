%% An element's attributes as nodes (src/script/attrs.c).
area(attrs).

interface('Element', [
    attributes = same, getAttributeNode, getAttributeNodeNS, hasAttributes, removeAttributeNode, setAttributeNode, setAttributeNodeNS]).
interface('Document', [createAttribute, createAttributeNS]).
interface('Attr', [localName, name, namespaceURI, ownerElement, prefix, specified, value]).
interface('NamedNodeMap', [
    length, getNamedItem, getNamedItemNS, item, removeNamedItem, removeNamedItemNS, setNamedItem, setNamedItemNS, iterator]).
properties('NamedNodeMap', last).

%% an element's attributes' nodes made so far; of one of those, the element's object, which stays as long as it does
hidden([nodes, owner, maker]).
