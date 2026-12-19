# spinel: not-cruby -- a Float is a C float here (SP_USE_FLOAT32, lib/sp_types.h): tools/float32_check.sh builds it
# Single-precision answers, printed with the fewest digits that read back as the same float.
p 0.1 + 0.2, 1.0 / 3, 16777217.0, 2.0 ** 24 + 1
p Float::DIG, Float::MANT_DIG, Float::MAX_EXP, Float::MAX, Float::MIN, Float::EPSILON
p Math::PI, Math::E, Math.sqrt(2.0), Math.sin(1.0), Math.exp(1.0), Math.atan2(1.0, 1.0)
p 1e10, 1.5e-7, 123456.7, 3.0e38 * 10
# rounding to digits is done in float, not on the double of the float
p 0.1.ceil(1), 0.1.floor(1), 2.675.round(2), 1.25.round(1), 1.35.round(1, half: :even)
p 10.remainder(3.5), -7.remainder(2.5), 7.0.fdiv(2), 5.0.divmod(1.5)
# the shortest digits that read back are found past the double's, and the
# scaling of floor and ceil and the bounds of rationalize are not rounded to float
p 10.00001049041748, 2.0 ** -96, 3891935.0.floor(1), 3891935.0.ceil(1)
p 0.75.rationalize(0.24999998509883881), (-(2.0 ** -80)).divmod(2.0 ** -75)
p({ (0..1.5) => 1 }[(0..1.5)], (0..1.5).hash == (0..1.5).hash)
# a step's count, the angles Complex.polar takes exactly, and bsearch's keys
# are the float's own (a double's epsilon, pi or next value is past it)
p (1...3).step(0.5).to_a, (1.0...2.0).step(0.25).to_a, Complex.polar(5, Math::PI / 2), Complex.polar(2.0, Math::PI)
p((...Float::INFINITY).bsearch { |x| x == Float::INFINITY ? 0 : 1 }, (0.0..).bsearch { |x| x >= 2.0 })
# a Rational subsecond is bounded exactly, not as the float it rounds to
p Time.utc(2000, 1, 1, 0, 0, 0, Rational(99999999, 100)).usec
# a Rational's terms past 2**24 are divided in double, then rounded once
p 0.2227056324481964.rationalize, Rational(12636839, 56742339).to_f == 0.2227056324481964
# whole seconds of a large Float subsecond are worked out in double
p Time.at(0, 1.7e12, :millisecond).to_i, Time.at(0, 3.3e13, :usec).to_i
# a real base to a Complex power works in double: re * PI would overflow a float
p ((-1) ** Complex(2.0e38, 0.5)).real.nan?
# NaN and -0.0 as hash keys and in uniq: the key reads the float's bits, not 8 bytes
n = 0.0 / 0.0
h = { n => :nan, -0.0 => :zero, 1.5 => :x }
p h[n], h[0.0], h[1.5], [1.5, 1.5, 2.5, -0.0, 0.0].uniq
# pack converts each element to the directive's width
a = [1.5, 0.1]
p a.pack("D2").unpack("D2"), a.pack("e2").unpack("e2"), [0.1].pack("G").bytesize
p "0.1".to_f, "3.4028235e38".to_f, Float("1e39"), 0.1.to_s, 100.0.to_i, (2.0 ** 24).to_i
# :float_array is still a const double *: a float array is handed over converted
module F64
  ffi_source <<~C
    #include <stddef.h>
    double f64_sum(const double *a, size_t n) { double s = 0; for (size_t i = 0; i < n; i++) s += a[i]; return s; }
  C
  ffi_func :f64_sum, [:float_array, :size_t], :double
end
xs = [0.5, 0.25, 1.5]
p F64.f64_sum(xs, xs.size), F64.f64_sum([0.1, 2.0], 2)
