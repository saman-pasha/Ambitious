%% The small interfaces pages ask for first (src/script/platform.c): a node's root, whether an element is seen, Image and
%% Option, document.all, what the page is (seen, secure, its origin), base64, the window's bars, the navigator's lists,
%% the visual viewport, the screen's orientation.
area(platform).

interface('Node', [getRootNode]).
interface('Element', [checkVisibility, webkitMatchesSelector = case('Element_matches')]).
named('Image', 'HTMLImageElement').
named('Option', 'HTMLOptionElement').

%% a page here is always the one being looked at, as Chromium's headless one is
interface('Document', [
    all = same, hidden = field(false), visibilityState = field(visible), webkitHidden = field(false),
    webkitVisibilityState = field(visible), wasDiscarded = field(false), prerendering = field(false)]).
interface('HTMLAllCollection', [length = case('NodeList_length'), item, namedItem, iterator]).
properties('HTMLAllCollection', last).

own('Window', [
    isSecureContext, origin, crossOriginIsolated = field(false), originAgentCluster, credentialless = field(false), fence = field(null),
    status, external = same, clientInformation, offscreenBuffering = field(true),
    locationbar = same, menubar = same, personalbar = same, scrollbars = same, statusbar = same, toolbar = same,
    visualViewport = same, atob, btoa]).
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
properties('PluginArray', last).
interface('MimeTypeArray', [length = field(0), item = case('PluginArray_item'), namedItem = case('PluginArray_item'), iterator]).
properties('MimeTypeArray', last).
interface('Plugin', []).
interface('MimeType', []).

%% document.all called as a function
natives([all]).
hidden([status]).
