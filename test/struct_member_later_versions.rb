# A def or a visibility word in a later body of a class stands over a
# Struct's or a Data's member accessor, or an attribute's, from there on:
# the calls before it reach the accessor.
def write(r)
  r.b = 5
  r[:b]
rescue NoMethodError => e
  e.message
end
def read(r)
  r.a
rescue NoMethodError => e
  e.message
end

S = Struct.new(:a, :b)
class Sub < S; end
def s(r) = p(read(r), write(r))
s(Sub.new(1, 2))
class Sub
  private :a, :b=
end
s(Sub.new(1, 2)); s(S.new(3, 4))
class S
  def a = [:again, self[:a]]
end
s(S.new(3, 4))
p S.new(3, 4), S.new(3, 4).to_a, S.new(3, 4) == S.new(3, 4)

class Over < Struct.new(:a, :b)
  def sum = a + b
end
class Under < Over; end
def o(r) = p(read(r), r.sum)
o(Under.new(4, 1)); o(Over.new(1, 1))
class Under
  def a = super * 10
end
o(Under.new(4, 1)); o(Over.new(1, 1))
class Over
  private :a
end
o(Under.new(4, 1)); o(Over.new(1, 1))

D = Data.define(:a) do
  def twice = a * 2
end
class DSub < D; end
def d(r) = p(read(r), r.twice)
d(D.new(a: 4)); d(DSub.new(a: 4))
class DSub
  private :a
end
class D
  def a = 9
end
d(D.new(a: 4)); d(DSub.new(a: 4))
p D.new(a: 1).to_h

module In
  P = Struct.new(:a) do
    def show = "<#{a}>"
  end
end
p In::P.new(1).show, read(In::P.new(1))
module In
  class P
    private :show
  end
end
p((In::P.new(1).show rescue $!.message))

class Attr
  attr_accessor :a, :b
  def initialize(a, b) = (@a = a; @b = b)
  def [](_) = @b
end
s(Attr.new(1, 2))
class Attr
  private :a, :b=
end
s(Attr.new(1, 2))
