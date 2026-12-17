# spinel: int64
# A Time subclass instance dumps as CRuby's `Iu` record under its class's
# name, its own instance variables ahead of the Time's, and loads back as
# an instance of that class, its link id after its record.
class MyT < Time
  attr_accessor :tag
  def label = "stamp #{year}"
end
t = MyT.at(0).utc
p Marshal.dump(t)
u = Marshal.load(Marshal.dump(t))
p u.class, u, u.utc?, u.label

t2 = MyT.at(1_700_000_000, 123456789, :nsec).localtime("+09:00")
t2.tag = "x"
d = Marshal.dump([t2, t2])
p d
a = Marshal.load(d)
p a[0].class, a[0], a[0].tag, a[0].nsec, a[0].utc_offset, a[0].equal?(a[1])

s = MyT.at(-1_000_000_000_000, 5, :usec).utc
d = Marshal.dump({a: s, b: [s, Time.at(3).utc], c: s})
p d
h = Marshal.load(d)
p h[:a].class, h[:a], h[:a].usec, h[:a].equal?(h[:c]), h[:b][1].class

big = MyT.utc(123456, 7, 8, 9, 10, 11)
p Marshal.load(Marshal.dump(big)), Marshal.dump(Marshal.load(Marshal.dump(big))) == Marshal.dump(big)
z = MyT.at(100).getlocal("-05:30")
p Marshal.dump(z), Marshal.load(Marshal.dump(z)).utc_offset

begin
  Marshal.load("\x04\bIu:\bZzz\r \x80\x11\xC0\x00\x00\x00\x00\x06:\tzoneI\"\bUTC\x06:\x06EF".b)
rescue => e
  p e.class, e.message
end
