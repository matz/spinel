# A value-used explicit call of initialize on a boxed receiver whose
# targets compile to void constructor bodies is refused at this line
# (docs/limitations.md).
# spinel: reject-unsupported: unsupported value of a call of initialize
class A
  attr_accessor :x
  def initialize = @x = "a"
  public :initialize
end
class B
  attr_accessor :x
  def initialize = @x = "b"
  public :initialize
end
o = ARGV.size < 5 ? A.new : B.new
p o.initialize
