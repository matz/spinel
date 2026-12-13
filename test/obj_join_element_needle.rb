class Coin
  attr_reader :w
  def initialize(w) = @w = w
  def ==(o) = o == @w
end
class Gold < Coin; end
class Silver < Coin; end
def mk(i) = i.even? ? Gold.new(i) : Silver.new(i)
arr = [mk(0), mk(1)]
p [0, 1, 0].count(arr[0])
p [0, 1].include?(arr[1])
