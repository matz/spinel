# spinel: int64
# frozen_string_literal: true
require_relative 'integer_conversions'
# a Rational whose class the program gives a to_int converts by it, asked once
class Rational
  def to_int
    $asked += 1
    $answer
  end
end
class Size
  def to_int = 6
end
all = [:int, :long, :ll, :ulong, :ull]
[42, -1, 2**63, 2**64 - 1, 2**70, -(2**70), 3.5, "x", nil].each do |answer|
  $answer = answer
  (answer.is_a?(Integer) && answer >= 2**63 || answer == -(2**70) ? all - [:ll] : all).each do |m|
    $asked = 0
    p [m, answer, IntConv.public_send(m, 7r/2), $asked]
  rescue RangeError, TypeError => e
    p [m, answer, e.class, e.message, $asked]
  end
end
# the other classes keep theirs
all.each { |m| p [m, IntConv.public_send(m, Complex(3, 0)), IntConv.public_send(m, 2.5), IntConv.public_send(m, Size.new)] }
