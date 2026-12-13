class Coin
  attr_accessor :v
  def initialize(w) = @v = w
end
class Gold < Coin
  def v = @v * 10
  def v=(x)
    @v = x + 1000
  end
end
class Silver < Coin
end
def mk(i) = i.even? ? Gold.new(i + 2) : Silver.new(i)
coins = [mk(0), mk(1)]
coins[0].v &&= 7
p coins[0].v
p coins[1].v
