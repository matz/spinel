# Local civil Time constructors fix their zone at construction time, so
# changing ENV["TZ"] before reading any field preserves the zone active
# when the Time was constructed (matching CRuby).
require "time"

ENV["TZ"] = "America/New_York"
t_local   = Time.local(1999, 12, 31, 19)
t_mktime  = Time.mktime(1999, 12, 31, 19)
t_new     = Time.new(1999, 12, 31, 19)
t_str     = Time.new("1999-12-31 19:00:00")
t_frac    = Time.local(1999, 12, 31, 19, 0, 1.5)
t_usec    = Time.local(1999, 12, 31, 19, 0, 1, 500000)
t_usec_f  = Time.local(1999, 12, 31, 19, 0, 1, 500000.5)
t_parse   = Time.parse("1999-12-31 19:00:00")
t_xml     = Time.xmlschema("1999-12-31T19:00:00.25")
t_std     = Time.local(0, 30, 1, 31, 10, 1999, 0, 304, false, "EST")
t_dst     = Time.local(0, 30, 1, 31, 10, 1999, 0, 304, true, "EDT")
t_at      = Time.at(946684800)
t_dup     = t_local.dup
t_plus    = t_local + 1

ENV["TZ"] = "UTC"
[
  ["local", t_local],
  ["mktime", t_mktime],
  ["new", t_new],
  ["str", t_str],
  ["frac", t_frac],
  ["usec", t_usec],
  ["usec_f", t_usec_f],
  ["parse", t_parse],
  ["xml", t_xml],
  ["std", t_std],
  ["dst", t_dst],
  ["at", t_at],
  ["dup", t_dup],
  ["plus", t_plus]
].each do |label, t|
  puts "#{label}: #{t.utc_offset} #{t.zone} #{t.isdst} #{t.hour}:#{t.min}:#{t.sec}.#{t.nsec}"
end
