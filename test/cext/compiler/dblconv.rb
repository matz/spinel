require_relative "dblconv"
class RealValue
  def to_f = 2.25
end
class BadValue
  def to_f = 4
end
big = 18_446_744_073_709_551_616
p DblConv.from_big(big), DblConv.from_big(-big)
p DblConv.extract(1.5), DblConv.extract(1e300)
[5, 2.5, "1e3", " 1.5 ", "0x1p3", Rational(1, 4), big, RealValue.new, BadValue.new, nil, "abc"].each do |v|
  begin
    p DblConv.convert(v)
  rescue TypeError, ArgumentError => e
    p e.message
  end
end
