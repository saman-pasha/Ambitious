// what a page sees of Temporal: Chromium's console (temporal.chromium), one line an expression
const t = (s) => { let v; try { v = (0, eval)(s); v = v === undefined ? 'undefined' : typeof v === 'string' ? JSON.stringify(v) : typeof v === 'object' && v !== null && !Array.isArray(v) ? Object.prototype.toString.call(v) + ' ' + String(v) : Array.isArray(v) ? JSON.stringify(v) : typeof v === 'bigint' ? v + 'n' : String(v); } catch (e) { v = 'throws ' + e.name + ': ' + e.message; } console.log(s + ' => ' + v); };
`Object.getOwnPropertyNames(Temporal)
Object.prototype.toString.call(Temporal)
Object.getOwnPropertyNames(Temporal.Now)
Temporal.PlainDate.from('2024-02-29').add({ years: 1 })
Temporal.PlainDate.from('2024-01-31').add('P1M')
Temporal.PlainDate.from('2024-01-31').add('P1M', { overflow: 'reject' })
Temporal.PlainDate.from('2024-13-01')
Temporal.PlainDate.from('nonsense')
Temporal.PlainDate.from({ year: 2024 })
Temporal.PlainDate.from({ year: 2024, month: 14, day: 1 })
Temporal.PlainDate.from({ year: 2024, month: 14, day: 1 }, { overflow: 'reject' })
new Temporal.PlainDate(2024, 2, 30)
new Temporal.PlainDate()
Temporal.PlainDate()
Temporal.PlainDate.from('2024-03-01').until('2025-01-15', { largestUnit: 'months' })
Temporal.PlainDate.from('2024-03-01').since('2020-02-29', { largestUnit: 'year', smallestUnit: 'month', roundingMode: 'halfExpand' })
Temporal.PlainDate.compare('2024-01-01', '2023-01-01')
Temporal.PlainDate.from('2024-01-01') < Temporal.PlainDate.from('2024-01-02')
Temporal.PlainDate.from('2024-05-05').weekOfYear
Temporal.PlainDate.from('2024-05-05').toLocaleString('en-US')
Temporal.PlainDate.from('2024-05-05').toLocaleString('de-DE', { dateStyle: 'full' })
Temporal.PlainDate.from('2024-05-05[u-ca=hebrew]').monthCode
Temporal.PlainDate.from({ year: 5784, monthCode: 'M05L', day: 1, calendar: 'hebrew' })
Temporal.PlainDate.from('2024-05-05').withCalendar('japanese').era
Temporal.PlainDate.from('2024-05-05').withCalendar('nope')
Temporal.PlainDate.from('2024-05-05').withCalendar('islamic-umalqura')
Temporal.PlainDate.from('2024-05-05').withCalendar('chinese').monthsInYear
Temporal.PlainTime.from('12:34:56.789012345').round({ smallestUnit: 'millisecond', roundingMode: 'floor' })
Temporal.PlainTime.from('25:00')
Temporal.PlainDateTime.from('2024-05-05T10:00').toZonedDateTime('Europe/Berlin')
Temporal.PlainDateTime.from('2024-03-31T02:30').toZonedDateTime('Europe/Berlin')
Temporal.PlainDateTime.from('2024-03-31T02:30').toZonedDateTime('Europe/Berlin', { disambiguation: 'reject' })
Temporal.ZonedDateTime.from('2024-10-27T02:30+01:00[Europe/Berlin]').offset
Temporal.ZonedDateTime.from('2024-10-27T02:30+03:00[Europe/Berlin]')
Temporal.ZonedDateTime.from('2024-10-27T00:00[Europe/Berlin]').hoursInDay
Temporal.ZonedDateTime.from('2024-10-27T00:00[Europe/Berlin]').getTimeZoneTransition('next')
Temporal.ZonedDateTime.from('2024-05-05[America/New_York]').toLocaleString('en-US')
Temporal.ZonedDateTime.from('2024-05-05T00:00Z')
Temporal.Instant.from('2024-05-05T00:00Z').epochNanoseconds
Temporal.Instant.from('2024-05-05T00:00')
Temporal.Instant.fromEpochMilliseconds(0).toZonedDateTimeISO('Asia/Kolkata')
Temporal.Instant.from('2024-05-05T00:00Z').until('2024-05-06T01:02:03Z', { largestUnit: 'hours' })
new Date(0).toTemporalInstant()
Temporal.Duration.from('P1Y2M3DT4H5M6.789S').total({ unit: 'days', relativeTo: '2024-01-01' })
Temporal.Duration.from('P1Y').total('days')
Temporal.Duration.from({ hours: 25 }).round({ largestUnit: 'day' })
Temporal.Duration.from({ hours: 1, days: -1 })
Temporal.Duration.from({ hour: 1 })
Temporal.Duration.from({ seconds: 1.5 })
Temporal.Duration.from('PT90M').toLocaleString('en')
Temporal.Duration.from({ seconds: 2 ** 53 })
Temporal.PlainYearMonth.from('2024-02').daysInMonth
Temporal.PlainMonthDay.from('02-29').toPlainDate({ year: 2023 })
Temporal.Now.timeZoneId()
Temporal.Now.instant() instanceof Temporal.Instant
JSON.stringify({ d: Temporal.PlainDate.from('2024-05-05') })
+Temporal.PlainDate.from('2024-05-05')
Temporal.PlainDate.prototype.add.call({})
new Intl.DateTimeFormat('en', { dateStyle: 'long' }).format(Temporal.PlainDate.from('2024-05-05'))
new Intl.DateTimeFormat('en').formatRange(Temporal.PlainDate.from('2024-05-05'), Temporal.PlainDate.from('2024-05-09'))
new Intl.DateTimeFormat('en').format(Temporal.PlainYearMonth.from('2024-05'))
structuredClone(Temporal.PlainDate.from('2024-05-05'))`.split('\n').forEach(t);
