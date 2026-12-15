# Multiple assignment into a String attr_accessor from a boxed value.
class Labeled
  attr_accessor :label
  def initialize
    @label = +"start"
  end
end

def assign_attr_masgn(obj, xs)
  obj.label, n = xs[0], 7
  [obj.label, n]
end

lbl = Labeled.new
p assign_attr_masgn(lbl, [+"updated", 99])
