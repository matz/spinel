# spinel: reject-unsupported: super in a reopened dup is not supported when Object defines a copy hook
class Object
  def dup = super
  def initialize_copy(o)
    puts "copy"
    super
  end
end
class K; end
p K.new.dup.class
