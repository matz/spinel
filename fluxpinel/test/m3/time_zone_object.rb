# a time zone object (utc_to_local and local_to_utc) in Time.new, Time.at, getlocal and localtime
class Tz
  attr_reader :name
  def initialize(n, off) = (@name, @off = n, off)
  def utc_to_local(t) = Time.utc(t.year, t.month, t.day, t.hour, t.min, t.sec) + @off
  def local_to_utc(t) = Time.utc(t.year, t.month, t.day, t.hour, t.min, t.sec) - @off
  def abbr(t) = "TZ"
  def dst?(t) = true
  def inspect = "#<Tz>"
end
z = Tz.new("x", 5400)
u = Time.utc(2020, 1, 2, 3, 4, 5.25r)
g = u.getlocal(z)
p g, g.utc_offset, g.zone, g.hour, g == u, g.dst?, g.utc?, g.subsec
p g.strftime("%F %T %z %Z"), g.to_s, (g + 60).zone, (g + 60).utc_offset, g.round.zone, g.dup.zone
n = Time.new(2020, 1, 2, 3, 4, 5, in: z); p n, n.zone, n.utc_offset, n.utc
p Time.new(2020, 1, 2, 3, 4, 5, z), Time.at(0, in: z), Time.now(in: z).zone
p u.dup.localtime(z), g.getutc, g.getlocal("+01:00").zone, g.hash == u.hash, g.eql?(u)
p (u.getlocal(Object.new) rescue [$!.class, $!.message])
p g.to_a.last, g.getlocal(nil).class
class Dz
  def utc_to_local(t) = (@u = t; t + (t.month < 6 ? 3600 : 7200))
  def local_to_utc(t) = t - (t.month < 6 ? 3600 : 7200)
  def inspect = "#<Dz>"
end
z = Dz.new
t = Time.new(2020, 5, 31, 23, 0, 0, in: z)
p t, t + 7200, (t + 7200).zone, (t + 7200) - 7200, t.zone.equal?(z), t.dst?, t.strftime("%Z|%z")
p Time.new("2020-07-01 00:00:00", in: z), Time.new("2020-07-01 00:00:00 +05:00", in: z), t.to_i, t.to_f, t.monday?, t.yday
p t - Time.at(0), t == Time.at(t.to_i), [t, Time.at(0)].min.to_i, Time.at(t).utc_offset, Time.at(t, in: z).zone
class Bad; def utc_to_local(t) = raise("no"); end
p (Time.at(0).getlocal(Bad.new) rescue $!.message)
class ZSub < Time; end
s = ZSub.at(0).getlocal(z); p s.class, s.zone, (s + 1).class
p Time.new("2000-01-01 00:00:00.123456789 UTC", precision: 3).nsec, Time.new("2000-01-01 00:00:00.123456 UTC").nsec
p Time.new(precision: 3).class, Time.new(2000, precision: 2).year, (Time.new(2000, foo: 1) rescue $!.message)

# the zone in a pattern, and a Time that keeps its zone
class FixedZone
  def utc_to_local(t) = t + 60
  def local_to_utc(t) = t - 60
  def inspect = "FixedZone"
end
t = Time.at(0).getlocal(FixedZone.new)
p t.deconstruct_keys([:zone]), t.deconstruct_keys(nil)[:zone], t.deconstruct_keys([:year])
p t.getlocal.zone, t.dup.localtime.zone, t.getlocal.utc_offset
def error = yield && nil rescue p($!.class, $!.message)
error { Time.new(2000, 1, 1, 0, 0, 0, FixedZone.new, in: FixedZone.new) }
error { Time.new(2000, 1, 1, 0, 0, 0, "+01:00", in: "+02:00") }
p Time.new(2000, 1, 1, 0, 0, 0, nil, in: "+02:00")
# precision: of Time.new
[-2, 1, 3, 9, 10, 12, 15, nil, 2.7].each { |n| p Time.new("2000-01-01 00:00:00.123456789012345Z", precision: n).subsec }
p Time.new("2000-01-01 00:00:00.123456789012345Z").subsec, Time.new("2000-01-01 00:00:00.5Z", precision: -1).nsec
error { Time.new("2000-01-01 00:00:00.5Z", precision: 0) }
