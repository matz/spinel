# Numeric, in Ruby: the methods CRuby's Numeric defines over the operators
# a subclass gives (<=>, <, >, ==, +, -, *, /, -@, to_i, to_f, to_r,
# floor), for a program's own
# subclass of Numeric. Integer and Float answer each of these names with
# their own, so the file loads only when the program subclasses Numeric
# (spinel_parse.c's entry walk).
class Numeric
  def integer? = false
  def real? = true
  def finite? = true
  def infinite? = nil
  def zero? = self == 0
  def nonzero? = zero? ? nil : self
  def positive? = self > 0
  def negative? = self < 0
  def abs = self < 0 ? -self : self
  def magnitude = abs
  def to_int = to_i
  def floor(ndigits = 0) = to_f.floor(ndigits)
  def ceil(ndigits = 0) = to_f.ceil(ndigits)
  def round(ndigits = 0) = to_f.round(ndigits)
  def truncate(ndigits = 0) = to_f.truncate(ndigits)
  def +@ = self

  # the real line's place in the complex plane, as CRuby's Numeric
  def real = self
  def imag = 0
  def imaginary = 0
  def conj = self
  def conjugate = self
  def abs2 = self * self
  def arg = negative? ? Math::PI : 0
  def angle = arg
  def phase = arg
  def rect = [self, 0]
  def rectangular = [self, 0]
  def polar = [abs, arg]
  def numerator = to_r.numerator
  def denominator = to_r.denominator

  # division over / and floor: div floors the quotient, modulo is what it
  # leaves, remainder takes the dividend's sign
  def fdiv(other) = to_f / other
  def quo(other) = other.is_a?(Float) ? fdiv(other) : to_r / other
  def div(other)
    raise ZeroDivisionError, "divided by 0" if other == 0
    (self / other).floor
  end
  def modulo(other) = self - other * div(other)
  def %(other) = modulo(other)
  def divmod(other) = [div(other), modulo(other)]
  def remainder(other)
    z = modulo(other)
    return z if z == 0
    (self < 0 && other > 0) || (self > 0 && other < 0) ? z - other : z
  end

  def eql?(other) = self.class == other.class && self == other
  # a Numeric is a value: a copy is itself
  def dup = self
  def clone(freeze: true) = self
end
