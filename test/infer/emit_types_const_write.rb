# --emit-types writes a record for each constant write, with the
# constant's type, also where the write's value form is left out (a
# `K.new` the write guards against a read during initialize) and for a
# class a Struct.new or Class.new defines. The emit-types leg of
# infer-test reads this.
class Pt
  def initialize(x) = @x = x
end
P1 = Pt.new(1)
A1 = [Pt.new(2)]
S1 = Struct.new(:a)
S2 = S1.new(3)
K1 = Class.new
L1 = ->(x) { x + 1 }
N1 = 1
p P1.class, A1.size, S2.a, K1.class, L1.call(1), N1
