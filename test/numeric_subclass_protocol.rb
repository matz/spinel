# A subclass of Numeric gets the rest of CRuby's Numeric over its own
# operators (builtins/numeric.rb): the complex-plane readers (real, imag,
# conj, abs2, arg, rect, polar), numerator and denominator over to_r,
# fdiv, quo, div, modulo, divmod and remainder over / and floor, eql?,
# dup and clone. Integer, Float, Rational and Complex keep their own
# answers.
class N < Numeric
  def initialize(v); @v = v; end
  def <=>(o); @v <=> (o.is_a?(N) ? o.v : o); end
  def <(o) = (self <=> o) < 0
  def >(o) = (self <=> o) > 0
  def <=(o) = (self <=> o) <= 0
  def >=(o) = (self <=> o) >= 0
  def ==(o) = (self <=> o) == 0
  def v; @v; end
  def coerce(o) = [N.new(o), self]
  def *(o); N.new(@v * (o.is_a?(N) ? o.v : o)); end
  def +(o); N.new(@v + (o.is_a?(N) ? o.v : o)); end
  def -(o); N.new(@v - (o.is_a?(N) ? o.v : o)); end
  def /(o); N.new(@v / (o.is_a?(N) ? o.v : o)); end
  def -@; N.new(-@v); end
  def floor = N.new(@v.floor)
  def to_f; @v.to_f; end
  def to_i; @v.to_i; end
  def to_r; Rational(@v); end
  def inspect; "N(#{@v})"; end
end
x = N.new(7)
y = N.new(-7)
p x.abs2, x.real, x.imag, x.imaginary, x.conj, x.conjugate
p x.arg, y.arg, y.angle, y.phase
p x.rect, x.rectangular, y.polar
p x.numerator, x.denominator
p x.fdiv(2), x.quo(2), x.quo(2.0)
p x.div(2), y.div(2), x % 3, y % 3, x.modulo(-3)
p x.divmod(3), y.divmod(3)
p x.remainder(3), y.remainder(3), x.remainder(-3)
begin; x.div(0); rescue ZeroDivisionError => e; p e.message; end
p x.eql?(N.new(7)), x.eql?(7)
p x.dup.equal?(x), x.clone.equal?(x)
# builtins keep their own
vals = [3, -2.5, Rational(3, 4), Complex(1, 2), N.new(4)]
vals.each { |v| p [v.real, v.imag, v.conj, v.abs2, v.rect] }
p [4, 4.5, Rational(9, 2)].map { |v| [v.numerator, v.denominator] }
p [7, -7.5].map { |v| [v.div(2), v % 2, v.remainder(2), v.divmod(2), v.fdiv(2)] }
p 3.eql?(3.0), 3.coerce(2.5), 1.5.arg, -1.arg
p 3.dup, Rational(1, 3).quo(2)
a = []; 1.step(2, 0.5) { |q| a << q }; p a
