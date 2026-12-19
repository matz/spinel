class K
  attr_accessor :n
  def initialize(n); @n = n; end
  def hash; @n; end
  def eql?(other); equal?(other); end
end
k = K.new(1)
h = {k => 1}
k.n = 2
h[k] = 2
h.update({k => 3}) { |key, old, val| h.delete(k); 9 }
p h.values
