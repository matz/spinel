class Coin
  def initialize(w) = @w = w
end
class Gold < Coin
  attr_accessor :karat
  def initialize(w) = (super; @karat = 24)
end
class Silver < Coin
end
def mk(i) = i.even? ? Gold.new(i) : Silver.new(i)
coins = [mk(0), mk(1)]
coins[0].karat += 1
p coins[0].karat
coins.first.karat -= 4
p coins.first.karat
coins[0].karat &&= 9
p coins[0].karat
