# spinel: gc-stress
# The body of an instance_eval block gives the variable its receiver was read from another object: self stays the first
# one, which nothing else holds then (SPINEL_GC_STRESS=2 frees it).
class C
  def initialize(v) = @v = v
  def v = @v
  def inner(&b) = instance_eval(&b)
end

class Other
  def initialize(v) = @v = v
end

def fill(i) = [i.to_s * 3, "y#{i}"].map { |s| s + "z" }
def made(i) = C.new([i, i.to_s])

x = made(1)
x.instance_eval { x = made(2); fill(3); p @v }
p x.v

x = made(1)
x.instance_exec(5) { |i| x = made(2); fill(i); p @v }

x = made(1)
change = -> { x = made(2) }
x.instance_eval { change.call; fill(3); p @v }

$x = made(1)
$x.instance_eval { $x = made(2); fill(3); p @v }

def swap = $x = made(4)
$x.instance_eval { swap; fill(3); p v }

class H
  def initialize = @x = made(1)
  def reset = @x = made(2)
  def go(h) = @x.instance_eval { h.reset; fill(3); p @v }
  def x = @x
end
h = H.new
h.go(h)
p h.x.v

def param(y)
  y.instance_eval { y = made(6); fill(3); p @v }
  y.v
end
p param(made(5))

y = made(7)
y.inner { y = made(8); fill(3); p @v }
p y.v

z = [made(9), Other.new([10, "10"])]
2.times do |i|
  o = z[i]
  z[i] = nil
  o.instance_eval { o = nil; fill(3); p @v }
end

# an argument of the call that does it, or an instance_eval parameter's default
r1 = made(11)
r1.instance_exec((r1 = made(2); fill(3); 5)) { |i| fill(i); p @v }

r2 = made(12)
r2.instance_exec((r2 = made(2); fill(3); 5)) { |i| p i, @v }

$x = made(15)
$x.instance_exec(swap.v.size) { |i| fill(i); p @v }

r6 = made(16)
r6.instance_eval { |s, t = (r6 = made(2); fill(3); 8)| p t, @v, s.v }
