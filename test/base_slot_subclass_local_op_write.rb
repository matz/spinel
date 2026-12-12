# `x op= v` on a local typed as a base class calls the operator of the class
# the object is, and takes back an object of a class below: the base
# class's operator was called directly, and its answer, typed as a
# subclass, was assigned to the local without a cast, which the C compiler
# rejected.
class Coin
  def -(o) = Silver.new
  def tag = "coin"
end

class Gold < Coin
  def -(o) = Gold.new
  def tag = "gold"
end

class Silver < Coin
  def tag = "silver"
end

#: (Integer) -> Coin
def mk(i) = i.even? ? Gold.new : Silver.new

w = mk(0)
w -= 1
p w.tag
v = mk(1)
v -= 1
p v.tag

class Note
  def +(o) = Rest.new
  def tag = "note"
end

class Rest < Note
  def tag = "rest"
end

class Beat < Note
end

#: (Integer) -> Note
def nt(i) = i.even? ? Beat.new : Rest.new

n = nt(0)
n += 1
p n.tag

# the local's value before a right-hand side that assigns it is the
# operator's receiver, also where a class below overrides the operator
class Tally
  attr_reader :n
  def initialize(n) = @n = n
  def +(o) = Tally.new(@n + o)
  def tag = "tally#{@n}"
end

class Wider < Tally
  def +(o) = Wider.new(@n + o * 10)
end

p Wider.new(1).tag
t = Tally.new(1)
t += (t = Tally.new(7); [1, 2].sum { |q| q * 2 })
puts t.tag
u = Tally.new(1)
u += begin
  u = Tally.new(50)
  Integer("zz")
rescue ArgumentError
  3
end
puts u.tag

# (and where the local holds an object of the class below)
#: (Integer) -> Tally
def ta(i) = i.even? ? Wider.new(i) : Tally.new(i)

w = ta(2)
w += (w = ta(1); 3)
p [w.class, w.tag]

# a local that holds nil raises the NoMethodError `x + 1` raises
class Step
  attr_reader :v
  def initialize(v) = @v = v
  def +(n) = Step.new(@v + n)
end

class Leap < Step
  def +(n) = Leap.new(@v + n * 10)
end

#: (Integer) -> Step
def st(i) = i.even? ? Leap.new(i) : Step.new(i)

#: (Integer) -> Step?
def maybe_st(i) = i > 5 ? st(i) : nil

q = maybe_st(ARGV.size)
begin
  q += 1
  p q.v
rescue NoMethodError => e
  puts e.message
end

# an operator whose argument can be nil (`def +(n = nil)`), below a class
# whose operator takes a plain Integer, and above one
class Gauge
  attr_reader :v
  def initialize(v) = @v = v
  def +(n) = Gauge.new(@v + n)
end

class Dial < Gauge
  def +(n = nil) = Dial.new(@v + (n || 100))
end

class Meter < Gauge; end

#: (Integer) -> Gauge
def ga(i) = i.even? ? Dial.new(i) : Meter.new(i)

p (Dial.new(1) + nil).v
g = ga(0)
g += 1
p [g.class, g.v]
m = ga(1)
m += 1
p [m.class, m.v]

class Scale
  attr_reader :v
  def initialize(v) = @v = v
  def +(n = nil) = Scale.new(@v + (n || 50))
end

class Notch < Scale
  def +(n) = Notch.new(@v + n * 10)
end

class Mark < Scale
  def +(n = nil) = Mark.new(@v + (n || 7))
end

class Plain < Scale; end

#: (Integer) -> Scale
def sc(i) = i % 3 == 0 ? Notch.new(i) : i % 3 == 1 ? Mark.new(i) : Plain.new(i)

p (Scale.new(1) + nil).v
p (Mark.new(1) + nil).v
a = sc(0)
a += 1
p [a.class, a.v]
b = sc(1)
b += 1
p [b.class, b.v]
d = sc(2)
d += 1
p [d.class, d.v]
