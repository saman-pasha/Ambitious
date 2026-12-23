%% Fragments and templates' contents, nodes copied and brought from elsewhere, a node's root and its place (src/script/fragments.c).
area(fragments).

interface('Node', [compareDocumentPosition, getRootNode, isEqualNode, isSameNode, normalize]).
interface('Document', [adoptNode, createDocumentFragment, importNode]).
interface('DocumentFragment', [constructor]).
interface('Element', [insertAdjacentElement, insertAdjacentText]).
interface('HTMLTemplateElement', [content]).
