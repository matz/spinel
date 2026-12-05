# A call-form lambda's `return` hands its value to the lambda's caller;
# initialize is compiled to return nothing, so returning an explicit call
# of it from `lambda { ... }` is refused at this line (docs/limitations.md).
# spinel: reject-unsupported: unsupported value of a call of initialize
class K
  def initialize = 7
  public :initialize
end
k = K.new
f = lambda { return k.initialize }
p f.call
