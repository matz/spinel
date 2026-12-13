# An element read back out of an Array of two subclasses of one class,
# written into a local and used there: the Array, the method and the
# local stay typed as the class (the infer-test checks mk's signature).
class Coin
  attr_reader :w
  def initialize(w) = @w = w
  def tag = "coin"
end
class Gold < Coin
  def tag = "gold"
end
class Silver < Coin
  def tag = "silver"
end
def mk(i) = i.even? ? Gold.new(i) : Silver.new(i)
arr = [mk(0), mk(1)]
x = arr[0]
y = arr[1]
puts x.tag, y.tag
puts x.w + y.w
x = y
puts x.tag
