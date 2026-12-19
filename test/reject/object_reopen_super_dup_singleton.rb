# spinel: reject-unsupported: super in a reopened dup is not supported when an object of the program has singleton methods
class Object
  def dup = super
end
class K; end
k = K.new
def k.only = 9
p k.dup.respond_to?(:only)
