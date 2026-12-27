# A splat and Array() of a Time use its to_a, a subclass's own where it has one; clamp between objects of one
# subclass gives one of them, and localtime on a frozen local one changes nothing.
def mk(n) = n ? Time.at(1, in: "UTC") : nil
t = mk(true)
p t.to_a.size, [*t].size, [*t, 0].size, [*mk(false)]
a, b = *t
p a, b
def count(*a) = a.size
p count(*t)
x = [t, 1][0]
p [*x].size, count(*x), Array([t, 1][ARGV.size]).size
class Stamp < Time
  def to_a = [1, 2]
  def to_i = 7
  def who = :stamp
end
s = Stamp.at(1)
p [*s], count(*s), Array(s), Array([Stamp.at(1), 5][ARGV.size])
c, d = *s
p c, d
class Plain < Time; end
p [*Plain.at(1)].size, Array([Plain.at(1), 2][0]).size, Array(Time.at(1)).size
r = s.clamp(s, s)
p r.class, r.to_i, r.who
f = Plain.at(100).freeze
p f.localtime.to_i, f.frozen?
u = Plain.at(100).utc.freeze
begin; u.localtime; rescue => e; p e.class; end
