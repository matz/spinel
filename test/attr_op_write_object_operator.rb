# `recv.attr op= v` on an accessor that holds an object calls the object's
# own operator, and stores what the operator answers.
class Count
  attr_reader :n
  def initialize(n)
    @n = n
  end

  def +(o)
    @n + o
  end
end
class Holder
  attr_accessor :b
end
h = Holder.new
h.b = Count.new(1)
h.b += 1
p h.b

# an operator that answers its own class, over many collections
class Vec
  attr_reader :n
  def initialize(n)
    @n = n
  end

  def -(o)
    Vec.new(@n - o)
  end

  def &(o)
    Vec.new(@n & o.n)
  end
end
class Body
  attr_accessor :v
end
b = Body.new
b.v = Vec.new(9)
500.times { b.v -= 1 }
p b.v.n
b.v &= Vec.new(7)
p b.v.n

# the receiver, the operand and the operator run once, in this order
class Loud
  def -(o)
    puts "op"
    o
  end
end
class Box
  attr_accessor :l
end
def recv(x)
  puts "recv"
  x
end

def operand
  puts "operand"
  3
end
x = Box.new
x.l = Loud.new
recv(x).l -= operand
p x.l

# no such operator, and a frozen receiver
class Bare
end
class Keep
  attr_accessor :o
end
k = Keep.new
k.o = Bare.new
begin
  k.o += 1
rescue NoMethodError => e
  puts e.message
end
p k.o.class

class Shut
  attr_accessor :w
end
s = Shut.new
s.w = Vec.new(3)
s.freeze
begin
  s.w -= 1
rescue FrozenError => e
  puts e.class
end
p s.w.n

# a Struct member, and values whose operator is the builtin's
Pair = Struct.new(:c)
q = Pair.new(Count.new(4))
q.c += 3
p q.c

class At
  attr_accessor :t
  def initialize(t)
    @t = t
  end
end
t = At.new(Time.at(100))
t.t -= 40
p t.t.to_i

class Text
  attr_accessor :s
end
w = Text.new
w.s = "ab"
w.s *= 2
p w.s

class Part
  attr_accessor :r
  def initialize(r)
    @r = r
  end
end
r = Part.new(1r)
r.r += 1
p r.r

# numbers, an Array and String + keep their store
class Plain
  attr_accessor :i, :f, :a, :s
  def initialize
    @i = 1
    @f = 1.5
    @a = [1]
    @s = "a"
  end
end
o = Plain.new
o.i += 2
o.f *= 2
o.a += [2]
o.s += "b"
p o.i, o.f, o.a, o.s

# the receiver is a block parameter, an element, or another value whose class
# is known late
class Step
  attr_accessor :v, :list
  def initialize(v)
    @v = v
    @list = [1]
  end
end
Wrap = Struct.new(:step)
def lower(x)
  x.v -= 1
  nil
end

def pass(x)
  yield x
end

def current
  $current
end
g = Step.new(Vec.new(100))
[g].each { |x| x.v -= 1 }
{z: g}[:z].v -= 1
{z: g}.each_value { |x| x.v -= 1 }
{z: g}.each { |_k, x| x.v -= 1 }
[g].each_with_index { |x, i| x.v -= i + 1 }
p [g].inject(0) { |a, x| x.v -= 1; a + 1 }
[[g]].each { |r| r.each { |x| x.v -= 1 } }
[g].find { |x| x.v }.v -= 1
Wrap.new(g).step.v -= 1
lower(g)
pass(g) { |x| x.v -= 1; nil }
$current = g
$current.v -= 1
current.v -= 1
LAST = g
LAST.v -= 1
->(x) { x.v -= 1; nil }.call(g)
p g.v.n
[g].each { |x| x.list += [2] }
{z: g}[:z].list -= [1]
p g.list
