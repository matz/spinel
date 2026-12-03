# spinel: int64
# Kernel#Rational with an argument held in a value of more than one type
# (a mixed Array read, a local that may be nil): a Bignum there makes the
# big Rational, as it does held alone.
b = 2**64
c = b
c = nil if ARGV.size > 99
p Rational(c, 4)
p Rational(c)
p Rational(c, c)
p Rational(4, c)
p Rational([2**64, nil][0], 4)
p Rational([2**70, "x"][0], 3)
p Rational([2**64, nil][0], 2.5)
p Rational([2**64, nil][0], Rational(1, 3))
p Rational([2**64, nil][0], "2")
p Rational(2**64, [3, nil][0])
s = [6, nil][0]
p Rational(s, 4)
p Rational(s)
p Rational([1.5, nil][0])
p Rational([Rational(2, 3), nil][0], 2)
p Rational([2**64, nil][0], 4) * 2
begin
  Rational([nil, 1][0], 4)
rescue TypeError => e
  p e.message
end
begin
  Rational(c, [0, nil][0])
rescue ZeroDivisionError => e
  p e.message
end
begin
  Rational([:a, 1][0])
rescue TypeError => e
  p e.message
end
