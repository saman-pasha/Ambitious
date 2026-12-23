%% The session's history, the stored items, the screen, matchMedia (src/script/window.c).
area(window).

own('Window', [
    history = same, localStorage = same, sessionStorage = same, screen = same, matchMedia,
    outerWidth = field(0), outerHeight = field(0), screenX = field(0), screenY = field(0), screenLeft = field(0), screenTop = field(0)]).
replaceable('Window', [screen, outerWidth, outerHeight, screenX, screenY, screenLeft, screenTop]).

interface('History', [length, scrollRestoration, state, back, forward, go, pushState, replaceState]).
interface('Storage', [length, key, getItem, setItem, removeItem, clear]).
properties('Storage', last).
interface('StorageEvent', [
    constructor = case('Event_new'), key = field(nullable), oldValue = field(nullable), newValue = field(nullable),
    url = field(string), storageArea = field('Storage')]).
interface('Screen', [
    availWidth = field(0), availHeight = field(0), width = field(0), height = field(0), colorDepth = field(24), pixelDepth = field(24),
    availLeft = field(0), availTop = field(0), orientation = same, isExtended = field(false)]).
interface('ScreenOrientation', [angle = field(0), type = field('landscape-primary')]).
interface('MediaQueryList', [handlers, media = field(string), matches, addListener, removeListener]).

%% matchMedia's list as it was written
hidden([query, restoration]).
