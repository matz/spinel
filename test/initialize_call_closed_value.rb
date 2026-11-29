# An explicit call of initialize its visibility refuses raises
# NoMethodError, and that raise is the call's value: from outside the
# class, a protected one from outside its family, a public_send.
class K
  attr_reader :v
  def initialize(x) = @v = x
  def re = (public_send(:initialize, 4) rescue $!.class)
end
class P
  attr_reader :v
  def initialize(x) = @v = x
  protected :initialize
end
k = K.new(1)
p((k.initialize(2) rescue $!.class))
p [(k.initialize(1) rescue 1), (k.initialize(2) rescue 2)]
p [1, 2].map { |i| (k.initialize(i) rescue i * 10) }
p((k.public_send(:initialize, 3) rescue $!.class))
p k.re
def f(o) = (o.initialize(5) rescue :e)
p f(k)
r = begin; k.initialize(6); rescue NoMethodError => e; e.class; end
p r, k.v
o = P.new(1)
p((o.initialize(7) rescue $!.class), o.v)
