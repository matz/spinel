# inspect and hash do not call to_s, so a program that changes the default
# format of to_s (Active Support does) keeps the 0.xxxen form in both.
require "bigdecimal"

module PlainFormat
  def to_s(format = "F") = super(format)
end
BigDecimal.prepend(PlainFormat)

a = BigDecimal("1.25")
puts a.to_s, "#{a}", a.to_s("E"), a.inspect
p a, [a, -a], { a: a }
p BigDecimal("0"), BigDecimal("-0"), BigDecimal("NaN"), BigDecimal("-Infinity"), BigDecimal("1e-20")
p({ a => 1 }[BigDecimal("1.250")])
