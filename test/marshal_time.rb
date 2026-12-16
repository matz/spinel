# spinel: int64
# Marshal.dump of a Time writes CRuby's _dump record (`Iu:Time`, the UTC
# civil fields packed in 8 bytes, the years past them, and the nano_num,
# nano_den, submicro, offset and zone instance variables), and Marshal.load
# reads it back: UTC stays UTC, an offset stays fixed under the zone's name,
# and the part below the microsecond survives exactly.
d = Marshal.dump(Time.at(0).utc)
p d
t = Marshal.load(d)
p t, t.utc?, t.zone

ns = Time.at(0, 123456789, :nsec).utc
p Marshal.dump(ns)
u = Marshal.load(Marshal.dump(ns))
p u.nsec, u == ns

third = Time.at(0, 1r/3, :nsec).utc
p Marshal.dump(third)
w = Marshal.load(Marshal.dump(third))
p w.subsec, w == third

f = Marshal.load(Marshal.dump(Time.at(1700000000, in: "+09:00")))
p Marshal.dump(Time.at(1700000000, in: "+09:00"))
p f, f.zone, f.utc_offset, f.utc?

p Marshal.dump(Time.utc(1800, 1, 1)), Marshal.load(Marshal.dump(Time.utc(1800, 1, 1)))
p Marshal.dump(Time.utc(70000, 1, 1)), Marshal.load(Marshal.dump(Time.utc(70000, 1, 1)))

# one Time twice is one object, and so is one zone name
a = [Time.at(5).utc] * 2
p Marshal.dump(a)
b = Marshal.load(Marshal.dump(a))
p b, b[0].equal?(b[1])
p Marshal.dump([Time.at(1).utc, Time.at(2).utc])

# a local Time loads with its offset and zone fixed
lt = Time.at(1720000000)
l = Marshal.load(Marshal.dump(lt))
p l == lt, l.utc_offset == lt.utc_offset, l.zone == lt.zone, l.utc?
p Marshal.dump(l) == Marshal.dump(lt)
p l.getlocal("+01:00").zone

# in an object's instance variable, and as a Range's ends
class Ev
  attr_reader :at, :name
  def initialize(at, name); @at = at; @name = name; end
end
e = Marshal.load(Marshal.dump(Ev.new(Time.utc(2001, 2, 3, 4, 5, 6), "x")))
p e.at, e.name, e.at.year
p Marshal.load(Marshal.dump(Ev.new(nil, "y"))).at
r = Marshal.load(Marshal.dump(Time.at(0).utc..Time.at(5).utc))
p r, r.exclude_end?
p Marshal.load(Marshal.dump({t: Time.utc(2020, 1, 2, 3, 4, 5.5r)}))
