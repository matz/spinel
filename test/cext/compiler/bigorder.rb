require_relative "bigorder"

big = 1180591620717411303424
[big, big + 1, -big, 1, 1.5, big.to_f, Float::NAN, Float::INFINITY, "x"].each do |other|
  p BigOrder.compare(big, other)
end
p BigOrder.compare(big + 1, big.to_f)
p BigOrder.compare(-big, 1)
p BigOrder.compare(4611686018427387904, 1)

class Coerced
  def coerce(n) = [1, 2]
end

class Invalid
  def coerce(n) = [1]
end

class Private
  private
  def coerce(n) = [1, 2]
end

class Number < Numeric
  def to_f = 0.0
  def coerce(n) = [1, 2]
end

class Plain < Numeric
  def to_f = 0.0
end

class Ghost
  def method_missing(name, *args) = name == :coerce ? [1, 2] : super
  def respond_to_missing?(name, all = false) = name == :coerce || super
end

class Denies
  def coerce(n) = [1, 2]
  def respond_to?(name, all = false) = name == :coerce ? false : super
end

class OneArgument
  def coerce(n) = [1, 2]
  def respond_to?(name) = false
end

class NoneMissing
  def respond_to_missing?(name, all = false) = false
  def method_missing(name, *args) = name == :coerce ? [1, 2] : super
end

class BareDenies < BasicObject
  def coerce(n) = [1, 2]
  def respond_to?(name, all = false) = false
end

class BareMissing < BasicObject
  def method_missing(name, *args) = name == :coerce ? [1, 2] : super
end

[Coerced, Private, Number, Plain, Ghost, Object, Denies, OneArgument, NoneMissing, BareDenies, BareMissing].each do |klass|
  p BigOrder.compare(big, klass.new)
end
begin
  BigOrder.compare(big, Invalid.new)
rescue TypeError => e
  p e.message
end
# no order against an imaginary part, and no to_f for a denied coerce
p BigOrder.compare(big, Complex(1, 2)), BigOrder.compare(-big, Complex(1, 2))
p BigOrder.compare(big, Complex(1, 0))

class DeniedNumber < Numeric
  def to_f = 0.0
  def coerce(n) = [1, 2]
  def respond_to?(name, all = false) = name == :coerce ? false : super
end

class RaisingMissing
  def coerce(n) = [1, 2]
  def respond_to_missing?(name, all = false) = raise("asked")
end

p BigOrder.compare(big, DeniedNumber.new)
p BigOrder.compare(big, RaisingMissing.new)

# a Numeric without a coerce of its own is read by its to_f, whatever its
# respond_to? passes on to super
class SuperRespond < Numeric
  def to_f = 0.0
  def respond_to?(name, all = false) = super
end

class SuperOr < Numeric
  def to_f = 0.0
  def respond_to?(name, all = false) = name == :foo || super
end

class SuperMissing < Numeric
  def to_f = 0.0
  def respond_to_missing?(name, all = false) = super
end

class FalseMissing < Numeric
  def to_f = 0.0
  def respond_to_missing?(name, all = false) = false
end

[SuperRespond, SuperOr, SuperMissing, FalseMissing].each do |klass|
  p BigOrder.compare(big, klass.new), BigOrder.compare(-big, klass.new)
end

class OneArgumentYes
  def coerce(n) = [1, 2]
  def respond_to?(name) = true
  def respond_to_missing?(name, all = false) = super
end
p BigOrder.compare(big, OneArgumentYes.new)
