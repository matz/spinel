# each_with_object on a receiver that is either an Array or a class
# including Enumerable yields inside `each { }`, a lifted block, so its
# builtin is emitted as one function. The memo, an empty Array held in a
# local, is typed only after that; the function's return has to follow it
# rather than stay the Enumerator of the blockless arm.
class Bag
  include Enumerable
  def initialize(*v) = (@v = v)
  def each(&b) = @v.each(&b)
end

def pick(k) = k.odd? ? [1, 2] : Bag.new(3)

def work(k)
  x = pick(k)
  m = []
  x.each_with_object(m) { |e, a| a << e }
end

p work(1)
p work(2)
