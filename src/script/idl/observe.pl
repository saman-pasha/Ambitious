%% MutationObserver (src/script/observe.c).
area(observe).

interface('MutationObserver', [constructor, observe, disconnect, takeRecords]).
interface('MutationRecord', [
    type = field(string), target = field('Node'), addedNodes = field('NodeList'), removedNodes = field('NodeList'),
    previousSibling = field('Node'), nextSibling = field('Node'), attributeName = field(nullable),
    attributeNamespace = field(nullable), oldValue = field(nullable)]).

%% the observers' microtask
natives([notify]).
%% an observer's callback
hidden([callback]).
