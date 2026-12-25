# Hash#== and Array#== ask an operand's respond_to? once, and its first answer decides
class Flip
  def initialize = @n = 0
  def respond_to?(n) = (@n += 1; puts "asked #{n} #{@n}"; @n == 2)
  def ==(o) = (puts "=="; true)
  def eql?(o) = (puts "eql?"; true)
end
class HSub < Hash; end
p({ a: 1 } == Flip.new)
p({ a: 1 }.eql?(Flip.new))
p({ a: 1 } != Flip.new)
p([1] == Flip.new)
p([{ a: 1 }] == [Flip.new])
p([[1]] == [Flip.new])
p(HSub.new == Flip.new)
p({ a: 1 } == HSub.new)
