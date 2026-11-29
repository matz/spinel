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
