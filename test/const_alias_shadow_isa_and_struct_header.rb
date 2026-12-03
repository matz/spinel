# Regression tests for reassigned constant aliases, shadowed builtin is_a?,
# and Struct/Data compact header shadow detection.

# 1. Reassigned constant alias: both branches must match CRuby.
class A; CODE = :from_a; end
class B; CODE = :from_b; end

cond = ARGV.size > 0
K1 = A
K1 = B if cond
p K1::CODE

K2 = A
K2 = B if !cond
p K2::CODE

# 2. Shadowed builtin class name in is_a? (concrete, poly, and reopened builtin).
class String
  def tag_str = "reopened"
end
class Box
  class String
    def tag_box = "boxed"
  end
end

s = "x"
b = Box::String.new
p [s.is_a?(Box::String), b.is_a?(Box::String), s.is_a?(String), b.is_a?(String)]
[s, b, 1].each do |v|
  p [v.is_a?(Box::String), v.is_a?(String)]
end

# 3. Compact class header and ::B lexical nesting shadowing a top-level Struct holder.
Point = Struct.new(:x)
module Wrap
end
class Wrap::Point
  def kind = :wrap_point
end
module Wrap
  class Point::Sub
    def kind = :wrap_point_sub
  end
  module ::OuterShadow
    class Point::Deep
      def kind = :outer_shadow_deep
    end
  end
end
p [Wrap::Point.new.kind, Wrap::Point::Sub.new.kind, Wrap::Point::Deep.new.kind]
