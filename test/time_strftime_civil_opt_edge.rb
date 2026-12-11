# spinel: int64 -- tests pre-1900 and post-2038 timestamps past 32-bit integers
# Edge tests for O(1) civil_from_days, direct C-locale strftime, direct
# Time#httpdate / Time#rfc2822, and direct RFC 1123 Time.httpdate.
require "time"

def civil_tuple(t)
  [t.year, t.mon, t.mday, t.hour, t.min, t.sec, t.wday, t.yday]
end

puts "=== 1. civil_from_days edge timestamps ==="
epoch_edges = [0, -1, 1, -86400, -86401, 86399, 86400, -31536000, -31622400]
epoch_edges.each do |sec|
  u = Time.at(sec).utc
  p1 = Time.at(sec, in: "+09:00")
  p2 = Time.at(sec, in: "-05:30")
  puts "#{sec} utc=#{civil_tuple(u).inspect} +09=#{civil_tuple(p1).inspect} -0530=#{civil_tuple(p2).inspect}"
end

civil_edges = [
  [1900, 2, 28, 23, 59, 59], [1900, 3, 1, 0, 0, 0], [1900, 12, 31, 23, 59, 59],
  [1968, 2, 29, 12, 0, 0],   [1968, 3, 1, 0, 0, 0],
  [1972, 2, 29, 23, 59, 59], [1972, 3, 1, 0, 0, 0],
  [2000, 2, 29, 12, 34, 56], [2000, 3, 1, 0, 0, 0], [2000, 12, 31, 23, 59, 59],
  [2024, 2, 29, 0, 0, 0],    [2024, 3, 1, 0, 0, 0], [2024, 12, 31, 23, 59, 59],
  [2100, 2, 28, 23, 59, 59], [2100, 3, 1, 0, 0, 0], [2100, 12, 31, 23, 59, 59],
  [0, 1, 1, 0, 0, 0],        [0, 2, 29, 12, 0, 0],  [0, 3, 1, 0, 0, 0], [0, 12, 31, 23, 59, 59],
  [-1, 1, 1, 0, 0, 0],       [-1, 12, 31, 23, 59, 59],
  [-4, 2, 29, 12, 0, 0],     [-4, 3, 1, 0, 0, 0],
  [-100, 2, 28, 23, 59, 59], [-100, 3, 1, 0, 0, 0],
  [-400, 2, 29, 12, 0, 0],   [-400, 3, 1, 0, 0, 0],
  [-1234, 3, 4, 8, 9, 2],
  [2400, 2, 29, 0, 0, 0],    [9999, 12, 31, 23, 59, 59], [10000, 1, 1, 0, 0, 0]
]
civil_edges.each do |y, mo, d, h, mi, s|
  u = Time.utc(y, mo, d, h, mi, s)
  o1 = Time.at(u.to_i, in: "+09:00")
  o2 = Time.at(u.to_i, in: "-05:30")
  puts "#{y}-#{mo}-#{d} utc=#{civil_tuple(u).inspect} +09=#{civil_tuple(o1).inspect} -0530=#{civil_tuple(o2).inspect}"
end

puts "=== 2. Local Time & ENV['TZ'] compliance (unfixed + fixed-local) ==="
saved_tz = ENV["TZ"]
begin
  ENV["TZ"] = "EST5EDT,M3.2.0,M11.1.0"
  # Winter (EST, -05:00, dst=false) and Summer (EDT, -04:00, dst=true)
  [1705320000, 1710053999, 1710054000, 1721044800, 1730613599, 1730613600].each do |sec|
    t = Time.at(sec)
    fl = Time.at(sec).localtime
    puts "tz_est #{sec} t=#{civil_tuple(t).inspect} dst=#{t.dst?} z=#{t.zone} off=#{t.utc_offset} | fl=#{civil_tuple(fl).inspect} dst=#{fl.dst?} z=#{fl.zone} off=#{fl.utc_offset} rfc=#{fl.rfc2822}"
  end
  # Switch TZ: unfixed local tracks new TZ; already-fixed local preserves old zone/offset/dst
  fixed_edt = Time.at(1721044800).localtime
  ENV["TZ"] = "JST-9"
  unfixed_jst = Time.at(1721044800)
  puts "tz_switch fixed_edt=#{civil_tuple(fixed_edt).inspect} dst=#{fixed_edt.dst?} z=#{fixed_edt.zone} Z=#{fixed_edt.strftime('%Z')} off=#{fixed_edt.utc_offset}"
  puts "tz_switch unfixed_jst=#{civil_tuple(unfixed_jst).inspect} dst=#{unfixed_jst.dst?} z=#{unfixed_jst.zone} Z=#{unfixed_jst.strftime('%Z')} off=#{unfixed_jst.utc_offset}"
