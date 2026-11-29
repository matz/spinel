# spinel: int64
# Exponents far past the digits: an exponent past the Integer range reads
# as Infinity (zero when negative), as CRuby's does, and an exact quotient
# whose operands' precision counts an exponent's zeros (1e1000000000 / 4)
# does not pad a billion digits to find it.
require "bigdecimal/util"
require "bigdecimal/math"

p [BigDecimal("1e1000000000000000001"), BigDecimal("1e-1000000000000000001"), BigDecimal("1e99999999999999999999"),
   BigDecimal("1e-99999999999999999999"), BigDecimal("-1e99999999999999999999"), BigDecimal("0e99999999999999999999"),
   BigDecimal("1e9223372036854775807"), BigDecimal("0.000001e9223372036854775807"), "1e99999999999999999999x".to_d]
p [BigDecimal("1e1000000000") / 1, BigDecimal("1e1000000000") / 4, BigDecimal("3e1000000000") / BigDecimal("1.5e-3"),
   BigDecimal("1e-1000000000") / 8, BigDecimal("1e1000000000").precision]
p [BigDecimal("1e100000000000000000").power(64).exponent, BigDecimal("2e100000000000000000").power(3).to_s]
# erfc where e ** (x * x) nears the Integer range: a tiny value, then 0.0
p [BigMath.erfc(BigDecimal("3.5e9"), 10), BigMath.erfc(BigDecimal("4.8e9"), 10), BigMath.erf(BigDecimal("4.8e9"), 10)]
