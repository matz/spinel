# A boxed Random or Enumerator keeps the methods the program gives its class
# when a later reopening defines one of them again.
class Random
  def tag = :a
  def to_s = "rnd"
end
class Enumerator
  def zz = :first
end

def show(x)
  p x.tag, x.to_s
end

[Random.new(1), 3].each { |x| show(x) unless x == 3 }
[[1, 2].each, 1.step(10, 3), 3].each { |x| p x.zz unless x == 3 }

class Random
  def tag = :b
end
class Enumerator
  def zz = :second
end

[Random.new(1), 3].each { |x| show(x) unless x == 3 }
[[1, 2].each, 1.step(10, 3), 3].each { |x| p x.zz unless x == 3 }
p Random.new(2).tag, [1].each.zz
