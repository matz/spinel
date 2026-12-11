# Kernel#Rational of an object of the program's classes converts through
# its own #to_r, which must answer a Rational, else its #to_int, as CRuby
# does: one argument or two, with exception: false, and held as its base.

class Third
  def initialize(v) = @v = v
  def to_r = Rational(@v, 3)
end

class Fifth < Third
  def to_r = Rational(@v, 5)
end

class OnlyInt
  def to_int = 4
end

class TextInt
  def to_int = "x"
end

class BadR
  def to_r = 5
end

class Plain; end

class Boom
  def to_r = raise(ArgumentError, "no ratio")
end

class Al
  def ratio = Rational(7, 2)
  alias to_r ratio
end

St = Struct.new(:n) do
  def to_r = Rational(n, 4)
end

Dt = Data.define(:n) do
  def to_int = n * 2
end

class Num < Numeric
  def to_r = Rational(9, 7)
end

class RaiseInt
  def to_int = raise(ArgumentError, "boom")
end

class NilR
  def to_r = nil
  def to_int = 5
end

class Loud
  def initialize(n) = @n = n
  def to_r = (puts "to_r #{@n}"; Rational(@n, 1))
end

class BadR2
  def to_r = (puts "to_r ran"; raise TypeError, "bad to_r")
end

class SetsDen
  def to_r = ($den = 4; Rational(1, 1))
end

def try
  p yield
rescue => e
  p [e.class, e.message]
end

# one argument
try { Rational(Third.new(2)) }
try { Rational(Fifth.new(2)) }
try { Rational(OnlyInt.new) }
try { Rational(TextInt.new) }
try { Rational(BadR.new) }
try { Rational(Plain.new) }
try { Rational(Boom.new) }
try { Rational(Al.new) }
try { Rational(St.new(3)) }
try { Rational(Dt.new(n: 5)) }
try { Rational(Num.new) }

# two arguments
try { Rational(Third.new(2), 2) }
try { Rational(2, Third.new(2)) }
try { Rational(Third.new(1), Fifth.new(1)) }
try { Rational(OnlyInt.new, 2) }
try { Rational(2, OnlyInt.new) }
try { Rational(TextInt.new, 2) }
try { Rational(BadR.new, 2) }
try { Rational(Plain.new, 2) }
try { Rational(Third.new(1), 0) }

# exception: false
try { Rational(Third.new(4), exception: false) }
try { Rational(OnlyInt.new, exception: false) }
try { Rational(TextInt.new, exception: false) }
try { Rational(BadR.new, exception: false) }
try { Rational(Plain.new, exception: false) }
try { Rational(Boom.new, exception: false) }

# held as the base class, the subclass's own to_r
[Third.new(3), Fifth.new(3)].each { |t| try { Rational(t) } }
[Third.new(3), Fifth.new(3)].each { |t| try { Rational(t, 3) } }
# @rbs (Integer) -> Third
def pick(i) = i.even? ? Third.new(i) : Fifth.new(i)
p (1..4).map { |i| Rational(pick(i)) }

# a nil among them
m = [Third.new(5), nil]
m.each { |x| try { Rational(x) } }

# a #to_int that raises is no conversion; a #to_r answering nil in the
# two-argument form is none either, and #to_int is then not called
try { Rational(RaiseInt.new) }
try { Rational(RaiseInt.new, 2) }
try { Rational(RaiseInt.new, exception: false) }
try { Rational(NilR.new) }
try { Rational(NilR.new, 2) }
try { Rational(2, NilR.new) }

# the two operands convert left to right
try { Rational(Loud.new(2), Loud.new(3)) }

# a String operand is read before an object's #to_r runs
try { Rational(BadR2.new, "invalid") }
try { Rational("invalid", BadR2.new) }

# both arguments are taken before either converts
$den = 2
try { Rational(SetsDen.new, $den) }
