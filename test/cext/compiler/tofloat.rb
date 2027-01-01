require_relative "tofloat"

class NumericValue < Numeric
  def to_f = 7.5
end
class Pretender
  def to_f = 3.5
end
class Absent < Numeric; end
class ReturnsNil < Numeric
  def to_f = nil
end
class BadNumber < Numeric
  def to_f = "oops"
end

[5, 2.5, 2**80, Rational(1, 4), Complex(3, 0), Complex(3, 1), NumericValue.new, Pretender.new, "5", nil, true, false, :a, Absent.new, ReturnsNil.new, BadNumber.new].each do |v|
  begin
    p FloatCoercion.check(v)
  rescue TypeError, RangeError => e
    p [e.class, e.message]
  end
  begin
    p FloatCoercion.convert(v)
  rescue TypeError, RangeError => e
    p [e.class, e.message]
  end
end
