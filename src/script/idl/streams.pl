%% The Streams Standard's interfaces (src/script/streams.c): readable, writable and transform streams with their default
%% controllers, readers and writers, and the two queuing strategies.
area(streams).

interface('ReadableStream', [constructor, locked, cancel = promise, getReader, pipeThrough, pipeTo = promise, tee, values, iterator(values)]).
interface('ReadableStreamDefaultReader', [constructor, closed = promise, cancel = promise, read = promise, releaseLock]).
interface('ReadableStreamDefaultController', [desiredSize, close, enqueue, error]).
interface('ReadableByteStreamController', [byobRequest, desiredSize = case('ReadableStreamDefaultController_desiredSize'), close = case('ReadableStreamDefaultController_close'),
    enqueue = case('ReadableStreamDefaultController_enqueue'), error = case('ReadableStreamDefaultController_error')]).
interface('WritableStream', [constructor, locked, abort = promise, close = promise, getWriter]).
interface('WritableStreamDefaultWriter', [constructor, closed = promise, desiredSize, ready = promise, abort = promise, close = promise, releaseLock, write = promise]).
interface('WritableStreamDefaultController', [signal, error]).
interface('TransformStream', [constructor, readable, writable]).
interface('TransformStreamDefaultController', [desiredSize, enqueue, error, terminate]).
interface('CountQueuingStrategy', [constructor, highWaterMark = field(double), size]).
interface('ByteLengthQueuingStrategy', [constructor, highWaterMark = field(double), size]).
interface('TextDecoderStream', [constructor, encoding = field(string), fatal = field(boolean), ignoreBOM = field(boolean), readable, writable]).
interface('TextEncoderStream', [constructor, encoding = field(string), readable, writable]).

%% what goes on once a promise is answered, each with its object: a readable's controller, a tee, a writable's controller and
%% stream, a transform, a pipe, an iterator (whose two methods are the first of its); the strategies' functions
natives([forget, rc_started, rc_pulled, rc_failed, te_chunk, te_failed, wc_started, wc_not_started, wc_written, wc_write_failed, wc_closed, wc_close_failed,
    ws_aborted, ws_abort_failed, ts_failed, ts_ready, ts_flushed, ts_flush_failed, pi_next, pi_chunk, pi_act, pi_ended, pi_failed, pi_sink_failed, pi_done,
    pi_undone, both_one, both_failed, it_next, it_return, it_got, it_failed, it_after, it_returned, sy_count, sy_bytes]).
