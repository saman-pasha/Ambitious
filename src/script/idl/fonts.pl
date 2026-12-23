%% The page's fonts as a script asks after them (src/script/fonts.c).
area(fonts).

interface('Document', [fonts = same]).
interface('FontFaceSet', [handlers, ready, status, size, check, load = promise, add, clear, delete, entries, forEach, has, keys, values,
    iterator(values)]).
interface('FontFaceSetLoadEvent', [constructor, fontfaces = field(any)]).
interface('FontFace', [family, style, weight, stretch, width = case('FontFace_stretch'), unicodeRange, variant, featureSettings,
    variationSettings, display, ascentOverride, descentOverride, lineGapOverride, sizeAdjust, status, loaded = same, load = promise]).
%% its constructor and the faces a script adds are another package's: a page that asks for the name goes on without
unseen('FontFace').

%% the page's loads begun, and done
natives([fonts_seen, fonts_begun, fonts_done]).
%% the window's: its set; the set's: its faces so far, its ready promise, the faces now loading, load()'s promises that wait
%% for them, the loader's fonts loaded so far; a face's: its rule, its state, its descriptors given anew
hidden([fonts_set, fonts_faces, fonts_ready, fonts_loading, fonts_waits, fonts_had, face_rule, face_state, face_given]).
