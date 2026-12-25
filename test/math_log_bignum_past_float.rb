# Math.log, .log2, .log10 and .log(x, base) of an Integer past a Float's
# range are finite, as CRuby splits it; they answered Infinity.
def r(*a) = p(*a.map { |v| v.round(9) })
b = 2**10001 + 45677544234809571
r Math.log2(b), Math.log2(2**101), Math.log(2**5000), Math.log10(10**400), Math.log(10**400, 10)
x = [b, 1].first
r Math.log2(x), Math.log(x), Math.log10(x), Math.log(x, 2)
r Math.log2(2**1023), Math.log2(2**1024), Math.log(2**1024 - 1), Math.log10(2**70)
p((Math.log(-(2**2000)) rescue [$!.class, $!.message]), (Math.log2(-(2**2000)) rescue $!.class), (Math.log10(-(2**70)) rescue $!.class))
r Math.sqrt(2**2100), Math.sqrt(10**40)
def f(n) = Math.log2(n)
r f(2**3000), f(8), f(0.5)
p (2**3000).bit_length
y = [nil, "a", 3, 2.5, 3r, 2**200, 0, -1]
y.each { |v| p((Math.log(v).round(9) rescue [$!.class, $!.message]), (Math.log2(v).round(9) rescue $!.class), (Math.log10(v).round(9) rescue $!.class), (Math.log(v, 3).round(9) rescue $!.class), (Math.log(9, v).round(9) rescue $!.class)) }
class Num < Numeric; def to_f = 8.0; end
p((Math.log2(Num.new) rescue $!.class))
# a Complex converts by its to_f, beside a Bignum or boxed too
B = 2**2000
def cx = begin; p yield; rescue => e; p [e.class, e.message]; end
cx { Math.log(1i, B) }
cx { Math.log(B, 1i) }
cx { Math.log(1i) }
cx { Math.log(1i, 2) }
cx { Math.log2(1i) }
x = [1i, 2][ARGV.size]
cx { Math.log(x) }
cx { Math.log(x, 2) }
cx { Math.log(2, x) }
cx { Math.log2(x) }
cx { Math.log10(x) }
z = [Complex(8, 0), 2][ARGV.size]
cx { Math.log2(z) }
cx { Math.sqrt(x) }
