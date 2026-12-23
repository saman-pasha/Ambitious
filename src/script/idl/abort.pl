%% AbortController and AbortSignal (src/script/abort.c).
area(abort).

interface('AbortController', [constructor, signal = same, abort]).
interface('AbortSignal', [handlers, aborted, reason, throwIfAborted, static(abort), static(any), static(timeout)]).

%% the signal a Request follows, and the one a Response's body does (src/script/fetch.c)
hidden([rq_signal, rs_signal]).
