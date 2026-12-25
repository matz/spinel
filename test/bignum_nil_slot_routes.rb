# spinel: int64
# A nil an Integer slot can hold, flowing into a Bignum member, attribute or parameter
def none = [1].index(7)

S = Struct.new(:v) do
  def clr = self.v = nil
  def clr2 = self[:v] = none
end
a = S.new(2**70)
a.clr
p a.v.to_i
a = S.new(2**70)
a.clr2
p a.v.to_i
a = S.new(2**70)
a.send(:v=, none)
p a.v.to_i

T = Struct.new(:v)
T.new(2**70)
p T.new(*[none]).v.to_i
p T.new.v.to_i
p T[none].v.to_i
p T.new([nil, "a"][0]).v.to_i

W = Struct.new(:v, keyword_init: true)
W.new(v: 2**70)
p W.new(v: none).v.to_i
D = Data.define(:v)
D.new(2**70)
p D.new(none).v.to_i
p D.new(v: none).v.to_i
p D.new(2**70).with(v: none).v.to_i

class K
  attr_accessor :w
  attr_reader :v
  def initialize = @v = 2**70
  def clear = @v = none
  def kw(x:) = x
  def opt(x = none) = x
end
k = K.new
k.clear
p k.v.to_i
k.w = 2**70
k.w = none
p k.w.to_i
k.kw(x: 2**70)
p k.kw(x: none).to_i
k.opt(2**70)
p k.opt.to_i

class A
  def f(x) = x
end
class B < A
  def f(x) = super
end
B.new.f(2**70)
p B.new.f(none).to_i

def f(x) = x
f(2**70)
p f(none).to_i
p f(send(:none)).to_i
p method(:f).call(none).to_i
p send(:f, none).to_i
p f(3) & 1
