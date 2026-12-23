%% What a script is told of the layout as it changes (src/script/sight.c): IntersectionObserver and ResizeObserver.
area(sight).

interface('IntersectionObserver', [
    constructor, root = field(any), rootMargin = field(string), scrollMargin = field(string), thresholds, delay = field(double),
    trackVisibility = field(boolean), disconnect, observe, takeRecords, unobserve]).
interface('IntersectionObserverEntry', [
    time = field(double), rootBounds, boundingClientRect, intersectionRect, isIntersecting = field(boolean),
    isVisible = field(boolean), intersectionRatio = field(double), target = field('Element')]).
interface('ResizeObserver', [constructor, disconnect, observe, unobserve]).
interface('ResizeObserverEntry', [
    target = field('Element'), contentRect = field('DOMRectReadOnly'), contentBoxSize = field(any), borderBoxSize = field(any),
    devicePixelContentBoxSize = field(any)]).
interface('ResizeObserverSize', [inlineSize = field(double), blockSize = field(double)]).

%% an observer's callback; an intersection's thresholds and its root's margins, arrays of numbers; an entry's three rects
hidden([sight_callback, sight_levels, sight_margins, sight_rects]).
