# spinel: int64
# spinel: gc-stress
# Enumerator::Chain#size of sizes past the largest fixed Integer
class Big
  include Enumerable
  def initialize(n) = @n = n
  def each = yield(1)
  def size = @n
end
p [1].chain(Big.new(2**80)).size
p [1].chain(Big.new(2**62), Big.new(2**62)).size
p [1, 2].chain(Big.new(2**62), [3], Big.new(2**80), Big.new(2**62), [4]).size
p ([1].chain(Big.new(2**70)) + [2].chain(Big.new(2**70))).size
p [1].chain(1..(2**62), 1..(2**62)).size
p [1].chain(Big.new(2**62)).size
p [1].chain(-2**62..2**62 - 1, -2**62..2**62 - 1).size
p [1].chain(-9223372036854775807..9223372036854775807).size
