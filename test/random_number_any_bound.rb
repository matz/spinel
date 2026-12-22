# random_number of a bound that is no positive Integer literal, on a Random,
# on the Random class and on a boxed receiver: a Float in [0, 1) for nil, a
# bound of zero or below and an empty Range, which rand refuses; a draw as
# rand's for the rest, and ArgumentError for what is no number.
def t
  r = yield
  return r.class.to_s unless r.is_a?(Float)
  r >= 0.0 && r < 1.0 ? "unit Float" : "Float"
rescue SystemCallError, StandardError => e
  "#{e.class}: #{e.message}"
end
class C; def to_int = 4; end
class Dice; def random_number(n) = "own #{n}"; end

g = Random.new(3)
[nil, 0, -3, 5, 1, 0.0, -1.5, Float::NAN, Float::INFINITY, -Float::INFINITY,
 1..3, 3..1, 1...1, 2..2, 2.0..3.0, 2.0..1.0, 1.0...1.0, 1.., 1.0..,
 "x", :a, [1], true, false, C.new, 2**70, -(2**70), 3r/2, -1r, Rational(2**100, 1), Rational(-(2**100), 3),
 Complex(3, 0), Complex(1e30, 0), Complex(-1e30, 0), Complex(3, 1), "a".."b", 2..2.5].each do |a|
  shown = a.is_a?(C) ? "C" : a.inspect
  puts "#{shown}: #{t { g.random_number(a) }}, #{t { Random.random_number(a) }}"
end

# typed arguments
n = 6
z = n - 6
p t { g.random_number(n) }, t { g.random_number(z) }, t { g.random_number(0) }, t { g.random_number(nil) }
p t { Random.random_number(n) }, t { Random.random_number(z) }, t { Random.random_number(-2) }
p t { g.random_number(2.0..3.0) }, t { Random.random_number(1..3) }, t { Random.random_number("x") }
p t { g.random_number(C.new) }, t { g.random_number(2**70) }
p Random.new(5).random_number(n) == Random.new(5).rand(n)
p 200.times.all? { g.random_number(n).between?(0, 5) }
p 200.times.all? { Random.random_number(2..4).between?(2, 4) }

# a boxed receiver, a method of the program's beside it
[Random.new(1), Random, Dice.new].each do |r|
  x = r.random_number(n)
  p x.is_a?(String) ? x : x.class
  p t { r.random_number(z) }
end
