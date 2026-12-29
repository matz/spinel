# A yielding method defined on one object answers from its def on: the class's runs until then, and for a dup.
class Bag
  def pair = yield(1, 2)
  def twice(k, m: 3) = [yield(k), yield(m)]
end
b = Bag.new
p b.pair { |p, q| p + q }, b.twice(5, m: 6) { |z| z * 2 }
def b.pair = yield([3, 4])
def b.twice(k, m: 3) = [:own, yield(k + m)]
p b.pair { |p, q| p + q }, b.twice(5, m: 6) { |z| z * 2 }
p b.dup.pair { |p, q| p + q }
