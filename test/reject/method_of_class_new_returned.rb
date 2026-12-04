# A Method handed to a method that answers it is read where that method is
# called: a Method of a class's `new` that the program does not define
# (Class#new), handed to `keep` and called on keep's answer, would run
# there, so it is refused at its line as a call of it is
# (docs/limitations.md).
# spinel: reject-unsupported: a Method of a class's `new` that the program does not define
class K
  attr_reader :v
  def initialize(a) = @v = a
end
def keep(x) = x
p keep(K.method(:new)).call(1).v
