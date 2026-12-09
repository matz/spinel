# The numeric conversions' keywords beside a program's own methods of the
# names involved, with two operands, and off a `**` operand's to_hash
class Conv
  def Integer(x, exception: 1) = [x, exception]
  def Float(x) = 1
  def go(v) = Integer("q", exception: v)
end
off = [false, 1][0]
p Integer("zz", exception: off), Float("zz", exception: off), Conv.new.go(7)

p Complex(1, 2, exception: off), Complex(1, 2, exception: false)
p Rational(1, 2, exception: off), Rational(1, 2, exception: false)
x = ["x", 1][0]
p Rational(x, 2, exception: false), Rational(x, 2, exception: off)
begin
  Rational(1, 0, exception: false)
rescue ZeroDivisionError => e
  puts e.message
end

class Good
  def to_hash = { exception: false }
end
class Bad
  def to_hash = nil
end
p Integer("zz", **Good.new)
# (the class: CRuby's wording of the message differs between versions)
begin
  Integer("5", **Bad.new)
rescue TypeError => e
  p e.class
end
begin
  "a\n".lines(**Bad.new)
rescue TypeError => e
  p e.class
end

# Kernel's error, not the program's raise
def raise(a, b)
  123
end
p raise(1, 2)
five = [5, 1][0]
begin
  p Integer("5", exception: five)
rescue ArgumentError => e
  puts e.message
end
begin
  p Integer("5", a: 1)
rescue ArgumentError => e
  puts e.message
end
