%% What is selected: a part of a text field's text, and of the document's (src/script/caret.c).
area(caret).

mixin('TextField', [selectionStart, selectionEnd, selectionDirection, select, setRangeText, setSelectionRange]).
interface('HTMLInputElement', ['TextField']).
interface('HTMLTextAreaElement', ['TextField']).

interface('Selection', [
    anchorNode = field(null), anchorOffset = field(0), baseNode = field(null), baseOffset = field(0), extentNode = field(null),
    extentOffset = field(0), focusNode = field(null), focusOffset = field(0), isCollapsed = field(true), rangeCount = field(0),
    type = field('None'), direction = field('none'), collapseToEnd, collapseToStart, containsNode, deleteFromDocument, empty,
    getRangeAt, removeAllRanges, toString]).
interface('Document', [getSelection]).
own('Window', [getSelection = case('Document_getSelection')]).

%% a field's caret: where what is selected begins and ends, whether the caret is at its beginning, the events it waits for;
%% the document's selection
hidden([caret_from, caret_to, caret_back, caret_due, selection]).
