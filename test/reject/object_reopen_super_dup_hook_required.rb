# spinel: reject-unsupported: super in a reopened dup is not supported when a class's copy hook takes a required argument
class Object
  def dup = super
end
class K
  def initialize_copy(o, required); end
end
K.new.dup
