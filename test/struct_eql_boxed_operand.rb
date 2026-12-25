# eql? between a typed object and a boxed one compares by eql?: a Struct's
# members by theirs, so an Integer member is not eql? to a Float one.
P = Struct.new(:a, :b)
k = [P, 2.5][0]
p P.new(1, 2).eql?(k.new(1.0, 2))
p P.new(1, 2).eql?(k.new(1, 2))
p P.new(1, 2) == k.new(1.0, 2)
p P.new("s", 2).eql?(k.new("s", 2))
class Q
  attr_reader :v
  def initialize(v) = @v = v
  def eql?(o) = o.is_a?(Q) && v.eql?(o.v)
  def hash = v.hash
end
m = [Q, 1][0]
p Q.new(1).eql?(m.new(1)), Q.new(1).eql?(m.new(1.0))
