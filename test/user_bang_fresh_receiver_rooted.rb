# spinel: gc-stress
# A fresh receiver of a user-defined ! or != stays rooted while the
# method, which allocates, runs.
class Neg
  def initialize(b) = @b = b
  def ! = !(Object.new; @b)
  def !=(o) = (Object.new; [@b] != [o])
end
p !(Object.new; Neg.new(false))
p !Neg.new(true)
p Neg.new(1) != 1
p (Object.new; Neg.new(true)).equal?(Neg.new(true))
n = 0
200.times { n += 1 if !(Object.new; Neg.new(false)) }
p n
