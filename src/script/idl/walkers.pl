%% Walking over a tree (src/script/walkers.c): TreeWalker and NodeIterator; NodeFilter, a function that holds constants, is the unit's own.
area(walkers).

interface('Document', [createNodeIterator, createTreeWalker]).
interface('TreeWalker', [
    root = field(any), whatToShow = field(ulong), filter = field(any), currentNode, firstChild, lastChild, nextNode, nextSibling,
    parentNode, previousNode, previousSibling]).
interface('NodeIterator', [
    root = field(any), whatToShow = field(ulong), filter = field(any), referenceNode, pointerBeforeReferenceNode, detach, nextNode, previousNode]).

natives([filter]).
%% the node one stands at; of an iterator, whether it stands before it, and the DOM's log read up to; its filter running
hidden([at, before, seen, running]).
