# An explicit call of initialize made for its effect runs it; one whose
# initialize answers nil gives that nil.
class K
  attr_accessor :v
  def initialize(a = 1) = @v = a
  public :initialize
end
class N
  attr_accessor :z
  def initialize(z = 0)
    @z = z
    nil
  end
  public :initialize
end
k = K.new
k.initialize(2)
p k.v
k.send(:initialize, 3) rescue p $!
p k.v
[4, 5].each { k.initialize(_1) }
p k.v
p k.tap { _1.initialize(6) }.v
n = N.new
p n.initialize(7), n.z
x = n.send(:initialize, 8)
p x, n.z
# A method that is never called may answer an initialize call's value.
class R
  attr_reader :r
  def initialize(r) = @r = r
  def again(r) = send(:initialize, r)
end
p R.new(9).r
# A boxed receiver calling public initialize for effect runs it; calling a
# private initialize raises NoMethodError rather than being refused.
class PA
  attr_accessor :x
  def initialize = @x = (@x || 0) + 1
  public :initialize
end
class PB
  attr_accessor :x
  def initialize = @x = (@x || 0) + 10
  public :initialize
end
po = ARGV.size < 5 ? PA.new : PB.new
po.initialize
p po.x
class QA
  attr_accessor :x
  def initialize = @x = 1
end
class QB
  attr_accessor :x
  def initialize = @x = 2
end
qo = ARGV.size < 5 ? QA.new : QB.new
p((qo.initialize rescue $!.class))
