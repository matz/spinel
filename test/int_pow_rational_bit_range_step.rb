# spinel: int64
# Integer ** Rational answers what the Rational makes it: a Rational for
# a whole exponent, a Float otherwise. The typed power read the Rational
# as an Integer, so 9 ** (1/2r) was 9 ** 0, 1.
def t; yield; rescue => e; "#{e.class}: #{e.message}"; end
p 9 ** Rational(1, 2)
p 9.pow(Rational(1, 2))
p 4 ** Rational(2, 1)
p 4.pow(Rational(2, 1))
p 2 ** Rational(-1, 1)
p 2 ** Rational(-1, 2)
r = Rational(3, 2)
p 9 ** r, 9.pow(r), (9 ** r).class
p [8, 27].map { |b| b ** Rational(1, 3) }
# Integer#[] reads a Range's bounds by to_int, so an infinite Float bound
# is a FloatDomainError, where an Array's reader would raise RangeError.
p t { 0x0001[3..Float::INFINITY] }
p t { 0x0001[-Float::INFINITY..3] }
p t { 0x0001[3..Float::NAN] }
p 0b1010[1.0..2]
p 0b1010[0..1.0]
p [1, 2, 3].then { |a| t { a[3..Float::INFINITY] } }
# A beginless numeric Range's step with a block raises the iteration's
# message; without one its sequence raises when walked from its nil begin.
p t { (..10).step(1) { |x| p x } }
p t { (..10.0).step(1) { |x| p x } }
p t { (..10).step(Rational(1, 2)) { |x| p x } }
p t { (..10).step(0) { |x| p x } }
p t { (..10).step(1).to_a }
p t { (..10).step(Rational(1, 2)).to_a }
p t { (..10).step(2).first }
# The step is an operand of the call: it runs before either raise. A Float
# walk converts the nil begin first, so its TypeError reads otherwise.
$log = []
def one = ($log << 1; 1)
def half = ($log << 0.5; 0.5)
def third = ($log << 1/3r; 1/3r)
p t { (..10).step(one).to_a }, t { (..10).step(half).to_a }, t { (..10.0).step(one).to_a }
p t { (..10).step(third).to_a }, t { (..10).step(third) { } }, t { (..10).step(one) { } }, $log
# A begin at the word's bottom is a begin, not a missing one.
low = (-9223372036854775807 - 1)..-9223372036854775806
p t { low.step(0) { } }
seen = []
low.step(1) { |x| seen << x }
p seen
