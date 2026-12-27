# A definition hook runs at a declaration in a rescued body and may raise: what follows the declaration is not sure
# to run
class B
  def self.method_added(n)
    raise "added" if n == :v
  end
  attr_reader :v
  def after = 1
rescue RuntimeError => e
  p e.message
end
p B.new.respond_to?(:after)

class C
  def self.method_undefined(n) = raise("undefined")
  def x = 0
  undef x
  def after = 1
rescue RuntimeError => e
  p e.message
end
p C.new.respond_to?(:after)
