# integer?, real?, real and imaginary, which BigDecimal has from Numeric
require "bigdecimal"
a = BigDecimal("1.5")
p a.integer?, a.real?, a.real == a, a.imaginary, a.imag, BigDecimal("2").integer?, a.finite?
