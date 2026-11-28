# A method whose last value is an explicit call of initialize answers that
# initialize's last value in CRuby; initialize is compiled to return
# nothing, so the call is refused at this line (docs/limitations.md).
# spinel: reject-unsupported: unsupported value of a call of initialize
class K
  attr_accessor :v
  def initialize(a = 1) = @v = a
  public :initialize
end
def reset(k) = k.initialize(3)
k = K.new
reset(k)
p k.v
