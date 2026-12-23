%% Documents: those a script makes beside the page's, DOMParser's, and the members of any that no other area has (src/script/documents.c).
area(documents).

interface('DOMImplementation', [createDocument, createDocumentType, createHTMLDocument, hasFeature]).
interface('DOMParser', [constructor, parseFromString]).
interface('Document', [
    constructor, implementation = same, doctype, contentType, lastModified, referrer, domain, dir, designMode, scrollingElement,
    xmlEncoding, xmlVersion, xmlStandalone]).
interface('XMLDocument', []).
interface('DocumentType', ['ChildNode', name, publicId, systemId]).
interface('Text', [constructor]).
interface('Comment', [constructor]).

%% what document.write wrote into a further document since it was opened (undefined once it is closed); its designMode, its xmlStandalone
hidden([written, design, standalone]).
