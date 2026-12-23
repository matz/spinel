# spinel: int64
# frozen_string_literal: true
require_relative 'integer_conversions'
def convert(kinds, values)
  values.each do |v|
    kinds.each do |m|
      p [m, v, IntConv.public_send(m, v)]
    rescue RangeError, TypeError => e
      p [m, v, e.class, e.message]
    end
  end
end
all = [:int, :long, :ll, :ulong, :ull]
# a Rational and a Complex convert by their to_int
convert(all, [7r/2, -7r/2, Rational(2**70, 2**69 + 1), Rational(-(2**70), 2**69 + 1)])
convert(all, [Complex(3, 0), Complex(-3.7, 0), Complex(7r/2, 0), Complex(3, 4), Complex(3, 0.0)])
convert([:long, :ll, :ulong, :ull], [Rational(-(2**63)), Complex(-(2.0**63), 0)])
convert([:long, :ulong, :ull], [Rational(2**63), Rational(2**65, 3), Rational(2**64), Rational(-(2**64)), Complex(1e19, 0)])
# the ends of the range, and the type each message names
convert([:long, :ll, :ulong, :ull], [-(2.0**63), (-(2.0**63)).prev_float, 2.0**63, 2.0**64, 1e30, Float::NAN, Float::INFINITY, -Float::INFINITY])
convert([:ulong, :ull], [2**64 - 1, 2**64, -(2**63), -(2**63) - 1, -(2**64), -(2**64) - 1])
convert(all, [nil, true, false, "x", :x])
