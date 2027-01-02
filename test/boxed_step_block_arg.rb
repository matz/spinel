# A callable passed as &pr to step, upto or downto of a boxed number, beside a class with its own method of the name
class Walk
  def step(*a, **k) = (yield [:step, a, k]; self)
  def upto(x) = (yield [:upto, x]; self)
  def downto(x) = (yield [:downto, x]; self)
end

class Any
  def method_missing(n, *a) = (yield [:missing, n, a]; self)
  def respond_to_missing?(*) = true
end

class Bare < BasicObject
  def hi = 1
end

class Holder
  def initialize(&b) = @b = b
  def go(r) = r.step(3, 1, &@b)
end

Seen = []
def seen = (r = Seen.dup; Seen.clear; r)
def add(x) = Seen << x
def fwd(r, &b) = r.step(3, 1, &b)
def named(r, &b) = (b.call(0); r.upto(2, &b))
pr = proc { |x| Seen << x }

[1, 1.5, 1r, 1..4, Walk.new, Any.new, 5].each do |r|
  if r.is_a?(Range)
    r.step(2, &pr)
  else
    r.step(3, 1, &pr)
  end
  p seen
end
[1, Walk.new].each do |r|
  r.step(3, &pr)
  r.step(-1, -1, &pr)
  r.step(by: 1, to: 2, &pr)
  r.step(2.0, 0.5, &pr)
  r.upto(3, &pr)
  r.downto(0, &pr)
  r.step(3, 1, &lambda { |x| Seen << x })
  r.step(3, 1, &method(:add))
  p seen
  fwd(r) { |x| Seen << x }
  named(r) { |x| Seen << x }
  Holder.new { |x| Seen << x }.go(r)
  p seen
  p r.step(3, 1, &pr).equal?(r)
  seen
end

$reads = []
def read(x) = ($reads << x.class; x)
[1, Walk.new].each { |r| read(r).step(read(3), read(2), &read(pr)) }
p $reads, seen

[1, "x", nil, :a, Bare.new].each do |r|
  r.step(3, 1, &pr)
rescue NoMethodError => e
  puts e.message
end
p seen
