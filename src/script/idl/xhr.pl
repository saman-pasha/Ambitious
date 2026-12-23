%% XMLHttpRequest, its upload and its events (src/script/fetch.c).
area(xhr).

interface('XMLHttpRequestEventTarget', [handlers]).
interface('XMLHttpRequest', [constructor, handlers, readyState, timeout, withCredentials, upload, responseURL, status, statusText,
    responseType, response, responseText, responseXML = field(null), abort, getAllResponseHeaders, getResponseHeader, open,
    overrideMimeType, send, setRequestHeader]).
interface('XMLHttpRequestUpload', []).
interface('ProgressEvent', [constructor = case('Event_new'), lengthComputable = field(boolean), loaded = field(double), total = field(double)]).
