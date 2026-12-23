# super(...) into instance_variable_get with differing counts: refused.
# spinel: reject-unsupported: unsupported expression
class K
  def initialize = @a = 5
  def instance_variable_get(...) = super(...)
end
k = K.new
p k.instance_variable_get(:@a)
begin; k.instance_variable_get; rescue ArgumentError => e; p e.class; end
