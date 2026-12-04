# A Method a forwarder spreads from its rest binds the parameters of the
# methods its call enters: a Method of a class's `new` that the program
# does not define (Class#new), spread by `fw` into `keep`, which answers
# it, and called on fw's answer, would run there, so it is refused at its
# line as a call of it is (docs/limitations.md).
# spinel: reject-unsupported: a Method of a class's `new` that the program does not define
class K
  attr_reader :v
  def initialize(a) = @v = a
end
def keep(x) = x
def fw(*a) = keep(*a)
f = fw(K.method(:new))
p f.call(1).v
