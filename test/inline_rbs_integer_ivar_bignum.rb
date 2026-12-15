# spinel: int64
# An ivar an RBS seed declares Integer, written an Integer past the machine
# word: it is an Integer as declared, so the slot holds it as CRuby does,
# through a write, an op-write and an attr writer. Before, the write was
# refused, as no conversion keeps a Bignum in a 64-bit slot.
class Acc
  # @rbs @t: Integer
  # @rbs @n: Integer

  attr_accessor :n

  def initialize
    @t = 10**30
    @n = 1
  end

  def t = @t

  def bump
    @t += 1
    @t
  end
end

a = Acc.new
p a.t
p a.bump
a.n = 2**70
p a.n
a.n = 3
p a.n
