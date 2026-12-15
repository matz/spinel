# spinel: int64 -- seconds past 2^31
# A Time whose year does not fit a C int (past 2147485547, before
# -2147481748) answers its year, and prints and formats it, as any other.
require "time"
[67767976233532800, 67767976233532799, 2**62, -2**62, -67768040609740800, -67768040609740801, 2**40, -2**40].each do |s|
  t = Time.at(s).utc
  p t.year
  puts t.to_s
  puts t.inspect
  puts t.strftime("%Y-%m-%d %H:%M:%S %C %y %j %a %b|%F|%c")
  p [t.month, t.day, t.hour, t.min, t.sec, t.wday, t.yday]
  puts t.iso8601, t.httpdate
  f = Time.at(s, in: "+05:30")
  puts f.to_s, f.year
  g = Time.at(s, in: "-09:18:59")
  puts g.to_s, g.inspect, g.utc_offset
end
t = Time.at(2**62).utc
p (t + 86400).day, (t + 86400 * 400).year
p Time.at(2**62).utc == Time.at(2**62)
p Time.at(2**62).utc.year - Time.at(2**62 - 86400 * 366).utc.year
