# Two subclasses of one class where one overrides a method the class has
# from an included module (Enumerable, Comparable, a module of the
# program's) or from attr_reader, taking an argument the reader does not:
# a slot that sees both keeps each object's own method.

# the base includes Enumerable; one subclass overrides what it gives
class Coll
  include Enumerable
  def initialize(*a) = @a = a
  def each(&b) = (@a.each(&b); self)
end
class Plain < Coll; end
class Fancy < Coll
  def map = ["fancy"]
  def first = :first
  def count = 99
  def include?(x) = :yes
end
def coll(i) = i.even? ? Fancy.new(i, 2) : Plain.new(i + 3)
2.times do |i|
  c = coll(i)
  p c.map { |v| v * 2 }, c.first, c.count, c.include?(1)
end

# the base includes Comparable; one subclass overrides what it gives
class Ver
  include Comparable
  attr_reader :n
  def initialize(n) = @n = n
  def <=>(o) = n <=> o.n
end
class Lax < Ver; end
class Odd < Ver
  def between?(a, b) = :odd
  def >(o) = :gt
end
def ver(i) = i.even? ? Odd.new(i + 5) : Lax.new(i)
y = Lax.new(3)
2.times { |i| p ver(i).between?(y, y), ver(i) > y }

# the base includes a module of the program's; one subclass overrides it
module Greets
  def hi = "module hi"
  def twice = hi * 2
end
class Greeter
  include Greets
  def initialize(w) = @w = w
end
class Quiet < Greeter; end
class Loud < Greeter
  def hi = "LOUD"
end
def greeter(i) = i.even? ? Loud.new(i) : Quiet.new(i)
2.times { |i| p greeter(i).hi, greeter(i).twice }

# the base's reader takes no argument; a subclass's method takes one
class Gauge
  attr_reader :val
  def initialize(w) = @val = w
end
class Fixed < Gauge; end
class Scaled < Gauge
  def val(x = 2) = x * 10
end
def gauge(i) = i.even? ? Scaled.new(i) : Fixed.new(i + 1)
p gauge(0).val(4), gauge(0).val, gauge(1).val

# the base's method takes no argument; a subclass's takes one
class Meter
  def initialize(w) = @w = w
  def val = @w
end
class Same < Meter; end
class Wide < Meter
  def val(x = 2) = x * 10
end
def meter(i) = i.even? ? Wide.new(i) : Same.new(i + 1)
p meter(0).val(4), meter(0).val, meter(1).val
