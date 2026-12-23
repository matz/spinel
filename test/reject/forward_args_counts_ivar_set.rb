# super(...) into instance_variable_set with differing counts: refused.
# spinel: reject-unsupported: unsupported expression
class K
  def instance_variable_set(...) = super(...)
end
k = K.new
p k.instance_variable_set(:@a, 1)
begin; k.instance_variable_set(:@a); rescue ArgumentError => e; p e.class; end
