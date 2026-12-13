class Coin
  attr_reader :w
  def initialize(w) = @w = w
  def <=>(o) = @w <=> o.w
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
p arr.max.tag
p arr.min.tag
