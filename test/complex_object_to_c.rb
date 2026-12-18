# Kernel#Complex converts a lone object operand through its #to_c, which
# must answer a Complex; an object as one of two operands is not a real.

class ToC;   def to_c = Complex(1, 2); end
class GivesInt; def to_c = 5; end
class GivesNil; def to_c = nil; end
class NoToC; end
class Aliased; def value = Complex(5, 6); alias_method :to_c, :value; end

def t
  yield.inspect
rescue => e
  "#{e.class}: #{e.message}"
end

puts t { Complex(ToC.new) }
puts t { Complex(GivesInt.new) }
puts t { Complex(GivesNil.new) }
puts t { Complex(NoToC.new) }
puts t { Complex(Aliased.new) }
puts t { Complex(ToC.new, 1) }
puts t { Complex(1, ToC.new) }
puts t { Complex(NoToC.new, exception: false) }
puts t { Complex(GivesInt.new, exception: false) }

boxed = [ToC.new, GivesInt.new, NoToC.new, 1]
puts t { Complex(boxed[0]) }
puts t { Complex(boxed[1]) }
puts t { Complex(boxed[2]) }
puts t { Complex(boxed[0], 1) }
puts t { Complex(boxed[0]) * 2 }

class Raises; def to_c = raise(ArgumentError, "no"); end
class SubToC < ToC; end
class Opt; def to_c(im = 3) = Complex(0, im); end
puts t { Complex(ToC.new, exception: false) }
puts t { Complex(Raises.new, exception: false) }
puts t { Complex(Raises.new) }
puts t { Complex(SubToC.new) }
puts t { Complex(Opt.new) }
x = Complex(NoToC.new, exception: false)
p x

# a class with both: Rational takes its #to_r (row 8), Complex its #to_c (row 9)
class Both
  def to_r = Rational(3, 4)
  def to_c = Complex(1, 2)
end
p Rational(Both.new), Complex(Both.new)

# a String subclass is read as its text, whatever form its #to_c takes
class RestText < String
  def to_c(*a) = Complex(9, 9)
end
class ArgText < String
  def to_c(x) = Complex(9, 9)
end
class ReaderText < String
  attr_reader :to_c
end
class MissingText < String
  def method_missing(n, *a) = n == :to_c ? Complex(9, 9) : super
  def respond_to_missing?(n, p = false) = n == :to_c || super
end
p Complex(RestText.new("1+2i"))
p Complex(ArgText.new("3"))
p Complex(ReaderText.new("4i"))
p Complex(MissingText.new("5"))

# an Array or Hash subclass's #to_c, typed or boxed
class ToCSeq < Array
  def to_c = Complex(1, 2)
end
class ToCTable < Hash
  def to_c = Complex(3, 4)
end
p Complex(ToCSeq.new)
p Complex(ToCTable.new)
held = [ToCSeq.new, ToCTable.new]
p Complex(held[1])
p Complex(ToCSeq.new, exception: false)
