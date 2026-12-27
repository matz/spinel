# what `new` and self give in a class_eval block, beside an object of another class
class K
  attr_accessor :v
  def initialize(v = 0) = @v = v
  def strip = :own
  def self.mk(v) = new(v)
end
class L < K
  def strip = :l
end
class O
  def v = :o
end
n = ARGV.size
p [K.class_eval { new(1) }, O.new][n].v
p [K.class_exec(2) { |x| new(x) }, O.new][n].v
p [K.class_eval { self.new(3) }, O.new][n].v
p [K.class_eval { allocate.tap { |o| o.v = 4 } }, O.new][n].v
p [K.class_eval { mk(5) }, O.new][n].v
k = [K, L][n + 1]
p [k.class_eval { new(6) }, " s "].map { |x| x.strip }
p [K.module_eval { [new(7)].first }, O.new][n].v
M = [K.class_eval { @one = new(8) }, O.new]
p M[n].v, [K.instance_variable_get(:@one), O.new][n].v
p [K.class_eval { self }, O][n].new.v
