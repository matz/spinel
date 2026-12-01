# Numeric, in Ruby: the methods CRuby's Numeric defines over the operators
# a subclass gives (<=>, <, >, ==, -@, to_i, to_f), for a program's own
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
end
