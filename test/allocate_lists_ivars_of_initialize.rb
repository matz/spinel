class K
  def initialize(a); @a = a; end
end
k = K.new(1)
class K
  def initialize(a, b); @a = a; @b = b; end
end
p K.new(1, 2).instance_variables
p k.instance_variables
p K.allocate.instance_variables
