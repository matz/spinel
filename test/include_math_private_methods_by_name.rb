module Geo
  include Math
end
class Shape
  include Geo
  def sqrt(x) = "own #{x}"
end
class Circle < Shape
end
class Plain
  include Math
end
c = Circle.new
p c.send(:sqrt, 4)
p c.send(:cos, 0)
p Plain.new.send(:log, 8, 2)
p Plain.new.send(:log, 1)
begin; Plain.new.send(:log, 1, 2, 3); rescue ArgumentError => e; p e.message; end
p Plain.new.method(:hypot).call(3, 4)
p Plain.new.respond_to?(:tan)
begin; Plain.new.tan(1); rescue NoMethodError => e; p e.message; end
p Plain.private_method_defined?(:sin)
class IncludesMath2
  include Math
  def wrap(x) = sqrt(x) + cos(0)
end
o = IncludesMath2.new
p o.send(:acos, 0)
p o.send(:atan2, 1.1, 2.2)
p o.send(:hypot, 2, 3.1415)
p o.send(:ldexp, 3.1415, 2)
p o.send(:frexp, 2.1415)
p o.send(:log, 5.21)
p o.send(:log, 8, 2)
p o.send(:sqrt, 2.23)
p o.wrap(4)
p o.respond_to?(:sin)
p o.respond_to?(:sin, true)
begin; o.sin(1); rescue NoMethodError => e; p e.message; end
