# a Method of Random.bytes taken on a boxed class value runs the program's own definition
class << Random
  alias old bytes
  def bytes(n) = "seven"
end
BX = [Random, 1]
k = BX[0]
p k.bytes(3), k.method(:bytes).call(3), k.public_method(:bytes).call(4)
p [3].map(&k.method(:bytes)), k.method(:bytes).to_proc.call(1)
p k.method(:bytes).call(2) { }
p Random.old(2).size, Random.new(1).method(:bytes).call(2).size
