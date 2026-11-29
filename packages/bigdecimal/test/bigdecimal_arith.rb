# Division to CRuby's precision, the precision-taking add / sub / mult /
# div / quo, and the integer-division family: div(v), %, modulo,
# remainder, divmod, with their signs and special values.
require "bigdecimal"

def show
  x = yield
  print x.inspect, "\n"
rescue => e
  print e.class, ": ", e.message, "\n"
end

# / carries the larger operand's precision plus 16 digits, at least 32
p [BigDecimal(1) / 3, BigDecimal(2) / 3, BigDecimal(1) / 7, BigDecimal("1.5") / 7]
p [BigDecimal("123456789") / 7, BigDecimal(1) / BigDecimal("3.000000000000000000000000001")]
p [BigDecimal("12345678901234567890.12345") / 3, BigDecimal(10) / 4, BigDecimal(-1) / 3, BigDecimal(1) / -6]
p [BigDecimal("0.0001") / 3, BigDecimal("1e20") / 3, BigDecimal(22) / 7 * 7, BigDecimal(1) / 0.1]

# n significant digits, half up; 0 is the plain operation
a = BigDecimal("1234.5678")
b = BigDecimal("3")
p [a.add(b, 3), a.add(b, 0), a.sub(b, 2), a.mult(b, 4), a.add(1, 10), a.mult(BigDecimal("0.1"), 1), a.add(0.5, 2)]
p [BigDecimal("0.125").mult(1, 2), BigDecimal("-0.125").add(0, 2), BigDecimal("0.135").sub(0, 2),
   BigDecimal("99.95").add(0, 3), BigDecimal("99.95").add(0, 2), BigDecimal(1).add(1, 2.7)]
p [BigDecimal(1).div(3, 5), BigDecimal(2).div(3, 5), BigDecimal(1).div(3, 0), BigDecimal(-2).div(3, 1),
   BigDecimal(1).div(3, 25), BigDecimal(1).div(3, 2.9)]
p [BigDecimal(1).quo(3), BigDecimal(1).quo(3, 5), BigDecimal(2).quo(BigDecimal("0.3"), 4)]
p [BigDecimal(1).add(BigDecimal("NaN"), 2), BigDecimal("Infinity").sub(BigDecimal("Infinity"), 3),
   BigDecimal("-0").mult(5, 2), BigDecimal("Infinity").mult(2, 1), BigDecimal(2).div(BigDecimal("-0"), 3),
   BigDecimal(1).div(0, 5), BigDecimal(0).div(0, 5)]
show { a.add(b, -1) }
show { a.div(b, -2) }
show { BigDecimal(1).quo(3, -1) }
show { BigDecimal(1).add(1, nil) }
show { BigDecimal(1).mult(3, "2") }

# div(v): the floored quotient, an Integer
p [a.div(b), a.div(b).class, BigDecimal("-7").div(2), BigDecimal("7").div(-2), BigDecimal("7.5").div(BigDecimal("0.5")),
   BigDecimal(1).div(3, nil), BigDecimal(1).div(BigDecimal("Infinity")), BigDecimal(-1).div(BigDecimal("Infinity"))]
show { a.div(0) }
show { BigDecimal("NaN").div(1) }
show { BigDecimal("Infinity").div(1) }

# % and modulo floor, remainder truncates
p [BigDecimal(7) % 3, BigDecimal(-7) % 3, BigDecimal(7) % -3, BigDecimal(-7) % -3, BigDecimal("7.5") % 2,
   BigDecimal(7).modulo(BigDecimal("-2.5"))]
p [BigDecimal(7).remainder(3), BigDecimal(-7).remainder(3), BigDecimal(7).remainder(-3), BigDecimal("7.5").remainder(2)]
p [BigDecimal(-6) % 3, BigDecimal(-6).remainder(3), BigDecimal(6) % -3, BigDecimal("-0") % 3,
   BigDecimal("-0").remainder(3), BigDecimal("0.5") % 1, BigDecimal("-0.5") % 1, BigDecimal("-0.5").remainder(1)]
p [BigDecimal("1e30") % 7, BigDecimal("1e-30") % 7, BigDecimal(7) % BigDecimal("1e-5"),
   BigDecimal("123.456") % BigDecimal("0.07"), BigDecimal(10) % 2.5, BigDecimal(10) % 3]
p [BigDecimal("NaN") % 1, BigDecimal("Infinity") % 1, BigDecimal(1) % BigDecimal("Infinity"),
   BigDecimal(-1) % BigDecimal("Infinity"), BigDecimal("Infinity").remainder(1),
   BigDecimal(1).remainder(BigDecimal("Infinity")), BigDecimal(-1).remainder(BigDecimal("Infinity"))]
show { BigDecimal(7) % 0 }
show { BigDecimal(7).remainder(BigDecimal("-0")) }

# divmod: [Integer, BigDecimal]
p [BigDecimal(7).divmod(3), BigDecimal(-7).divmod(3), BigDecimal("7.5").divmod(BigDecimal("-2")),
   BigDecimal(7).divmod(3).map(&:class), BigDecimal(1).divmod(BigDecimal("Infinity")),
   BigDecimal(-1).divmod(BigDecimal("Infinity")), BigDecimal("-0.5").divmod(1),
   BigDecimal("-123.456").divmod(BigDecimal("0.07"))]
q, m = BigDecimal("42").divmod(BigDecimal("9"))
p [q, m, q * BigDecimal("9") + m == BigDecimal("42")]
show { BigDecimal(7).divmod(0) }
show { BigDecimal("NaN").divmod(1) }
show { BigDecimal("Infinity").divmod(1) }
