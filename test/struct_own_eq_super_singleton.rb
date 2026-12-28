# super from a Struct's or Data's own == and eql?: an object given a singleton
# method is still of its class, and a subclass's object is not
class S < Struct.new(:v)
  def ==(x) = super
  def eql?(x) = super
end
class T < S; end
a = S.new(1); b = S.new(1); c = S.new(2)
def a.extra = :extra
p a.extra, [a == b, b == a, a == c, c == a]
p [a.eql?(b), b.eql?(a), a.eql?(c), c.eql?(a)]
d = S.new(1)
def d.other = :other
p [a == d, a.eql?(d)]
p [a == T.new(1), T.new(1) == a, a.eql?(T.new(1)), T.new(1).eql?(a)]
p [[a] == [b], [b].include?(a), a == 5, a.eql?(nil)]
D = Data.define(:v) do
  def ==(x) = super
  def eql?(x) = super
end
e = D.new(1)
def d.third = :third
p [e == D.new(1), e.eql?(D.new(1)), e == a, a == e]
