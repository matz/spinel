# concat on a frozen Array raises before its operand's to_ary runs; an operand of another kind widens the receiver.
class Ot
  def initialize(v) = @v = v
  def to_ary = (puts "conv"; @v)
end
class Rd
  attr_reader :to_ary
  def initialize(v) = @to_ary = v
end
class Ty
  def to_ary = (puts "typed"; [9])
end
a = [0, 1].freeze
[Ot.new([2]), Ot.new(["x"]), Ot.new(3)].each { |o| begin; a.concat(o); rescue => e; p e.class; end }
begin; a.concat(Ot.new([2])); rescue => e; p e.class; end
begin; a.concat(Ot.new(3)); rescue => e; p e.class; end
begin; a.concat(Rd.new(3)); rescue => e; p e.class; end
b = [0, 1]
p b.concat(Ot.new(["x"])), b.concat(Rd.new([:s])), b.concat(Ty.new), b
