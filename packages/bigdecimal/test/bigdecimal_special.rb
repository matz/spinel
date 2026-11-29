# NaN, +Infinity, -Infinity and -0 under CRuby's default exception mode,
# where none of them raises: construction, predicates, sign, arithmetic,
# comparison, rounding and conversion.
require "bigdecimal"

nan = BigDecimal("NaN")
inf = BigDecimal("Infinity")
ninf = BigDecimal("-Infinity")
nz = BigDecimal("-0")
z = BigDecimal(0)
one = BigDecimal(1)

def show
  x = yield
  print x.inspect, "\n"
rescue => e
  print e.class, ": ", e.message, "\n"
end

# construction
p [nan, inf, ninf, nz, BigDecimal("+Infinity"), BigDecimal(" NaN "), BigDecimal(" -Infinity")]
p [BigDecimal("-0.0"), BigDecimal("-0e5"), BigDecimal("-00.000"), BigDecimal("+0")]
p [BigDecimal(Float::INFINITY), BigDecimal(-Float::INFINITY), BigDecimal(Float::NAN), BigDecimal(-0.0), BigDecimal(0.0)]
p [BigDecimal(1.5), BigDecimal(0.1), BigDecimal(2.0), BigDecimal(1e20)]
["nan", "Inf", "-NaN", "+NaN", "Infinity1", "infinity"].each do |s|
  begin
    BigDecimal(s)
    puts "#{s}: accepted"
  rescue ArgumentError => e
    puts "#{s}: #{e.message}"
  end
end
p [BigDecimal::NAN, BigDecimal::INFINITY, BigDecimal::NAN.nan?, BigDecimal::INFINITY.infinite?]

# predicates and sign
vals = [nan, inf, ninf, nz, z, one, -one]
vals.each do |v|
  p [v, v.nan?, v.infinite?, v.finite?, v.zero?, v.negative?, v.positive?, v.sign]
end
p [BigDecimal::SIGN_NaN, BigDecimal::SIGN_POSITIVE_ZERO, BigDecimal::SIGN_NEGATIVE_ZERO,
   BigDecimal::SIGN_POSITIVE_FINITE, BigDecimal::SIGN_NEGATIVE_FINITE,
   BigDecimal::SIGN_POSITIVE_INFINITE, BigDecimal::SIGN_NEGATIVE_INFINITE]
p [nan.nonzero?, inf.nonzero?, nz.nonzero?, z.nonzero?, one.nonzero?]
p [-nan, -inf, -ninf, -nz, -z, nan.abs, ninf.abs, nz.abs, +nz]

# addition and subtraction
p [nan + 1, one + nan, inf + 1, inf + inf, inf - inf, ninf + inf, ninf - inf, inf - ninf, one - inf]
p [nz + z, z + nz, nz + nz, nz - z, z - nz, nz - nz, inf + nz, nz + one]
p [BigDecimal(3) - BigDecimal(3), BigDecimal(-3) + BigDecimal(3), BigDecimal("-0.5") + BigDecimal("0.5")]
p [one + Float::INFINITY, one + Float::NAN, one - Float::INFINITY, 1 + inf, 1 - inf, 2.5 + ninf]

# multiplication
p [inf * 2, inf * -2, ninf * ninf, inf * z, nz * inf, nan * 0, inf * nan]
p [one * nz, BigDecimal(-1) * z, nz * nz, nz * z, z * BigDecimal(-7), one * -0.0, 2 * nz]

# division
p [one / z, one / nz, BigDecimal(-1) / z, BigDecimal(-1) / nz, z / z, z / nz, nz / nz]
p [one / 0, one / 0.0, one / -0.0, BigDecimal(-2) / 0, z / 0]
p [one / inf, one / ninf, BigDecimal(-1) / inf, z / ninf, nz / inf]
p [inf / 3, ninf / 3, inf / -3, inf / inf, inf / ninf, nan / 0, inf / z, inf / nz, 0 / nan]
p [z / BigDecimal(-5), nz / BigDecimal(-5), nz / BigDecimal(5)]

# comparison
p [nan == nan, nan == 1, nan == one, inf == inf, inf == ninf, nz == z, z == nz, one == Float::NAN]
p [nan <=> nan, nan <=> 1, one <=> nan, one <=> Float::NAN, inf <=> inf, inf <=> ninf, ninf <=> inf]
p [inf <=> 10, ninf <=> 10, 10 <=> inf, inf <=> BigDecimal("1e30"), inf <=> Float::INFINITY, nz <=> z]
p [nan < 1, nan <= nan, nan > one, nan >= 1, one < nan, inf > nan]
p [inf > BigDecimal("1e30"), ninf < -1, inf >= inf, ninf <= ninf, nz <= z, nz >= z, nz < z, nz > z]
p [one < 2, one <= 1, one > 0.5, one >= 2, BigDecimal(-1) < z]
show { one < "a" }
show { one < nil }
show { nan > "a" }
show { [one, nan].max }
show { nan.clamp(1, 2) }
show { one.clamp(z, inf) }

# rounding: an Integer result raises for NaN and the infinities; a
# BigDecimal result is the value itself
[nan, inf, ninf].each do |v|
  show { v.round }
  show { v.round(0) }
  show { v.floor }
  show { v.ceil }
  show { v.truncate }
  show { v.to_i }
  p [v.round(2), v.round(1, :half_even), v.floor(1), v.ceil(1), v.truncate(1), v.round(-1, :up)]
end

# rounding to and from -0
p [nz.round, nz.round(1), nz.round(-1), nz.floor, nz.floor(1), nz.ceil(2), nz.truncate(1), nz.round(1, :ceiling), z.round(1)]
p [BigDecimal("-0.3").round(0, :half_up), BigDecimal("-0.3").round, BigDecimal("-0.3").round(0),
   BigDecimal("-0.03").round(1), BigDecimal("-0.3").truncate(0), BigDecimal("-0.3").ceil(0)]
p [BigDecimal("-0.5").round(0, :half_down), BigDecimal("-0.5").round(0, :half_even),
   BigDecimal("-0.4").round(0, :half_up), BigDecimal("-0.04").round(1, :ceiling)]
x = BigDecimal("-1e-20")
y = BigDecimal("1e-20")
p [x.round(2), x.round(2, :ceiling), x.round(2, :floor), x.round(2, :up), y.round(2, :floor),
   x.round(-2, :half_even), x.truncate(3), x.ceil(3), x.floor(3)]
p [BigDecimal("-0.3").floor, BigDecimal("-0.3").ceil, BigDecimal("0.3").ceil, BigDecimal("-0.3").truncate]

# conversion
p [nan.to_f.nan?, inf.to_f, ninf.to_f, nz.to_f, 1.0 / nz.to_f, z.to_f, nz.to_i]
p [nan.to_s, inf.to_s, ninf.to_s, nz.to_s, z.to_s, nz.inspect]
