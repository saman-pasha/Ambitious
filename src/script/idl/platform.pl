%% The small interfaces pages ask for first (src/script/platform.c): a node's root, whether an element is seen, Image and
%% Option, what the page is (seen, secure, its origin), base64, the window's bars, the navigator's lists,
%% the visual viewport, the screen's orientation.
area(platform).

interface('Node', [getRootNode]).
interface('Element', [checkVisibility, webkitMatchesSelector = case('Element_matches')]).
named('Image', 'HTMLImageElement').
named('Option', 'HTMLOptionElement').
interface('HTMLOptionElement', [text, label, defaultSelected = reflect(boolean, selected), index]).

%% a page here is always the one being looked at, as Chromium's headless one is
interface('Document', [
    hidden = field(false), visibilityState = field(visible), webkitHidden = field(false),
    webkitVisibilityState = field(visible), wasDiscarded = field(false), prerendering = field(false)]).

own('Window', [
    isSecureContext, origin, crossOriginIsolated = field(false), originAgentCluster, credentialless = field(false), fence = field(null),
    status, external = same, clientInformation, offscreenBuffering = field(true),
    locationbar = same, menubar = same, personalbar = same, scrollbars = same, statusbar = same, toolbar = same,
    visualViewport = same, atob, btoa, queueMicrotask]).
replaceable('Window', [
    origin, external, clientInformation, offscreenBuffering, locationbar, menubar, personalbar, scrollbars, statusbar, toolbar,
    visualViewport]).
interface('BarProp', [visible = field(true)]).
interface('External', ['AddSearchProvider', 'IsSearchProviderInstalled']).
interface('VisualViewport', [
    handlers, offsetLeft = field(0), offsetTop = field(0), pageLeft, pageTop, width, height, scale = field(1)]).

interface('Screen', [handlers]).
interface('ScreenOrientation', [handlers, lock = promise, unlock]).

%% headless Chromium has no viewer of PDF, so neither a plug-in nor a type one shows
interface('Navigator', [appVersion, plugins = same, mimeTypes = same, javaEnabled]).
interface('PluginArray', [length = field(0), item, namedItem = case('PluginArray_item'), refresh, iterator]).
interface('MimeTypeArray', [length = field(0), item = case('PluginArray_item'), namedItem = case('PluginArray_item'), iterator]).
interface('Plugin', [name = field(''), filename = field(''), description = field(''), length = field(0), item = case('PluginArray_item'),
    namedItem = case('PluginArray_item'), iterator]).
interface('MimeType', [type = field(''), suffixes = field(''), description = field(''), enabledPlugin = field(null)]).

hidden([status]).
%% screen.orientation.lock()'s promise kept
natives([locked]).
