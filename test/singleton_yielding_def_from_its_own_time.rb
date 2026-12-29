# A yielding method defined on one object answers from its def on: the class's runs until then, and for a dup.
class Bag
  def initialize(n) = @n = n
  def each
    yield @n
    yield @n + 1
    :each
  end
end
b = Bag.new(1)
v = b.each { |x| p x }
p v
def b.each
  yield 7
  yield 8
  :own
end
v = b.each { |x| p x }
p v
for x in b
  break if x == 8
  p x
end
p x
c = b.dup
c.each { |x| p x }
