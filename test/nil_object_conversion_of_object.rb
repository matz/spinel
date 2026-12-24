# A conversion a reopened Object or Kernel defines is that of an object that
# may be nil too, also where its class descends from a builtin class.
class Object
  def to_r = Rational(1, 9)
  def to_h = { own: 1 }
end
module Kernel
  def to_c = Complex(2, 3)
end
class Hh < Array; end
class Pl; end
def pick(i) = [Hh.new, nil][i]
x = ARGV.empty? ? Hh.new : nil
y = ARGV.empty? ? Pl.new : nil
p x.to_r, y.to_r, y.to_h, x.to_c, y.to_c
p (ARGV.empty? ? nil : Pl.new).to_a
