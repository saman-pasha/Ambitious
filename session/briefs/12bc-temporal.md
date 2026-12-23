# 12bc: `Temporal`

**By use**: `Temporal` read on 7% of page loads (chromestatus.com, 2026-12-21), mostly by libraries asking whether it is there. Of the 1,283 built-in names Chromium has and we have not, 727 are its. Do it after 12bu.

Needs nothing but `main`. New units under `src/js/` (one for the calendar-free core, one for calendars and time zones, one for the interface), hung on the engine as `intl.c` is; the zones' rules and names, CLDR's formats and `Intl.DateTimeFormat` are in `src/js/intl.c` and its tables (12ao: 639 zones as node has them).

**Evidence and kit**
- `$S/briefs/12bc/temporal.js` with `temporal.chromium` (62 lines of Chromium 159): the namespace, conversions, ambiguous local times, calendars, the errors' words (`Temporal error: ...`). Names, lengths and flags: `$S/briefs/12bu/builtins.chromium`.
- The language's own tests, `$S/t262/` (copy its scripts, do not change them): `python3 -I $S/t262/run262.py BIN OUT -j 1 built-ins/Temporal intl402/Temporal` runs its 6,600 tests on `BIN js` and counts by directory; `NODE_PATH=$(npm root -g) node $S/t262/cr262.js OUT -l LIST` asks Chromium the same of the tests a file names: what Chromium fails is not ours to pass. node 22 has no Temporal.

In order of value:

1. **The ISO calendar**: `PlainDate`, `PlainTime`, `PlainDateTime`, `PlainYearMonth`, `PlainMonthDay`, `Duration`, `Instant`, `Now`, `Date.prototype.toTemporalInstant`: parsing (RFC 9557 with its annotations, critical ones refused), writing (`toString`'s options), `with`, `add`, `subtract`, `until`, `since`, `round`, `total`, `compare`, `equals`; every rounding mode and increment, months and years balanced against a relative date. Exact arithmetic: nanoseconds in 128 bits, no `double` where the specification has a mathematical value; the limits (`-271821-04-20` to `+275760-09-13`).
2. **Time zones**: `ZonedDateTime`, offsets and named zones, `disambiguation` and `offset`, `hoursInDay`, `startOfDay`, `getTimeZoneTransition`, links kept as written and compared as one.
3. **`toLocaleString` and `Intl.DateTimeFormat`** given the seven kinds (which fields each lacks, a calendar that does not match), `formatToParts`, `formatRange`.
4. **The other calendars** Chromium has (`Intl.supportedValuesOf('calendar')`): the arithmetic ones (gregory, japanese's eras, buddhist, roc, coptic, ethiopic, hebrew, indian, persian, the tabular Islamic ones), then `islamic-umalqura`, `chinese` and `dangi` from tables; eras, `monthCode`s of leap months.

**Watch for**: the order in which options and fields are read, and how often (the tests observe it through proxies); each prototype's `valueOf` throws; a script that never touches `Temporal` must pay nothing for it (make the namespace's objects when it is first read: measure an empty page's start before and after); the clock is the page's (`js_wall` in `js.h`), its `nanoseconds` at the clock's grain.

Gates: the suite's Temporal directories, those Chromium passes, as one gate with its count (or, if it takes over a minute, a part chosen to reach every function); `temporal.js` against `temporal.chromium` in `tests/js/`; 100,000 random `until`/`add` pairs that must undo each other, compared with Chromium's answers.
