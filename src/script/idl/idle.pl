%% requestIdleCallback (src/script/idle.c).
area(idle).

own('Window', [requestIdleCallback, cancelIdleCallback]).
interface('IdleDeadline', [didTimeout = field(false), timeRemaining]).

%% an idle period, a task of the timers' queue
natives([idle]).
%% the window's: the callbacks waiting (an array: id, function, when it is late, its run), the first of them not yet
%% called, the last id given, whether a period is to come, the first timeout to pass of theirs; a deadline's: when
%% it ends
hidden([idle, idle_first, idle_id, idle_on, idle_due, idle_end]).
