%% Event targets, events and their dispatch (src/script/events.c).
area(events).

interface('EventTarget', [constructor, addEventListener, dispatchEvent, removeEventListener]).

interface('Event', [
    constructor, type, target, srcElement = case('Event_target'), currentTarget, eventPhase, bubbles, cancelable, defaultPrevented,
    composed, timeStamp = field(0), returnValue, cancelBubble, composedPath, initEvent, preventDefault, stopPropagation,
    stopImmediatePropagation]).
own('Event', [isTrusted]).
interface('CustomEvent', [constructor = case('Event_new'), detail = field(any), initCustomEvent]).

%% the event being dispatched; an exception told as an uncaught one (src/script/errors.c)
own('Window', [event, reportError]).
replaceable('Window', [event]).
