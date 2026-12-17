# spinel: int64
# Math.ldexp converts its exponent as CRuby's NUM2INT does: a value past a C
# int raises RangeError, whether the exponent is typed an Integer, a boxed
# value or a Bignum. A cast wrapped it: an exponent of 2**32 became 0, so
# Math.ldexp(1.0, 2**32) was 1.0.
[2**31, -(2**31) - 1, 2**32].each do |n|
  begin
    p Math.ldexp(1.0, n)
  rescue RangeError => e
    puts e.message
  end
end
f = [1.0, 2**31]
p((Math.ldexp(f[0], f[1]) rescue $!.message))
z = 2**70
p((Math.ldexp(1.0, z - z + 2**40) rescue $!.message))
p((Math.ldexp(1.0, z) rescue $!.message))
p Math.ldexp(1.0, 2**31 - 1), Math.ldexp(1.0, -(2**31))