ensure
  ENV["TZ"] = saved_tz
end

puts "=== 3. All strftime directives across months, weekdays, hours ==="
(1..12).each do |m|
  t = Time.utc(2024, m, m, (m * 2) % 24, m * 4, m * 5)
  puts t.strftime("%a|%A|%b|%B|%h|%p|%P|%T|%R|%r|%X|%D|%x|%c|%v|%F|%Y|%m|%d|%H|%M|%S|%j|%e|%k|%l|%I|%u|%w|%%|%U|%W|%V|%G|%g|%Z")
end

[0, 1, 11, 12, 13, 23].each do |hr|
  t = Time.utc(2024, 1, 5, hr, 8, 7)
  puts "hr=#{hr} " + t.strftime("%H|%k|%I|%l|%p|%P|%r|%T|%R")
end

puts "=== 4. strftime flags, widths, colons, subsec, modifiers, NULs ==="
t = Time.utc(2024, 1, 5, 9, 8, 7, 5000)
flag_fmts = [
  "%a", "%^a", "%#a", "%^#a", "%#^a", "%10a", "%010a", "%_10a", "%-10a",
  "%A", "%^A", "%#A", "%12A",
  "%b", "%^b", "%#b", "%6b",
  "%B", "%^B", "%#B", "%10B",
  "%h", "%^h", "%#h",
  "%p", "%^p", "%#p", "%^#p", "%#^p", "%4p",
  "%P", "%^P", "%#P", "%^#P", "%#^P", "%4P",
  "%T", "%10T", "%010T", "%-15T",
  "%R", "%8R", "%-15R",
  "%r", "%^r", "%#r", "%^#r", "%15r", "%-15r",
  "%X", "%10X", "%-15X",
  "%D", "%10D", "%-15D",
  "%x", "%10x", "%-15x",
  "%c", "%^c", "%#c", "%^#c", "%30c", "%-30c", "%030c",
  "%v", "%^v", "%#v", "%^#v", "%-v", "%0v", "%15v", "%-15v", "%015v",
  "%F", "%-F", "%15F", "%-15F", "%015F",
  "%n", "%3n", "%03n",
  "%t", "%3t", "%03t",
  "%%", "%3%", "%03%",
  "%L", "%-L", "%_L", "%0L", "%6L", "%-6L", "%_6L",
  "%N", "%-N", "%_N", "%0N", "%3N", "%6N", "%9N", "%12N", "%-6N", "%_6N",
  "%s", "%15s", "%_15s", "%-15s",
  "%e", "%-e", "%0e", "%4e", "%04e", "%-4e",
  "%k", "%-k", "%0k", "%4k", "%04k",
  "%l", "%-l", "%0l", "%4l", "%04l",
  "%d", "%-d", "%_d", "%4d", "%_4d", "%-4d",
  "%m", "%-m", "%_m",
  "%j", "%-j", "%_j", "%5j", "%_5j", "%-5j",
  "%u", "%3u", "%w", "%3w",
  "%Z", "%^Z", "%#Z", "%^#Z", "%6Z",
  "%EY", "%Od", "%E", "%O", "%+", "%Q"
]
flag_fmts.each do |f|
  puts "#{f.ljust(8)} => #{t.strftime(f).inspect}"
end

# Sub-second edge values (including 0 and 999_999_999 ns)
[0, 1, 5_000_000, 123_456_789, 999_999_999].each do |ns|
  ts = Time.at(1704445687, ns, :nanosecond).utc
  puts "ns=#{ns} " + ts.strftime("%L|%3N|%6N|%9N|%12N")
end

# Offsets with %z / %:z / %::z / %:::z
["UTC", "+00:00", "-00:00", "+09:00", "-05:30", "+09:30:15", "-00:30", "-00:00:30"].each do |z|
  tz = Time.new(2024, 1, 5, 9, 8, 7, z)
  puts "off=#{z.ljust(10)} " + tz.strftime("%z|%:z|%::z|%:::z|%Z")
end

# Negative, zero, pre-1000, and 5-digit years in strftime
[-1234, -100, -12, -1, 0, 5, 99, 999, 1000, 10000].each do |y|
  ty = Time.utc(y, 3, 4, 8, 9, 2)
  puts "yr=#{y} " + [
    "%Y", "%4Y", "%-4Y", "%_Y", "%-Y", "%C", "%-C", "%_C", "%4C", "%_5C", "%05C",
    "%y", "%-y", "%_y", "%4y", "%_5y", "%F", "%c", "%v"
  ].map { |f| ty.strftime(f) }.join("|")
