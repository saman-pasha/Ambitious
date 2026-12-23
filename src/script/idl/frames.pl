%% A page's frames: their windows, their messages (src/script/frames.c).
area(frames).

own('Window', [
    parent, top, length, frameElement, frames = same, opener, name, closed, postMessage]).
replaceable('Window', [parent, length, frames, opener]).
%% the window's frames, by index and by name
properties('Window', last).

interface('HTMLIFrameElement', [contentWindow, contentDocument]).
interface('Document', ['URL', documentURI = case('Document_URL')]).
interface('MessageEvent', [
    constructor = case('Event_new'), data = field(any), origin = field(string), lastEventId = field(string),
    source = field('EventTarget'), ports = same]).

%% the membrane's traps, and the functions of a window of another realm
natives([
    trap_get, trap_set, trap_has, trap_delete, trap_keys, trap_descriptor, trap_define, trap_prototype, trap_set_prototype,
    trap_extensible, trap_prevent, trap_apply, trap_construct, stub, forward, nothing]).
%% a window's name when its page has no frames
hidden([window_name]).
