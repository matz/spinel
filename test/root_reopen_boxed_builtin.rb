# spinel: int64
# A method on Rational (or Regexp, Proc, Date, DateTime, Complex) or on
# Object leaves the builtin's method of the name to the builtin classes
# that have one, on a receiver whose class only the run time knows.
p (9r/2).to_int
class Rational
  def to_int = 42
  def round(n = 0) = "r#{n}"
  def abs = "abs"
  def to_s = "R"
  def inspect = "I"
end

class Complex
  def abs = "cabs"
end

class Object
  def size = "o"
  def to_h = "h"
  def succ = "s"
  def to_i = "i"
  def ceil(n) = "c#{n}"
end

class Plain
  def initialize = @a = 1
  def to_s = "K"
end

class Sized
  def size = 5
end

p (9r/2).to_int
[7r/2, Complex(3, 0), 2.5, 9].each { |x| p x.to_int }
[7r/2, 2.567, 9].each { |x| p x.round, x.round(1) }
[-7r/2, Complex(3, 4), -2.5, -9].each { |x| p x.abs }
[1r, 2, 2.5, "a", nil, :b, [1], Plain.new, 1..2].each { |x| puts x.to_s }
[1r, 2, 2.5, "a", nil, :b, [1], 1..2, {a: 1}].each { |x| puts x.inspect }

[[1], 9, "abc", {a: 1}, 2.5, nil, :ab, Plain.new, Sized.new, 1..3].each { |x| p x.size }
[[[1, 2]], {a: 1}, 9, nil, "x"].each { |x| p x.to_h }
[1, "a", nil, 2.5, :a].each { |x| p x.succ }
[2.7, "12", nil, :a, [1]].each { |x| p x.to_i }
[2.5, 9].each { |x| p x.ceil }
begin
  ["a", 1][0].ceil
rescue ArgumentError => e
  puts e.message
end

# a value of no class with the name still has no method
["a", nil].each do |x|
  p x.to_int
rescue NoMethodError => e
  p e.class
end
