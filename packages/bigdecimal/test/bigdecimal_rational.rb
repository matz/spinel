# A Rational operand is divided out to the receiver's width (9-digit
# words, at least 32 digits) as CRuby's coercion does; dup and clone answer
# the value itself; modulo, eql? and to_int are aliases; VERSION and BASE.
require "bigdecimal/util"

a = BigDecimal("166.666666666")
b = Rational(500, 3)
c = a - b
p [c, c.round(15), c.class, (a + b).class, (a * b).class, (a / b).class, (a % b).class]
p [BigDecimal(3) + Rational(500, 2), BigDecimal(3) - Rational(1, 3), BigDecimal(3) * Rational(1, 3), BigDecimal(1) / Rational(1, 3)]
p [BigDecimal("1.000000000000000000000000000001") + Rational(1, 3), BigDecimal("0.5") <=> Rational(1, 2), BigDecimal("0.5") == Rational(1, 2),
   BigDecimal(1) < Rational(4, 3), BigDecimal(2).add(Rational(1, 3), 5), BigDecimal(2).mult(Rational(2, 3), 40), BigDecimal(7) % Rational(5, 2)]
p [BigDecimal(2).div(Rational(2, 3)), BigDecimal(2).divmod(Rational(2, 3)), BigDecimal(2).remainder(Rational(3, 4)), BigDecimal(2).quo(Rational(1, 7), 10)]
x = BigDecimal("1.5")
p [x.dup.equal?(x), x.clone.equal?(x), x.modulo(1), x.eql?(BigDecimal("1.50")), x.to_int, BigDecimal::VERSION, BigDecimal::BASE]