end

# Embedded NUL bytes in format string & trailing bare %
puts "nul1=#{t.strftime("%Y\0%m").inspect}"
puts "nul2=#{t.strftime("a\0b").inspect}"
puts "nul3=#{t.strftime("%\0a").inspect}"
begin
  t.strftime("%")
  puts "bare_percent=NO_ERROR"
rescue ArgumentError
  puts "bare_percent=ArgumentError"
end

puts "=== 5. Time#httpdate and Time#rfc2822 ==="
[
  Time.utc(2024, 1, 5, 9, 8, 7),
  Time.new(2024, 1, 5, 9, 8, 7, "UTC"),
  Time.new(2024, 1, 5, 9, 8, 7, "+00:00"),
  Time.new(2024, 1, 5, 9, 8, 7, "-00:00"),
  Time.new(2024, 1, 5, 9, 8, 7, "+09:00"),
  Time.new(2024, 1, 5, 9, 8, 7, "-05:00"),
  Time.new(2024, 1, 5, 9, 8, 7, "+05:30"),
  Time.new(2024, 1, 5, 9, 8, 7, "-00:30"),
  Time.new(2024, 1, 5, 9, 8, 7, "-00:00:30"),
  Time.new(2024, 1, 5, 9, 8, 7, "+09:30:15"),
  Time.utc(2024, 11, 16, 23, 59, 59),
  Time.utc(-1234, 3, 4, 8, 9, 2),
  Time.utc(-12, 3, 4, 8, 9, 2),
  Time.utc(0, 3, 4, 8, 9, 2),
  Time.utc(5, 3, 4, 8, 9, 2),
  Time.utc(10000, 3, 4, 8, 9, 2)
].each do |tm|
  hd = tm.httpdate
  rf = tm.rfc2822
  puts "hd=#{hd.inspect} ascii=#{hd.ascii_only?} | rf=#{rf.inspect} ascii=#{rf.ascii_only?}"
end

puts "=== 6. Time.httpdate (RFC 1123, RFC 850, asctime, errors) ==="
valid_http = [
  "Sun, 06 Nov 1994 08:49:37 GMT",
  "  sun, 06 nov 1994 08:49:37 gmt  ",
  "Mon, 06 Nov 1994 08:49:37 GMT",
  "Thu, 29 Feb 2024 12:34:56 GMT",
  "Sun, 29 Feb 1994 08:49:37 GMT",
  "Sun, 06 Nov 1994 24:00:00 GMT",
  "Sun, 06 Nov 1994 08:49:60 GMT",
  "Sun, 06 Nov 0000 08:49:37 GMT",
  "Sunday, 06-Nov-94 08:49:37 GMT",
  "Sunday, 06-Nov-00 08:49:37 GMT",
  "Sunday, 06-Nov-49 08:49:37 GMT",
  "Sunday, 06-Nov-50 08:49:37 GMT",
  "Sun Nov  6 08:49:37 1994",
  "Sun Nov 16 08:49:37 1994"
]
valid_http.each do |s|
  tm = Time.httpdate(s)
  puts "#{s.inspect} => #{tm.to_i} utc=#{tm.utc?} off=#{tm.utc_offset} iso=#{tm.iso8601}"
end

# Round-trip
rt = Time.utc(2024, 2, 29, 12, 34, 56)
puts "roundtrip=#{Time.httpdate(rt.httpdate) == rt}"

invalid_http = [
  "Sun, 06 Nov 1994 08:49:37 UTC",
  "Sun, 06 Nov 1994 08:49:37 +0000",
  "Sun, 00 Nov 1994 08:49:37 GMT",
  "Sun, 06 Nov 1994 25:00:00 GMT",
  "Sun, 06 Nov 1994 08:60:00 GMT",
  "Sun, 06 Nov 1994 08:49:61 GMT",
  "Sun, 06 Nov 1994 08:49:37 GMT\0",
  "not a date"
]
invalid_http.each do |s|
  begin
    Time.httpdate(s)
    puts "err #{s.inspect} => NO_ERROR"
  rescue ArgumentError => e
    puts "err #{s.inspect} => #{e.class}: #{e.message}"
  end
end
begin
  Time.httpdate("Sun, 32 Nov 1994 08:49:37 GMT")
  puts "err_day32=NO_ERROR"
rescue ArgumentError
  puts "err_day32=ArgumentError"
end
