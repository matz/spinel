# A block given to an object's instance_eval gets the receiver as its one argument, whatever the parameters.
class C
  def initialize(v = 7) = @v = v
  def ev(&b) = instance_eval(&b)
  def v = @v
  def inner = instance_eval { |s, t = 1| [s.v, t, @v] }
end
class B < C
  def inner_rest = ev { |*s| [s.size, s[0].v] }
end
class Pair < C
  def to_ary = [1, 2]
end

c = C.new
c.instance_eval { |*s| p s.size, s[0].equal?(c) }
c.instance_eval { |s, t = 4| p s.v, t }
c.instance_eval { |s = 3| p s.v }
c.instance_eval { |s, *r| p s.v, r }
c.instance_eval { |s, t| p s.v, t }
c.instance_eval { |*s, t| p s, t.v }
c.instance_eval { |a = 1, *r, b, d| p a, r, b.v, d }
c.instance_eval { |s, (a, b), d| p s.v, a, b, d }
c.instance_eval { |s, t = @v, k: (@v + 1), **o| p s.v, t, k, o }
c.instance_eval { p _1.v, _2 }

# through a method that passes its block on
c.ev { |*s| p s.size, s[0].v }
c.ev { |s, t = s.v, u = "a"| p s.v, t, u }
c.ev { |a = 1, b| p a, b.v }
c.ev { |s| C.new(4).ev { |t, u = s.v| p s.v, t.v, u, @v } }

# on self
p c.inner, B.new(8).inner, B.new(9).inner_rest

# a receiver with to_ary is spread as any lone argument is
Pair.new.instance_eval { |a, b| p a, b, @v }
Pair.new.ev { |a, (b, d), e = 4| p a, b, d, e }
Pair.new.ev { |a| p a.v }
