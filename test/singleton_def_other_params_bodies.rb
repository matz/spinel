# A method defined on one object that takes other parameters than its class's: the class's runs until the def has,
# and for a dup, with the arguments the call passed.
class Bag
  attr_reader :n
  def initialize(n) = @n = n
  def each
    yield @n
    yield @n * 2
    self
  end
  def scale(k) = @n * k
  def name = "bag#{@n}"
  def add(a, b, c = 3) = [@n, a, b, c]
end
b = Bag.new(2)
def b.each(step = 1)
  yield @n + step
  :own
end
def b.scale(k, by: 10)
  raise ArgumentError, "neg" if k < 0
  @n * k * by
rescue ArgumentError => e
  e.message
end
def b.name(up = false)
  s = super()
  up ? s.upcase : s + "!"
end
def b.add(a, *r) = [:own, a, r]
c = b.dup
r = []
p b.each { |x| r << x }
p r
p c.each { |x| r << x }.equal?(c), r
p b.scale(3), b.scale(3, by: 2), b.scale(-1), c.scale(3)
p b.name, b.name(true), c.name
p b.add(1, 2), b.add(1), c.add(1, 2), c.add(1, 2, 4)
