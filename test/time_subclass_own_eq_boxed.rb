class Stamp < Time
  def ==(o) = :mine
end
a = Stamp.at(0)
b = Stamp.at(60)
p a == b
p a != b
x = [a, 5].first
p x == b
def eqq(u, v) = u == v
p eqq(a, b)
