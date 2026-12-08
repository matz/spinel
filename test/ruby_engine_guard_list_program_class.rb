# A define_method under a name from a literal list in a program class,
# beside Object.include: the guard is folded.
module Encoder
  def tag = "x"
end

Object.include(Encoder)

class Point
  [:x, :y].each { |name| define_method(name) { 1 } }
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

p Point.new.x + Point.new.y
p Time.at(0).utc.year
