# frozen_string_literal: true
require_relative 'integer_conversions'
# a subclass of Numeric leaves the to_int of a Rational and a Complex as it is
class Plain < Numeric; end
module Units
  class Meter < Numeric
    def coerce(other) = [other, 1]
  end
  # a class of its own
  class Rational
    def to_int = 5
  end
end
class Whole < Numeric
  def to_i = 9
end
Made = Class.new(Numeric)
MadeWhole = Class.new(Numeric) { def to_i = 8 }
class Numeric
  def to_i = 4
end
[:int, :long, :ll, :ulong, :ull].each do |m|
  p [m, IntConv.public_send(m, 7r/2), IntConv.public_send(m, Complex(3, 0)), IntConv.public_send(m, 2.5)]
  p [m, IntConv.public_send(m, Whole.new), IntConv.public_send(m, MadeWhole.new)]
  begin
    IntConv.public_send(m, Complex(3, 4))
  rescue RangeError => e
    p [m, e.message]
  end
end
p Units::Meter.new.coerce(2), Plain.new.integer?, Made.new.real?
