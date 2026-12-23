%% The exceptions of the DOM and of Web IDL (src/script/exception.c).
area(exceptions).

interface('DOMException', [constructor, name, message, code]).
interface('QuotaExceededError', [constructor, quota = field(null), requested = field(null)]).

%% an exception's name and message
hidden([ex_name, ex_message]).
