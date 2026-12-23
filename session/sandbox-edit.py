p='/home/user/Ambitious/tests/integ/sandbox.sh'; t=open(p).read()
a='''# past its limit, CPU time past its limit. In a session, a reasoner that ended is
# started again with the whole snapshot, and one that does not answer in time is
# ended. Last, advice with the sandbox and without it is the same on four pages.
# Paths are written ROOT, the file outside ESCAPE.
# alone: a limit of 2 s of CPU has to come before one of 3 s of the clock
'''
b='''# past its limit, CPU time past its limit. In a session, a reasoner that ended is
# started again with the whole snapshot; in another, one that does not answer in time
# is ended (each limit in a session of its own: on a busy machine 2 s of CPU come after
# any few seconds of the clock). Last, advice with the sandbox and without it is the
# same on four pages. Paths are written ROOT, the file outside ESCAPE.
# alone: the second session's answers have 10 s of the clock each
'''
assert t.count(a)==1; t=t.replace(a,b)
a='''echo "-- in a session: the reasoner ended, then started again; one that does not answer in time:"
AMB_REASON_CPU=2 AMB_REASON_TIMEOUT=3 amb loop - <<EOF
open $pages/counter.html
query dom_attr(N, id, count), dom_text_content(N, T)
query repeat, fail
query dom_attr(N, id, count), dom_text_content(N, T)
query sleep(10)
reasoner
advise
reasoner
quit
EOF
'''
b='''echo "-- in a session: the reasoner ended, then started again:"
AMB_REASON_CPU=2 amb loop - <<EOF
open $pages/counter.html
query dom_attr(N, id, count), dom_text_content(N, T)
query repeat, fail
reasoner
query dom_attr(N, id, count), dom_text_content(N, T)
reasoner
quit
EOF
echo "-- in another: one that does not answer in time, then started again:"
AMB_REASON_TIMEOUT=10 amb loop - <<EOF
open $pages/counter.html
query sleep(100)
reasoner
advise
reasoner
quit
EOF
'''
assert t.count(a)==1; t=t.replace(a,b); open(p,'w').write(t)
