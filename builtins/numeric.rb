# Numeric, in Ruby: the methods CRuby's Numeric defines over the operators
# a subclass gives (<=>, <, >, ==, +, -, *, /, coerce, to_i, to_f, to_r,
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
  def arg = self < 0 ? Math::PI : 0
  alias angle arg
  alias phase arg
  def rect = [self, 0]
  def rectangular = [self, 0]
  def polar = [abs, arg]
  def numerator = to_r.numerator
  def denominator = to_r.denominator

  # division over / and floor, as CRuby's numeric.c: div floors the
  # quotient, modulo (and %, the same method) is what it leaves, divmod
  # takes both without going through div and modulo, remainder goes
  # through % and takes the dividend's sign
  def fdiv(other) = to_f / other
  def quo(other) = other.is_a?(Float) ? fdiv(other) : to_r / other
  # (a Float has no div of its own and runs this one: it calls nothing but
  # what a Float answers)
  def div(other)
    raise ZeroDivisionError, "divided by 0" if other == 0
    (self / other).floor
  end
  def modulo(other) = __num_modulo(other)
  alias % modulo
  def divmod(other) = [__num_div(other), __num_modulo(other)]
  def remainder(other)
    unless other.is_a?(Numeric)
      x, y = other.coerce(self)
      return x.remainder(y)
    end
    z = self % other
    if z != 0 && ((self < 0 && other > 0) || (self > 0 && other < 0))
      return self if other.is_a?(Float) && other.infinite?
      return z - other
    end
    z
  end
  def __num_div(other)
    raise ZeroDivisionError, "divided by 0" if other == 0
    (self / other).floor
  end
  def __num_modulo(other) = self - other * div(other)

  # a value of the same class is left as it is, and any other pair becomes
  # two Floats, self converted first
  def coerce(other)
    return [other, self] if other.class == self.class
    x = Float(self)
    [Float(other), x]
  end
  def -@
    pair = coerce(0)
    raise TypeError, "coerce must return [x, y]" unless pair.is_a?(Array) && pair.size == 2
    pair[0] - pair[1]
  end

  def eql?(other) = self.class == other.class && self == other
  # a Numeric is a value: a copy is itself
  def dup = self
  def clone(freeze: true)
    raise ArgumentError, "unexpected value for freeze: #{freeze.class}" unless freeze.nil? || freeze == true || freeze == false
    raise ArgumentError, "can't unfreeze #{self.class}" if freeze == false
    self
  end
end
