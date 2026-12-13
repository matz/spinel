class Coin
  attr_reader :w
  def initialize(w) = @w = w
  def <=>(o) = o.w <=> @w
  def tag = "coin"
end
class Gold < Coin
  def tag = "gold"
end
class Silver < Coin
  def tag = "silver"
end
def mk(i) = i.even? ? Gold.new(i) : Silver.new(i)
arr = [mk(0), mk(1), mk(2)]
s = arr.sort
p s[0].w
p s.map(&:tag)
arr.sort!
p arr[0].tag
