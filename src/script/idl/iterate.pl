%% The iterators of Web IDL's iterable interfaces (src/script/iterate.c): their next().
area(iterate).
natives([iterate_next]).
%% an interface's prototype's: its iterators' prototype; an iterator's: what it goes over, how far it is, what it gives;
%% an iterators' prototype's: the interface
hidden([iterate_proto, iterate_over, iterate_at, iterate_what, iterate_of]).
