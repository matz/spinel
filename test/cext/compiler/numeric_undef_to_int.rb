# frozen_string_literal: true
require_relative 'integer_conversions'
# without to_int a Complex does not convert; a Rational keeps the one of its class
class Numeric
  undef_method :to_int
end
class Rational
  def to_int = 40
end
class Size < Numeric; end
[:int, :long, :ll, :ulong, :ull].each do |m|
  p [m, IntConv.public_send(m, 7r/2), IntConv.public_send(m, 2.5)]
  IntConv.public_send(m, Complex(3, 0))
rescue TypeError => e
  p [m, e.message]
end
