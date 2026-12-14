# spinel: int64
# A Time keeps what a Float or Rational gives it below the nanosecond, as
# CRuby does: to_f answers the Float it was made from, subsec and to_r are
# exact, and ==, <=>, hash, +, -, round and the formats read it.
require "time"
t = Time.at(12345.678).utc
p t.to_f, t.subsec, t.to_r, t.nsec, t.usec
p t.inspect, t.to_s
p t.strftime("%N %3N %6N %9N %12N %15N %L")
u = Time.at(1.1).utc
p u.to_f, u.subsec, u.inspect
p (u + 0.1).to_f, (u + 0.1).subsec, (u - 0.3).to_f
p u - Time.at(0.3), Time.at(1.1) - Time.at(1.1), (u - Time.at(1)).class
p u == Time.at(1.1), u.eql?(Time.at(1.1)), u.hash == Time.at(1.1).hash
p u == Time.at(1, 100_000_000, :nsec), u <=> Time.at(1, 100_000_000, :nsec)
p u.round.to_f, u.round(3).subsec, u.floor(2).subsec, u.ceil(1).subsec, u.round(12).subsec
r = Time.at(Rational(1, 3)).utc
p r.to_f, r.subsec, r.to_r, r.nsec, r.inspect
p (r + Rational(1, 3)).subsec, (r + 1).subsec, (r + 0.5).subsec
p Time.at(1, Rational(1, 3), :nsec).utc.subsec, Time.at(1, 0.5, :usec).utc.subsec, Time.at(1, 1.5, :millisecond).utc.inspect
p Time.utc(2000, 1, 1, 0, 0, Rational(7, 3)).subsec, Time.utc(2000, 1, 1, 0, 0, 1.25).inspect
p Time.utc(2000, 1, 1, 0, 0, 0, Rational(1, 3)).subsec
p Time.at(0.1).utc.inspect, Time.at(-1.1).utc.inspect, Time.at(-1.1).to_f
p Time.at(1.5).utc.inspect, Time.at(1.25).utc.subsec, Time.at(2.2).utc.subsec
p u.to_i, u.sec, (u + 86400).to_f
p [u, Time.at(1.1)].uniq.size, {u => 1}[Time.at(1.1)]
p Time.at(1.1).utc.iso8601(12), Time.at(1.1).utc.xmlschema(3)
a = [Time.at(1.1), Time.at(1, 100_000_000, :nsec), Time.at(Rational(11, 10)), Time.at(1.1 + 1e-9)]
p a.sort.map(&:to_r), a.max.to_f, a.min.subsec
p Time.at(Rational(11, 10)) == Time.at(1, 100_000_000, :nsec), Time.at(1.1) > Time.at(Rational(11, 10))
t0 = Time.at(1_700_000_000.123456789)
p t0.to_f, t0.nsec, (t0 + 0.000000001).to_f, (t0 - t0.to_f).class
p (t0 - Time.at(1_700_000_000)).to_s, Time.at(t0.to_f) == t0, Time.at(t0.to_r) == t0
p t0.floor(9).subsec, t0.ceil(9).nsec - t0.nsec, t0.round(10).to_r == t0.to_r
x = Time.at(0.5).utc
p x.inspect, x.subsec, x.to_f, (x + 0.25).inspect, (x + Rational(1, 3)).inspect
w = [0.1, 0.2, 0.3, 1e9 + 0.1, -0.1, 1.7e9 + 0.987654321].map { |f| Time.at(f).to_f == f }
p w
p Time.now.to_f.class, Time.at(5).to_f, Time.at(5).subsec, Time.at(5, 500, :usec).inspect.size > 0
def u(x)
  p Time.utc(2000, 1, 1, 0, 0, 0, x).nsec
rescue => e
  p e.class
end
u("5"); u(5); u(5.5); u(Rational(1, 3)); u(nil); u(:a); u(1_000_000); u(-1); u(999_999.9); u(2**70)
def a(x)
  p Time.at(1, x).nsec
rescue => e
  p e.class
end
a(5); a(5.5); a(Rational(1, 3)); a(nil); a("5"); a(2**70 + 0.0)
def b(x)
  p Time.at(1, x, :nsec).subsec
rescue => e
  p e.class
end
b(5); b(5.5); b(Rational(1, 3)); b(nil); b("5")
