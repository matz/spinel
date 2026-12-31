require_relative "rbint"
class Index
  def to_int = 7
end
class Text
  def to_str = "0x10"
end
class Count
  def to_int
    raise "no"
  end
  def to_i = 9
end
[5, 2.9, -1e30, "0x1f", " 12 ", "1_000", "18446744073709551616", 18_446_744_073_709_551_616, Rational(7, 2), Index.new, Text.new, Count.new, "", "1__0", nil, [], :a, Float::NAN, Float::INFINITY].each do |v|
  begin
    p RbInt.convert(v)
  rescue ArgumentError, TypeError, FloatDomainError => e
    p e.class, e.message
  end
end
p RbInt.convert(Rational(18_446_744_073_709_551_616, 1))
