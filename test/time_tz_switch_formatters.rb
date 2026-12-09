# Local time formatting and offset queries must track dynamic ENV["TZ"]
# changes and DST transitions while formatting civil fields directly.
require "time"

def show(label, t)
  puts [
    label,
    t.to_s,
    t.inspect,
    t.iso8601,
    t.iso8601(3),
    t.iso8601(12),
    t.utc_offset,
    t.dst?,
    t.zone.inspect,
    t.strftime("%F %H:%M:%S %z %:z %::z %:::z"),
    t.rfc2822
  ].join(" | ")
end

saved_tz = ENV["TZ"]
begin
  ENV["TZ"] = "EST5EDT,M3.2.0,M11.1.0"
  show("est_winter", Time.at(1705320000))
  show("est_pre_spring", Time.at(1710053999, 500_000_000, :nanosecond))
  show("edt_post_spring", Time.at(1710054000, 123_456_789, :nanosecond))
  show("edt_pre_fall", Time.at(1730613599, 1, :nanosecond))
  show("est_post_fall", Time.at(1730613600))

  ENV["TZ"] = "JST-9"
  show("jst", Time.at(1721044800, 250_000, :usec))

  ENV["TZ"] = "UTC0"
  show("tz_utc", Time.at(1721044800))

  ENV["TZ"] = "EST5EDT,M3.2.0,M11.1.0"
  show("edt_again", Time.at(1721044800))
ensure
  ENV["TZ"] = saved_tz
end

# UTC and fixed offsets (including sub-minute offset)
show("utc_leap", Time.utc(2024, 2, 29, 23, 59, 59))
show("fixed_pos", Time.new(2024, 6, 15, 8, 9, 10, "+05:30"))
show("fixed_neg", Time.new(2024, 6, 15, 8, 9, 10, "-04:00"))
sec_off = Time.new(2024, 6, 15, 8, 9, 10, "+01:02:03")
puts ["fixed_sec", sec_off.inspect, sec_off.iso8601, sec_off.utc_offset, sec_off.dst?, sec_off.zone.inspect, sec_off.strftime("%F %z %:z %::z %:::z")].join(" | ")

# Negative, zero, pre-1000, 4-digit, and 5-digit years
[-10000, -1, 0, 1, 999, 1000, 9999, 10000].each do |y|
  t = Time.utc(y, 1, 2, 3, 4, 5)
  puts [y, t.to_s, t.iso8601, t.strftime("%F")].join(" | ")
end
