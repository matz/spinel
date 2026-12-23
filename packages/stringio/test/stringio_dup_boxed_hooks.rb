require "stringio"
# a boxed copy of a subclass whose hook a typed copy would refuse is made as any boxed object's
class X1 < StringIO; def initialize_copy(o); @n = 1; super; end; end
class V < StringIO; def initialize_clone(o); @n = 1; super; end; end
class Lines < StringIO; def initialize_copy(o); @lines = o.read.lines.dup; super; end; end
class Star < StringIO; def initialize_copy(*) = super; end
a = [X1.new(+"ab"), V.new(+"cd"), 1]
p a[0].dup.class, a[0].clone.class, a[1].dup.class, a[1].clone.class, a[2].dup
p({out: Lines.new(+"l\n")}.transform_values(&:dup).keys)
p [Star.new(+"s"), 1].map(&:dup).size
