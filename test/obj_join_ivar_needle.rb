# Two subclasses of a class with its own ==, an element of their Array
# kept in an @ivar of another class and searched for in an Integer Array:
# Integer#== hands the compare to the object's ==, which a boxed value
# reaches. The two are not joined at their class.
class Coin
  attr_reader :w
  def initialize(w) = @w = w
  def ==(o) = o == @w
end
class Gold < Coin; end
class Silver < Coin; end
def mk(i) = i.even? ? Gold.new(i) : Silver.new(i)
arr = [mk(0), mk(1)]
class Bag
  def initialize(a)
    x = a[0]
    @c = x
  end
  def n = [0, 1, 0].count(@c)
  def has = [2, 0].include?(@c)
end
b = Bag.new(arr)
p b.n
p b.has
