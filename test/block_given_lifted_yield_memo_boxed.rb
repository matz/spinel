# each_with_object on a boxed receiver (an Array or an Integer at run
# time) in a program with a class including Enumerable takes the
# Enumerable builtin, emitted as one function. The memo, an empty Array
# held in a local, is typed only after that; the call with a block
# answers it, not the Enumerator of the blockless arm.
class Bag
  include Enumerable
  def initialize(*v) = (@v = v)
  def each(&b) = @v.each(&b)
end

def pick(k) = k.odd? ? [1, 2] : 3

def work(k)
  x = pick(k)
  m = []
  x.each_with_object(m) { |e, a| a << e }
rescue NoMethodError => e
  e.class
end

p work(1)
p work(2)
p Bag.new(1).to_a
