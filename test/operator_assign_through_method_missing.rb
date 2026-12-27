# `x op= v` on an object whose class has no such operator calls it all the same:
# method_missing takes the call, and without one it is NoMethodError.
class Rec
  def method_missing(name, *args) = [name, *args]
  def respond_to_missing?(*) = true
end

class Holder
  attr_accessor :w
  attr_reader :n

  def initialize
    @w = Rec.new
    @n = 0
  end

  def in_ivar
    @w **= 2
    @n += 1
    @w
  end
end

class Shared
  @@w = Rec.new
  def self.run
    @@w -= 4
    @@w
  end
end

class Picky
  def method_missing(name, *args) = name == :** ? 5 : super
  def respond_to_missing?(name, priv = false) = name == :**
end

class Chain
  attr_reader :log

  def initialize = @log = []

  def method_missing(name, *args)
    @log << [name, *args]
    self
  end

  def respond_to_missing?(*) = true
end

class Own
  def **(other) = [:own, other]
end

class Bare
end

w = Rec.new
w **= 2
p w
w = Rec.new
w += 1
p w
w = Rec.new
w -= 1
p w
w = Rec.new
w *= 3
p w
w = Rec.new
w /= 3
p w
w = Rec.new
w %= 3
p w
w = Rec.new
w <<= 3
p w
w = Rec.new
w >>= 3
p w
w = Rec.new
w &= 3
p w
w = Rec.new
w |= 3
p w
w = Rec.new
w ^= 3
p w

h = Holder.new
p h.in_ivar, h.n
h = Holder.new
h.w **= 3
p h.w
h = Holder.new
h.w += 3
p h.w

$g = Rec.new
$g *= 7
p $g
p Shared.run

boxed = [Rec.new, 3][0]
boxed **= 2
p boxed
number = [Rec.new, 3][1]
number **= 2
p number

def on_param(x)
  x -= 1
  x
end
p on_param(Rec.new), on_param(5)

v = Rec.new
r = (v **= 8)
p r, v

c = Chain.new
3.times { |i| c += i }
p c.class, c.log

k = Picky.new
k **= 2
p k
begin
  k = Picky.new
  k += 1
rescue NoMethodError => e
  puts e.message
end

o = Own.new
o **= 2
p o

b = Bare.new
begin
  b **= 2
rescue NoMethodError => e
  puts e.message
end
p b.class
p defined?(b += 1)

i = 0
i += 1 while i < 3
p i
