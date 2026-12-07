# A `def ==` in the block of ::Struct.new is the new class's method, so a
# RUBY_ENGINE guard is folded beside Object.include
module Encoder
  def to_json(options = nil)
    "x"
  end
end

Object.include(Encoder)

Point = ::Struct.new(:x) do
  def ==(other) = other.is_a?(Point)
end

class Time
  class << self
    if RUBY_ENGINE == "ruby"
      def at_with_coercion(*args)
        at_without_coercion(*args)
      end
      alias_method :at_without_coercion, :at
      alias_method :at, :at_with_coercion
    end
  end
end

p Time.at(0).utc.year
p Point.new(1) == Point.new(2), 1.to_json
