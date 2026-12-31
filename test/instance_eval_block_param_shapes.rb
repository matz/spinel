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

# a receiver made for the call is held until its parameter has it
def fill(i) = [i.to_s * 3, "y#{i}"].map { |s| s + "z" }
def made(i) = C.new([i, i.to_s])
bad = 0
50.times do |i|
  made(i).instance_eval { |a = fill(i), b| bad += 1 unless b.v == [i, i.to_s] && a.size == 2 }
  made(i).instance_eval { |*r| bad += 1 unless r[0].v == [i, i.to_s] }
  made(i).instance_eval { |*r, z| bad += 1 unless z.v == [i, i.to_s] }
  made(i).instance_eval { |b, c = fill(i)| bad += 1 unless b.v == [i, i.to_s] && c.size == 2 }
end
p bad
x = made(1)
x.instance_eval { |a = (x = made(2); fill(1)), b| p a, b.v }   # a default that assigns the receiver's local
p x.v
class C
  def self_last(pr) = instance_eval { |a = (pr.call; fill(1)), b| p a, b.v }
  def self_rest(pr) = instance_eval { |a = (pr.call; fill(1)), *r, b| p a, r, b.v }
end
y = made(3)
y.self_last(-> { y = made(4) })   # the same of a method's own self
y.self_rest(-> { y = made(5) })
p y.v

# instance_exec converts a splatted argument for a block without parameters too
class Listed
  def to_a = (puts "to_a"; [1])
end
c.instance_exec(*[Listed.new, 0].first) { p @v }
