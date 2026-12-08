# A Struct.new constant reopened with a def of == and prepended is a
# class of the program: the guard is folded beside Object.include.
module Encoder; def tag = "x"; end
Object.include(Encoder)
Point = Struct.new(:x)
class Point
  def ==(other) = other.is_a?(Point)
end
module Mark; def mark = "m"; end
Point.prepend(Mark)
class Time
  class << self
    if RUBY_ENGINE == "ruby"
      def at_with_coercion(*args) = at_without_coercion(*args)
      alias_method :at_without_coercion, :at
      alias_method :at, :at_with_coercion
    end
  end
end
p Time.at(0).utc.year, Point.new(1) == Point.new(2), Point.new(1).mark
