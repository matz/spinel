# A `when` runs its value's ===: a Method of a class's `new` that the
# program does not define (Class#new), named in a `when`, would run there,
# so it is refused at its line as a call of it is (docs/limitations.md).
# spinel: reject-unsupported: a Method of a class's `new` that the program does not define
class K
  attr_reader :v
  def initialize(a) = @v = a
end
m = K.method(:new)
p((case 1 when m then :hit else :miss end))
